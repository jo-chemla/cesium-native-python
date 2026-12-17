#pragma once

#include <CesiumAsync/AsyncSystem.h>
#include <CesiumAsync/HttpHeaders.h>
#include <CesiumAsync/IAssetAccessor.h>
#include <CesiumAsync/IAssetRequest.h>
#include <CesiumAsync/IAssetResponse.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Asks again when a GET fails for a reason that may pass.
//
// cesium-native asks for a tile once: a lost connection or a 503 makes the tile
// Failed for good, and a Failed tile counts as renderable and empty, so it
// replaces its parent with a hole that stays. Here a rejected request and the
// statuses 0, 408, 425, 429, 500, 502, 503 and 504 are tried again, after a
// delay that doubles each time, or the server's Retry-After in seconds. Any
// other answer, a 404 included, goes through at once. file: and data: URLs and
// request() (POST and others) are never repeated.
//
// The waits are on one timer thread, so no worker thread is held by them. Put
// it under a CachingAssetAccessor, over the accessor that does the requests.
class RetryAssetAccessor : public CesiumAsync::IAssetAccessor {
public:
  using RequestPtr = std::shared_ptr<CesiumAsync::IAssetRequest>;
  using Clock = std::chrono::steady_clock;

  RetryAssetAccessor(
      std::shared_ptr<CesiumAsync::IAssetAccessor> pAssetAccessor,
      int32_t maximumAttempts,
      double initialDelaySeconds,
      double maximumDelaySeconds)
      : _pState(std::make_shared<State>()) {
    if (!pAssetAccessor) {
      throw std::invalid_argument("asset_accessor must not be None");
    }
    if (maximumAttempts < 1 || !(initialDelaySeconds >= 0.0) ||
        !(maximumDelaySeconds >= initialDelaySeconds)) {
      throw std::invalid_argument(
          "maximum_attempts must be at least 1, and 0 <= "
          "initial_delay_seconds <= maximum_delay_seconds");
    }
    this->_pState->pInner = std::move(pAssetAccessor);
    this->_pState->maximumAttempts = maximumAttempts;
    this->_pState->initialDelay = initialDelaySeconds;
    this->_pState->maximumDelay = maximumDelaySeconds;
    // Detached, not joined: the accessor may be destroyed by a thread that
    // holds the GIL while the timer thread waits for it inside a Python
    // accessor. The thread owns the state and ends when it is told to stop.
    std::thread([pState = this->_pState]() { pState->run(); }).detach();
  }

  ~RetryAssetAccessor() override { this->_pState->stop(); }

  CesiumAsync::Future<RequestPtr>
  get(const CesiumAsync::AsyncSystem& asyncSystem,
      const std::string& url,
      const std::vector<THeader>& headers) override {
    if (url.rfind("http", 0) != 0) {
      return this->_pState->pInner->get(asyncSystem, url, headers);
    }
    auto promise = asyncSystem.createPromise<RequestPtr>();
    auto future = promise.getFuture();
    attempt(
        this->_pState,
        std::make_shared<Job>(
            Job{asyncSystem, std::move(promise), url, headers}));
    return future;
  }

  CesiumAsync::Future<RequestPtr> request(
      const CesiumAsync::AsyncSystem& asyncSystem,
      const std::string& verb,
      const std::string& url,
      const std::vector<THeader>& headers,
      const std::span<const std::byte>& contentPayload) override {
    return this->_pState->pInner
        ->request(asyncSystem, verb, url, headers, contentPayload);
  }

  void tick() noexcept override { this->_pState->pInner->tick(); }

  int64_t retries() const noexcept { return this->_pState->retries; }

  static bool mayPass(uint16_t status) noexcept {
    switch (status) {
    case 0:
    case 408:
    case 425:
    case 429:
    case 500:
    case 502:
    case 503:
    case 504:
      return true;
    default:
      return false;
    }
  }

private:
  struct Job {
    CesiumAsync::AsyncSystem asyncSystem;
    CesiumAsync::Promise<RequestPtr> promise;
    std::string url;
    std::vector<THeader> headers;
    int32_t attempts = 0;
  };

  struct State {
    std::shared_ptr<CesiumAsync::IAssetAccessor> pInner;
    int32_t maximumAttempts = 1;
    double initialDelay = 0.0;
    double maximumDelay = 0.0;
    std::atomic<int64_t> retries{0};

    std::mutex mutex;
    std::condition_variable wake;
    std::multimap<Clock::time_point, std::function<void(bool)>> waiting;
    bool stopped = false;

    // Runs `work(true)` after `seconds`, or `work(false)` when stopped first.
    void later(double seconds, std::function<void(bool)>&& work) {
      {
        std::lock_guard<std::mutex> lock(this->mutex);
        if (!this->stopped) {
          this->waiting.emplace(
              Clock::now() + std::chrono::duration_cast<Clock::duration>(
                                 std::chrono::duration<double>(seconds)),
              std::move(work));
          this->wake.notify_one();
          return;
        }
      }
      work(false);
    }

    void stop() {
      std::lock_guard<std::mutex> lock(this->mutex);
      this->stopped = true;
      this->wake.notify_one();
    }

    void run() {
      std::unique_lock<std::mutex> lock(this->mutex);
      while (!this->stopped) {
        if (this->waiting.empty()) {
          this->wake.wait(lock);
        } else if (this->waiting.begin()->first > Clock::now()) {
          const Clock::time_point due = this->waiting.begin()->first;
          this->wake.wait_until(lock, due);
        } else {
          auto work = std::move(this->waiting.begin()->second);
          this->waiting.erase(this->waiting.begin());
          lock.unlock();
          work(true);
          work = nullptr; // destroyed without the lock
          lock.lock();
        }
      }
      auto left = std::move(this->waiting);
      this->waiting.clear();
      lock.unlock();
      for (auto& item : left) {
        item.second(false);
      }
    }
  };

  // The delay before the next attempt, in seconds.
  static double delay(
      const State& state,
      int32_t attempts,
      const CesiumAsync::IAssetResponse* pResponse) {
    double seconds = state.initialDelay;
    for (int32_t i = 1; i < attempts && seconds < state.maximumDelay; ++i) {
      seconds *= 2.0;
    }
    if (pResponse) {
      const auto& headers = pResponse->headers();
      const auto it = headers.find("Retry-After");
      if (it != headers.end()) {
        // a number of seconds; an HTTP date reads as 0 and is ignored
        seconds = std::max(seconds, std::strtod(it->second.c_str(), nullptr));
      }
    }
    return std::min(seconds, state.maximumDelay);
  }

  static void attempt(
      const std::shared_ptr<State>& pState,
      const std::shared_ptr<Job>& pJob) {
    ++pJob->attempts;
    const auto settle =
        [pState, pJob](const RequestPtr& pRequest, const std::string& error) {
          const CesiumAsync::IAssetResponse* pResponse =
              pRequest ? pRequest->response() : nullptr;
          const bool again = pJob->attempts < pState->maximumAttempts &&
                             (!pResponse || mayPass(pResponse->statusCode()));
          const auto finish = [pJob, pRequest, error]() {
            if (pRequest) {
              pJob->promise.resolve(RequestPtr(pRequest));
            } else {
              pJob->promise.reject(std::runtime_error(error));
            }
          };
          if (!again) {
            finish();
            return;
          }
          pState->later(
              delay(*pState, pJob->attempts, pResponse),
              [pState, pJob, finish](bool go) {
                if (go) {
                  ++pState->retries;
                  attempt(pState, pJob);
                } else {
                  finish();
                }
              });
        };
    try {
      pState->pInner->get(pJob->asyncSystem, pJob->url, pJob->headers)
          .thenImmediately([settle](RequestPtr&& pRequest) {
            settle(
                pRequest,
                pRequest ? std::string() : std::string("No request"));
          })
          .catchImmediately([settle](std::exception&& e) {
            settle(nullptr, std::string(e.what()));
          });
    } catch (const std::exception& e) {
      settle(nullptr, std::string(e.what())); // a Python accessor that raised
    }
  }

  std::shared_ptr<State> _pState;
};
