"""Tileset.load_tiles(keep_gil=): the tiles that finished loading are handed
over (prepare_in_main_thread) under one hold of the GIL, not one per tile."""
import json
import struct
import sys
import threading
import time

import numpy as np
import pytest
from cesium.async_ import AsyncSystem, NativeTaskProcessor
from cesium.curl import CurlAssetAccessor
from cesium.tiles.selection import (
    IPrepareRendererResources,
    Tileset,
    TilesetExternals,
    TilesetOptions,
    ViewState,
)
from cesium.utility import CreditSystem

CHILDREN = 6


def triangle_glb(x):
    pos = np.array([[x, 0, 0], [x + 1, 0, 0], [x, 1, 0]], np.float32)
    bin_ = pos.tobytes()
    j = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                       "min": [float(x), 0, 0], "max": [float(x) + 1, 1, 0]}],
        "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": len(bin_)}],
        "buffers": [{"byteLength": len(bin_)}],
    }
    js = json.dumps(j).encode()
    js += b" " * ((4 - (len(js) % 4)) % 4)
    total = 12 + 8 + len(js) + 8 + len(bin_)
    return (struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<I4s", len(js), b"JSON") + js
            + struct.pack("<I4s", len(bin_), b"BIN\0") + bin_)


@pytest.fixture()
def tileset_url(tmp_path):
    children = []
    for i in range(CHILDREN):
        (tmp_path / ("%d.glb" % i)).write_bytes(triangle_glb(2.0 * i))
        children.append({"boundingVolume": {"box": [2.0 * i + 0.5, 0.5, 0, 0.5, 0, 0, 0, 0.5, 0, 0, 0, 0.1]},
                         "geometricError": 0.0, "content": {"uri": "%d.glb" % i}})
    (tmp_path / "root.glb").write_bytes(triangle_glb(0.0))
    half = float(CHILDREN)
    doc = {"asset": {"version": "1.1"}, "geometricError": 100.0,
           "root": {"boundingVolume": {"box": [half, 0.5, 0, half, 0, 0, 0, 0.5, 0, 0, 0, 0.1]},
                    "geometricError": 50.0, "refine": "REPLACE", "content": {"uri": "root.glb"},
                    "children": children}}
    (tmp_path / "tileset.json").write_text(json.dumps(doc))
    return (tmp_path / "tileset.json").as_uri()


class Recorder(IPrepareRendererResources):
    """Notes, for each hand-over, what a busy Python thread has counted so far."""

    def __init__(self, counter):
        super().__init__()
        self.counter = counter
        self.seen = []                 # one list per load_tiles call

    def prepare_in_load_thread(self, async_system, tile_load_result, transform):
        return {} if tile_load_result.model is not None else None

    def prepare_in_main_thread(self, tile, load_thread_result):
        if load_thread_result is not None:
            self.seen[-1].append(self.counter[0])
        return load_thread_result

    def free_tile(self, tile, load_thread_result, main_thread_result):
        pass


def stream(url, keep_gil):
    counter = [0]
    stop = threading.Event()

    def busy():
        while not stop.is_set():
            counter[0] += 1

    asys = AsyncSystem(NativeTaskProcessor(4))
    preparer = Recorder(counter)
    options = TilesetOptions()
    options.maximum_screen_space_error = 1.0
    # With no limit (the default) cesium-native hands a tile over as soon as
    # the view update meets it, inside update_view_group. With one, the tiles
    # wait for load_tiles, which hands over as many as the limit allows.
    options.main_thread_loading_time_limit = 1000.0
    tileset = Tileset(TilesetExternals(CurlAssetAccessor(), preparer, asys, CreditSystem()), url, options)
    eye = np.array([float(CHILDREN), 0.5, 40.0])
    view = ViewState(eye, np.array([0.0, 0.0, -1.0]), np.array([0.0, 1.0, 0.0]), [1280.0, 720.0], 1.2, 0.8)
    thread = threading.Thread(target=busy, daemon=True)
    thread.start()
    try:
        deadline = time.monotonic() + 20.0
        handed = 0
        while time.monotonic() < deadline and handed < CHILDREN + 1:
            asys.dispatch_main_thread_tasks()
            if tileset.root_tile is not None:
                tileset.update_view_group(tileset.default_view_group, [view], 0.1)
                preparer.seen.append([])
                if keep_gil is None:
                    tileset.load_tiles()
                else:
                    tileset.load_tiles(keep_gil=keep_gil)
                handed = sum(len(s) for s in preparer.seen)
            # let every load finish, so that the next call hands several tiles over
            time.sleep(0.3)
    finally:
        stop.set()
        thread.join()
    return [s for s in preparer.seen if s]


@pytest.fixture()
def long_switch_interval():
    # The interpreter makes a thread that runs Python let go of the GIL once
    # another has waited for a switch interval (5 ms by default), and the
    # hand-overs run Python. With a long interval only an explicit release
    # lets the busy thread run, which is what is tested here.
    before = sys.getswitchinterval()
    sys.setswitchinterval(0.5)
    yield
    sys.setswitchinterval(before)


@pytest.mark.parametrize("keep_gil", [None, True])
def test_one_hold_for_all_the_hand_overs_of_a_call(tileset_url, long_switch_interval, keep_gil):
    calls = stream(tileset_url, keep_gil)
    assert sum(len(c) for c in calls) == CHILDREN + 1
    assert max(len(c) for c in calls) > 1, "no call handed several tiles over: the test proves nothing"
    for call in calls:
        # the busy thread never ran between the first and the last hand-over of a call
        assert len(set(call)) == 1, call


def test_each_tile_is_still_handed_over_without_it(tileset_url):
    calls = stream(tileset_url, False)
    assert sum(len(c) for c in calls) == CHILDREN + 1
