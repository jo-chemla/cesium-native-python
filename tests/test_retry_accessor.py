"""RetryAssetAccessor: a GET that fails for a reason that may pass is asked
again, anything else goes through at once."""
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pytest
from cesium_native.async_ import (
    AsyncSystem,
    NativeTaskProcessor,
    RetryAssetAccessor,
)
from cesium_native.curl import CurlAssetAccessor


@pytest.fixture
def server():
    """/<status>x<n>/<name> answers <status> n times, then 200."""
    counts = {}
    headers = {}

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            status, times = self.path.split("/")[1].split("x")
            counts[self.path] = counts.get(self.path, 0) + 1
            ok = counts[self.path] > int(times)
            self.send_response(200 if ok else int(status))
            for k, v in ({} if ok else headers).items():
                self.send_header(k, v)
            body = b"tile" if ok else b""
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    httpd.counts, httpd.extra = counts, headers
    httpd.base = f"http://127.0.0.1:{httpd.server_address[1]}"
    yield httpd
    httpd.shutdown()


def _get(accessor, url):
    system = AsyncSystem(NativeTaskProcessor())
    request = accessor.get(system, url).wait()
    return request.response.status_code, bytes(request.response.data)


def test_a_temporary_error_is_asked_again(server):
    accessor = RetryAssetAccessor(CurlAssetAccessor(), 4, 0.01)
    assert _get(accessor, server.base + "/503x2/a") == (200, b"tile")
    assert server.counts["/503x2/a"] == 3
    assert accessor.retries == 2


def test_it_gives_up_with_the_last_answer(server):
    accessor = RetryAssetAccessor(CurlAssetAccessor(), 3, 0.01)
    assert _get(accessor, server.base + "/503x9/a")[0] == 503
    assert server.counts["/503x9/a"] == 3


def test_a_missing_file_is_asked_once(server):
    accessor = RetryAssetAccessor(CurlAssetAccessor(), 4, 0.01)
    assert _get(accessor, server.base + "/404x1/a")[0] == 404
    assert server.counts["/404x1/a"] == 1
    assert accessor.retries == 0


def test_retry_after_is_waited_for_up_to_the_maximum(server):
    server.extra["Retry-After"] = "1"
    start = time.monotonic()
    assert _get(RetryAssetAccessor(CurlAssetAccessor(), 2, 0.01), server.base + "/429x1/a")[0] == 200
    assert time.monotonic() - start >= 0.9
    start = time.monotonic()
    assert _get(RetryAssetAccessor(CurlAssetAccessor(), 2, 0.01, 0.05), server.base + "/429x1/b")[0] == 200
    assert time.monotonic() - start < 0.9


def test_no_connection_is_asked_again_then_rejected():
    accessor = RetryAssetAccessor(CurlAssetAccessor(), 2, 0.01)
    with pytest.raises(Exception):
        _get(accessor, "http://127.0.0.1:9/nothing")
    assert accessor.retries == 1


def test_many_at_once_and_one_dropped_while_it_waits(server):
    system = AsyncSystem(NativeTaskProcessor())
    accessor = RetryAssetAccessor(CurlAssetAccessor(), 3, 0.02)
    futures = [accessor.get(system, f"{server.base}/503x1/{i}") for i in range(60)]
    assert [f.wait().response.status_code for f in futures] == [200] * 60
    slow = RetryAssetAccessor(CurlAssetAccessor(), 2, 20.0)
    future = slow.get(system, server.base + "/503x9/dropped")
    while "/503x9/dropped" not in server.counts:
        time.sleep(0.01)
    time.sleep(0.2)
    del slow  # the waiting request is given back what it had, at once
    start = time.monotonic()
    assert future.wait().response.status_code == 503
    assert time.monotonic() - start < 5


def test_arguments():
    for bad in ((0,), (2, -1.0), (2, 5.0, 1.0)):
        with pytest.raises(ValueError):
            RetryAssetAccessor(CurlAssetAccessor(), *bad)
