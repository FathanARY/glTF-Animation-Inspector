"""Generate the original three-joint Inspector demo assets."""

import json
import math
import struct
from pathlib import Path


DIRECTORY = Path(__file__).resolve().parent


class BinaryData:
    def __init__(self):
        self.contents = bytearray()
        self.views = []
        self.accessors = []

    def add(self, rows, format_code, component_type, shape, bounds=False, target=None):
        self.contents.extend(bytes(-len(self.contents) % 4))
        start = len(self.contents)
        for row in rows:
            self.contents.extend(struct.pack("<" + format_code * len(row), *row))
        view = {"buffer": 0, "byteOffset": start, "byteLength": len(self.contents) - start}
        if target is not None:
            view["target"] = target
        accessor = {
            "bufferView": len(self.views),
            "componentType": component_type,
            "count": len(rows),
            "type": shape,
        }
        if bounds:
            columns = tuple(zip(*rows))
            accessor["min"] = [min(column) for column in columns]
            accessor["max"] = [max(column) for column in columns]
        self.views.append(view)
        self.accessors.append(accessor)
        return len(self.accessors) - 1

    def floats(self, rows, shape, bounds=False, target=None):
        return self.add(rows, "f", 5126, shape, bounds, target)


def box(data, joint, low, high):
    x0, y0, z0 = low
    x1, y1, z1 = high
    positions = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    faces = [
        0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7,
        0, 1, 5, 0, 5, 4, 3, 6, 2, 3, 7, 6,
        0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5,
    ]
    return {
        "attributes": {
            "POSITION": data.floats(positions, "VEC3", bounds=True, target=34962),
            "JOINTS_0": data.add([(joint, 0, 0, 0)] * 8, "B", 5121, "VEC4", target=34962),
            "WEIGHTS_0": data.floats([(1, 0, 0, 0)] * 8, "VEC4", target=34962),
        },
        "indices": data.add([(index,) for index in faces], "H", 5123, "SCALAR", target=34963),
        "material": joint,
    }


def make_glb(path, changed):
    data = BinaryData()
    primitives = [
        box(data, 0, (-0.23, -0.10, -0.17), (0.23, 0.61, 0.17)),
        box(data, 1, (-0.15, 0.63, -0.13), (0.15, 1.29, 0.13)),
        box(data, 2, (-0.20, 1.30, -0.15), (0.20, 1.54, 0.15)),
    ]
    inverse_bind = data.floats(
        [(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -height, 0, 1) for height in (0, 0.65, 1.30)],
        "MAT4",
    )
    root_times = data.floats([(0,), (2,)], "SCALAR", bounds=True)
    root_motion = data.floats([(0, 0, 0), (0.24, 0, 0)], "VEC3")
    hinge_times = data.floats([(0,), (1,), (2,)], "SCALAR", bounds=True)
    offset = 0.02 if changed else 0.0
    radians = math.radians(15 if changed else 0)
    hinge_shift = data.floats([(0, 0.65, 0), (offset, 0.65, 0), (offset, 0.65, 0)], "VEC3")
    turn = (0, 0, math.sin(radians / 2), math.cos(radians / 2))
    hinge_turn = data.floats([(0, 0, 0, 1), turn, turn], "VEC4")

    scene = {
        "asset": {"version": "2.0", "generator": "glTF Animation Inspector fixtures"},
        "scene": 0,
        "scenes": [{"nodes": [0, 3]}],
        "nodes": [
            {"name": "Root", "children": [1]},
            {"name": "Hinge", "children": [2], "translation": [0, 0.65, 0]},
            {"name": "Tip", "translation": [0, 0.65, 0]},
            {"name": "Test rig mesh", "mesh": 0, "skin": 0},
        ],
        "meshes": [{"primitives": primitives}],
        "materials": [
            {"pbrMetallicRoughness": {"baseColorFactor": [*color, 1], "metallicFactor": 0}}
            for color in [(0.27, 0.42, 0.63), (0.20, 0.65, 0.62), (0.91, 0.68, 0.31)]
        ],
        "skins": [{"skeleton": 0, "joints": [0, 1, 2], "inverseBindMatrices": inverse_bind}],
        "animations": [{
            "name": "Inspect",
            "channels": [
                {"sampler": 0, "target": {"node": 0, "path": "translation"}},
                {"sampler": 1, "target": {"node": 1, "path": "translation"}},
                {"sampler": 2, "target": {"node": 1, "path": "rotation"}},
            ],
            "samplers": [
                {"input": root_times, "output": root_motion, "interpolation": "LINEAR"},
                {"input": hinge_times, "output": hinge_shift, "interpolation": "STEP"},
                {"input": hinge_times, "output": hinge_turn, "interpolation": "STEP"},
            ],
        }],
        "buffers": [{"byteLength": len(data.contents)}],
        "bufferViews": data.views,
        "accessors": data.accessors,
    }
    document = json.dumps(scene, separators=(",", ":")).encode("utf-8")
    document += b" " * (-len(document) % 4)
    binary = bytes(data.contents) + bytes(-len(data.contents) % 4)
    header = struct.pack("<4sII", b"glTF", 2, 28 + len(document) + len(binary))
    json_chunk = struct.pack("<I4s", len(document), b"JSON") + document
    bin_chunk = struct.pack("<I4s", len(binary), b"BIN\x00") + binary
    path.write_bytes(header + json_chunk + bin_chunk)


if __name__ == "__main__":
    make_glb(DIRECTORY / "A.glb", changed=False)
    (DIRECTORY / "A-copy.glb").write_bytes((DIRECTORY / "A.glb").read_bytes())
    make_glb(DIRECTORY / "B.glb", changed=True)
