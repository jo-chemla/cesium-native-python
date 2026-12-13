"""ThreadPoolAssetAccessor: the wrapped accessor's requests on threads of
their own, so that slow requests do not hold the task processor's threads."""
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pytest
from cesium.async_ import AsyncSystem, NativeTaskProcessor, ThreadPoolAssetAccessor
from cesium.curl import CurlAssetAccessor

DELAY = 0.4


class _Slow(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):  # noqa: N802
        time.sleep(DELAY)
        body = self.path.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


@pytest.fixture(scope="module")
def server():
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), _Slow)
    httpd.daemon_threads = True
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    yield "http://127.0.0.1:%d" % httpd.server_address[1]
    httpd.shutdown()


@pytest.fixture()
def async_system():
    # two worker threads: without a pool, two requests in flight at most
    return AsyncSystem(NativeTaskProcessor(2))


def _fetch(accessor, async_system, server, n):
    start = time.perf_counter()
    futures = [accessor.get(async_system, "%s/%d" % (server, i)) for i in range(n)]
    requests = [f.wait() for f in futures]
    return time.perf_counter() - start, requests


def test_requests_do_not_wait_for_the_task_processor(server, async_system):
    plain, _ = _fetch(CurlAssetAccessor(), async_system, server, 8)
    pool = ThreadPoolAssetAccessor(CurlAssetAccessor(), 8)
    pooled, requests = _fetch(pool, async_system, server, 8)
    # 8 requests of 0.4 s: four rounds on two threads, one round on eight
    assert plain > 3.5 * DELAY
    assert pooled < 2.5 * DELAY
    assert [r.response.status_code for r in requests] == [200] * 8
    assert sorted(bytes(r.response.data).decode() for r in requests) == ["/%d" % i for i in range(8)]
    assert pool.completed_requests == 8
    assert pool.thread_count == 8


def test_counters_while_requests_are_under_way(server, async_system):
    pool = ThreadPoolAssetAccessor(CurlAssetAccessor(), 3)
    assert (pool.max_threads, pool.thread_count, pool.active_requests, pool.queued_requests) == (3, 0, 0, 0)
    futures = [pool.get(async_system, "%s/%d" % (server, i)) for i in range(5)]
    time.sleep(DELAY / 2)
    assert pool.active_requests == 3
    assert pool.queued_requests == 2
    for f in futures:
        f.wait()
    assert (pool.active_requests, pool.queued_requests, pool.completed_requests) == (0, 0, 5)
    assert pool.thread_count == 3


def test_max_threads_can_change(server, async_system):
    pool = ThreadPoolAssetAccessor(CurlAssetAccessor(), 1)
    one, _ = _fetch(pool, async_system, server, 3)
    pool.max_threads = 6
    six, _ = _fetch(pool, async_system, server, 6)
    pool.max_threads = 2          # lowering it stops no thread, it limits how many work
    futures = [pool.get(async_system, "%s/%d" % (server, i)) for i in range(4)]
    time.sleep(DELAY / 2)
    active = pool.active_requests
    for f in futures:
        f.wait()
    assert one > 2.5 * DELAY
    assert six < 2.5 * DELAY
    assert active == 2
    pool.max_threads = 0          # never below one
    assert pool.max_threads == 1


def test_a_failed_request_reaches_the_caller(async_system):
    pool = ThreadPoolAssetAccessor(CurlAssetAccessor(), 2)
    # port 9 (discard) is closed: curl answers with an error, not a response
    future = pool.get(async_system, "http://127.0.0.1:9/nothing")
    try:
        request = future.wait()
    except Exception as exc:  # noqa: BLE001
        assert str(exc)
    else:
        assert request.response is None or request.response.status_code == 0
    assert pool.completed_requests == 1


def test_the_pool_can_be_dropped_with_requests_under_way(server, async_system):
    pool = ThreadPoolAssetAccessor(CurlAssetAccessor(), 4)
    futures = [pool.get(async_system, "%s/%d" % (server, i)) for i in range(4)]
    del pool                      # the requests keep what they need alive
    assert [f.wait().response.status_code for f in futures] == [200] * 4


def test_a_response_keeps_its_request_alive(server, async_system):
    # the request is a temporary here: its response must keep it alive
    response = CurlAssetAccessor().get(async_system, server + "/kept").wait().response
    assert response.status_code == 200
    assert bytes(response.data) == b"/kept"
