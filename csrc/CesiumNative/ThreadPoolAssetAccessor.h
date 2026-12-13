#pragma once

#include <CesiumAsync/AsyncSystem.h>
#include <CesiumAsync/IAssetAccessor.h>
#include <CesiumAsync/IAssetRequest.h>
#include <CesiumAsync/ITaskProcessor.h>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace CesiumPython {

// ---------------------------------------------------------------------------
// ThreadPoolAssetAccessor: the wrapped accessor's requests on threads of
// their own.
// ---------------------------------------------------------------------------
// CurlAssetAccessor runs each request as one blocking curl_easy_perform inside
// AsyncSystem::runInWorkerThread, so a request holds a thread of the
// tileset's task processor for its whole round trip, and those threads also
// decode tiles. With one thread per core no more requests are in flight than
// there are cores, whatever TilesetOptions.maximum_simultaneous_tile_loads
// says. This accessor calls the wrapped one with an AsyncSystem of its own,
// whose threads only wait on the network, and hands each answer back through
// a promise of the caller's AsyncSystem. No Python is involved, so no GIL.
//
// Threads are started as requests need them, up to max_threads, and sleep
// when idle; they end when the accessor is destroyed and its last request is
// answered. max_threads can be changed at any time; lowering it does not
// stop threads, it only limits how many take a request at once.
class ThreadPoolAssetAccessor final : public CesiumAsync::IAssetAccessor {
  // The queue lives in a state that the worker threads share with the pool,
  // and the threads are detached: destroying the pool never waits. A wrapper
  // is usually dropped from Python, with the GIL held and often on the
  // application's main thread; joining there would block for as long as the
  // slowest request under way, and for ever when answering that request needs
  // the GIL. The threads finish the requests they have and those still
  // queued, then end.
  //
  // The state also owns the pool's AsyncSystem. cesium-native's worker tasks
  // hold a plain pointer into it (TaskScheduler::schedule captures `this`), so
  // it has to outlive every task: the last thread to end lets go of it, or the
  // wrapper's destructor when no thread is running.
  struct State {
    std::optional<CesiumAsync::AsyncSystem> asyncSystem;
    std::mutex mutex;
    std::condition_variable cv;
    std::queue<std::function<void()>> tasks;
    size_t threadCount = 0;
    size_t maxThreads = 1;
    size_t running = 0;
    size_t idle = 0;
    uint64_t completed = 0;
    bool shutdown = false;
  };

  class Pool final : public CesiumAsync::ITaskProcessor {
  public:
    explicit Pool(size_t maxThreads) : _pState(std::make_shared<State>()) {
      _pState->maxThreads = maxThreads < 1 ? 1 : maxThreads;
    }

    void startTask(std::function<void()> f) override {
      {
        std::lock_guard<std::mutex> lock(_pState->mutex);
        _pState->tasks.push(std::move(f));
        // one more thread when the idle ones cannot take all that is queued
        // (an idle thread counts until it wakes, so compare with the queue)
        if (_pState->tasks.size() > _pState->idle &&
            _pState->threadCount < _pState->maxThreads) {
          ++_pState->threadCount;
          std::thread([pState = _pState]() { workerLoop(pState); }).detach();
        }
      }
      _pState->cv.notify_one();
    }

    const std::shared_ptr<State>& state() const noexcept { return _pState; }

  private:
    static void workerLoop(const std::shared_ptr<State>& pState) {
      State& state = *pState;
      std::unique_lock<std::mutex> lock(state.mutex);
      while (true) {
        ++state.idle;
        state.cv.wait(lock, [&state] {
          return (state.shutdown && state.tasks.empty()) ||
                 (!state.tasks.empty() && state.running < state.maxThreads);
        });
        --state.idle;
        if (state.tasks.empty()) {
          // the wrapper is gone and nothing is left to do
          std::optional<CesiumAsync::AsyncSystem> last;
          if (--state.threadCount == 0) {
            last.swap(state.asyncSystem);
          }
          lock.unlock();
          return; // `last` goes here, outside the lock and outside any task
        }
        std::function<void()> task = std::move(state.tasks.front());
        state.tasks.pop();
        ++state.running;
        lock.unlock();
        task();
        task = nullptr; // release what it captured before taking the lock
        lock.lock();
        --state.running;
        ++state.completed;
        if (!state.tasks.empty()) {
          // a task may be waiting for a slot rather than for a thread
          state.cv.notify_one();
        }
      }
    }

    std::shared_ptr<State> _pState;
  };

public:
  ThreadPoolAssetAccessor(
      const std::shared_ptr<CesiumAsync::IAssetAccessor>& pAssetAccessor,
      int maxThreads)
      : _pAssetAccessor(pAssetAccessor),
        _pPool(std::make_shared<Pool>(
            maxThreads < 1 ? size_t(1) : size_t(maxThreads))),
        _pState(_pPool->state()) {
    this->_pState->asyncSystem.emplace(this->_pPool);
    this->_pPool.reset(); // the AsyncSystem keeps it
  }

  ~ThreadPoolAssetAccessor() override {
    std::optional<CesiumAsync::AsyncSystem> last;
    {
      std::lock_guard<std::mutex> lock(this->_pState->mutex);
      this->_pState->shutdown = true;
      if (this->_pState->threadCount == 0) {
        last.swap(this->_pState->asyncSystem);
      }
    }
    this->_pState->cv.notify_all();
  }

  CesiumAsync::Future<std::shared_ptr<CesiumAsync::IAssetRequest>> get(
      const CesiumAsync::AsyncSystem& asyncSystem,
      const std::string& url,
      const std::vector<THeader>& headers) override {
    return this->forward(
        asyncSystem,
        this->_pAssetAccessor->get(*this->_pState->asyncSystem, url, headers));
  }

  CesiumAsync::Future<std::shared_ptr<CesiumAsync::IAssetRequest>> request(
      const CesiumAsync::AsyncSystem& asyncSystem,
      const std::string& verb,
      const std::string& url,
      const std::vector<THeader>& headers,
      const std::span<const std::byte>& contentPayload) override {
    return this->forward(
        asyncSystem,
        this->_pAssetAccessor
            ->request(
                *this->_pState->asyncSystem,
                verb,
                url,
                headers,
                contentPayload));
  }

  void tick() noexcept override { this->_pAssetAccessor->tick(); }

  size_t getMaxThreads() const {
    std::lock_guard<std::mutex> lock(this->_pState->mutex);
    return this->_pState->maxThreads;
  }

  void setMaxThreads(int maxThreads) {
    {
      std::lock_guard<std::mutex> lock(this->_pState->mutex);
      this->_pState->maxThreads =
          maxThreads < 1 ? size_t(1) : size_t(maxThreads);
    }
    this->_pState->cv.notify_all();
  }

  /** Requests a thread is working on right now. */
  size_t getActiveRequests() const {
    std::lock_guard<std::mutex> lock(this->_pState->mutex);
    return this->_pState->running;
  }

  /** Requests waiting for a thread. */
  size_t getQueuedRequests() const {
    std::lock_guard<std::mutex> lock(this->_pState->mutex);
    return this->_pState->tasks.size();
  }

  /** Requests answered (or failed) since the accessor was created. */
  uint64_t getCompletedRequests() const {
    std::lock_guard<std::mutex> lock(this->_pState->mutex);
    return this->_pState->completed;
  }

  /** Threads started so far. */
  size_t getThreadCount() const {
    std::lock_guard<std::mutex> lock(this->_pState->mutex);
    return this->_pState->threadCount;
  }

private:
  // The pool's future completes on a pool thread. Resolving the caller's
  // promise from there schedules the caller's continuations on the caller's
  // own AsyncSystem, as if the wrapped accessor had been called with it.
  static CesiumAsync::Future<std::shared_ptr<CesiumAsync::IAssetRequest>>
  forward(
      const CesiumAsync::AsyncSystem& asyncSystem,
      CesiumAsync::Future<std::shared_ptr<CesiumAsync::IAssetRequest>>&&
          pooled) {
    auto promise =
        asyncSystem.createPromise<std::shared_ptr<CesiumAsync::IAssetRequest>>();
    std::move(pooled)
        .thenImmediately(
            [promise](std::shared_ptr<CesiumAsync::IAssetRequest>&& pRequest) {
              promise.resolve(std::move(pRequest));
            })
        .catchImmediately(
            [promise](std::exception&& /*e*/) {
              // called from inside the catch block that caught it: pass the
              // exception on whole rather than a sliced copy
              promise.reject(std::current_exception());
            });
    return promise.getFuture();
  }

  std::shared_ptr<CesiumAsync::IAssetAccessor> _pAssetAccessor;
  std::shared_ptr<Pool> _pPool; // only while constructing
  std::shared_ptr<State> _pState;
};

} // namespace CesiumPython
