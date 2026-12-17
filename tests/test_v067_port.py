"""What the move to cesium-native v0.67 changes or keeps on the Python side:
quantized positions still come out as float32, vertex colours, a VEC3 metadata
column, a tile with several contents, the content-converter alias, the SPZ and
primitive-mode options, SubtreeAvailability without a content id."""
import json
import struct

import numpy as np
import pytest
from cesium_native.gltf import (
    PropertyTableView,
    get_color_accessor_view,
    get_normal_accessor_view,
    get_position_accessor_view,
)
from cesium_native.gltf.reader import (
    GltfReader,
    GltfReaderOptions,
    MeshPrimitiveModeOptions,
    SpzDecoderOptions,
)
from cesium_native.tiles import Content, Tile, Tileset, content
from cesium_native.tiles.selection import TilesetContentOptions


def glb(j, bin_):
    bin_ += b"\0" * ((4 - (len(bin_) % 4)) % 4)
    j["buffers"] = [{"byteLength": len(bin_)}]
    js = json.dumps(j).encode()
    js += b" " * ((4 - (len(js) % 4)) % 4)
    total = 12 + 8 + len(js) + 8 + len(bin_)
    return (struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<I4s", len(js), b"JSON") + js
            + struct.pack("<I4s", len(bin_), b"BIN\0") + bin_)


def read(data, options=None):
    res = GltfReader().read_gltf(data, options) if options else GltfReader().read_gltf(data)
    assert res.model is not None, res.errors
    return res.model


def padded(a):
    b = a.tobytes()
    return b + b"\0" * ((4 - (len(b) % 4)) % 4)


def quantized_glb():
    """Positions as normalized uint16, normals as normalized int8, colours as
    normalized uint8 RGB (KHR_mesh_quantization)."""
    pos = np.array([[0, 0, 0], [65535, 0, 0], [0, 65535, 32768]], np.uint16)
    nor = np.array([[0, 0, 127, 0], [0, 0, 127, 0], [0, 127, 0, 0]], np.int8)   # stride 4
    col = np.array([[255, 0, 0, 0], [0, 255, 0, 0], [0, 0, 255, 0]], np.uint8)  # stride 4
    chunks = [padded(pos), nor.tobytes(), col.tobytes()]
    views, offset = [], 0
    for c, stride in zip(chunks, (None, 4, 4)):
        v = {"buffer": 0, "byteOffset": offset, "byteLength": len(c)}
        if stride:
            v["byteStride"] = stride
        views.append(v)
        offset += len(c)
    j = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_mesh_quantization"],
        "extensionsRequired": ["KHR_mesh_quantization"],
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [
            {"attributes": {"POSITION": 0, "NORMAL": 1, "COLOR_0": 2}, "mode": 0}]}],
        "accessors": [
            {"bufferView": 0, "componentType": 5123, "count": 3, "type": "VEC3",
             "normalized": True, "min": [0, 0, 0], "max": [65535, 65535, 32768]},
            {"bufferView": 1, "componentType": 5120, "count": 3, "type": "VEC3", "normalized": True},
            {"bufferView": 2, "componentType": 5121, "count": 3, "type": "VEC3", "normalized": True},
        ],
        "bufferViews": views,
    }
    return glb(j, b"".join(chunks))


def test_quantized_positions_normals_and_colours_come_out_as_float32():
    # dequantize_mesh_data off: the accessors stay quantized, which is what the
    # variant accessor types of cesium-native v0.62 are for
    options = GltfReaderOptions()
    options.dequantize_mesh_data = False
    model = read(quantized_glb(), options)
    prim = model.meshes[0].primitives[0]

    p = get_position_accessor_view(model, prim)
    assert p is not None and p.dtype == np.float32 and p.shape == (3, 3), p
    assert np.allclose(p[1], [1, 0, 0]) and abs(float(p[2, 2]) - 32768 / 65535) < 1e-6, p

    n = get_normal_accessor_view(model, prim)
    assert n is not None and n.dtype == np.float32 and n.shape == (3, 3), n
    assert np.allclose(n[0], [0, 0, 1]) and np.allclose(n[2], [0, 1, 0]), n

    c = get_color_accessor_view(model, prim)
    assert c is not None and c.dtype == np.float32 and c.shape == (3, 4), c
    assert np.allclose(c, [[1, 0, 0, 1], [0, 1, 0, 1], [0, 0, 1, 1]]), c
    assert get_color_accessor_view(model, prim, 1) is None


def test_vec3_metadata_column():
    dirs = np.array([[1, 2, 3], [4, 5, 6]], np.float32)
    ids = np.array([7, 9], np.uint16)
    j = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["EXT_structural_metadata"],
        "extensions": {"EXT_structural_metadata": {
            "schema": {"id": "s", "classes": {"tree": {"properties": {
                "dir": {"type": "VEC3", "componentType": "FLOAT32"},
                "id": {"type": "SCALAR", "componentType": "UINT16"},
            }}}},
            "propertyTables": [{"class": "tree", "count": 2, "properties": {
                "dir": {"values": 0}, "id": {"values": 1}}}],
        }},
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": dirs.nbytes},
            {"buffer": 0, "byteOffset": dirs.nbytes, "byteLength": ids.nbytes},
        ],
    }
    model = read(glb(j, dirs.tobytes() + ids.tobytes()))
    meta = model.ext_structural_metadata
    assert meta is not None and len(meta.property_tables) == 1
    table = PropertyTableView(model, meta.property_tables[0])
    assert table and len(table) == 2 and "dir" in table, table
    column = np.asarray(table["dir"])
    assert column.dtype == np.float32 and column.shape == (2, 3), (column.dtype, column.shape)
    assert np.array_equal(column, dirs), column
    assert np.array_equal(np.asarray(table["id"]), ids)


def test_tile_with_several_contents():
    a, b = Content(), Content()
    a.uri, b.uri = "mesh.glb", "points.pnts"
    b.group = 1
    tile = Tile()
    tile.contents = [a, b]
    tileset = Tileset()
    tileset.root = tile
    assert [c.uri for c in tileset.root.contents] == ["mesh.glb", "points.pnts"]
    assert tileset.root.content is None and tileset.root.contents[1].group == 1

    # the callbacks keep their v0.59 arguments (cesium-native v0.62 added a
    # `refine` argument, which the bindings drop)
    seen, tiles = [], []
    tileset.for_each_content(lambda ts, t, c, transform: seen.append((c.uri, np.asarray(transform).shape)))
    tileset.for_each_tile(lambda ts, t, transform: tiles.append(len(t.contents)))
    assert seen == [("mesh.glb", (4, 4)), ("points.pnts", (4, 4))], seen
    assert tiles == [2], tiles


def test_converter_registration_has_both_names():
    content.register_all_tile_content_types()      # the name up to cesium-native v0.66
    content.register_all_converter_types()
    assert content.GltfConverters.converter_by_magic(b"pnts" + bytes(24)) == "pnts"


def test_spz_and_primitive_mode_options():
    spz = SpzDecoderOptions()
    assert (spz.force_float_accessors, spz.apply_sigmoid_to_opacity, spz.preserve_log_scale_values) == (
        False, True, False)
    modes = MeshPrimitiveModeOptions()
    assert not (modes.convert_line_strip or modes.convert_line_loop
                or modes.convert_triangle_strip or modes.convert_triangle_fan)
    for options in (GltfReaderOptions(), TilesetContentOptions()):
        spz = options.spz_decoder_options
        spz.force_float_accessors = True
        options.spz_decoder_options = spz
        assert options.spz_decoder_options.force_float_accessors
        modes = options.primitive_mode_options
        modes.convert_triangle_strip = True
        options.primitive_mode_options = modes
        assert options.primitive_mode_options.convert_triangle_strip


def test_subtree_availability_has_one_content_availability():
    scheme = content.ImplicitTileSubdivisionScheme.Quadtree
    sub = content.SubtreeAvailability.create_empty(scheme, 2, True)
    assert sub.is_tile_available(1, 3)
    assert not sub.is_content_available(1, 3) and not sub.is_content_available(1, 3, 0)
    sub.set_content_available(1, 3, True)
    assert sub.is_content_available(1, 3)
    sub.set_content_available(1, 3, 0, False)          # the v0.59 call, content id 0
    assert not sub.is_content_available(1, 3, content_id=0)
    with pytest.raises(IndexError):
        sub.is_content_available(1, 3, 1)
    with pytest.raises(IndexError):
        sub.set_content_available(1, 3, 1, True)
    batch = sub.is_tile_available(1, np.arange(4, dtype=np.uint64))
    assert batch.dtype == np.bool_ and batch.all()
    assert sub.model() is not None
    assert sub.subtree() is not None
