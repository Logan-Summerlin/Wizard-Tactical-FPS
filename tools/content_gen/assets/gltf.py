"""Minimal glTF 2.0 writer (binary .glb)."""

import json
import struct
from pathlib import Path

import numpy as np

ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963

BYTE = 5120
UNSIGNED_BYTE = 5121
SHORT = 5122
UNSIGNED_SHORT = 5123
UNSIGNED_INT = 5125
FLOAT = 5126

TYPE_COUNT = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
NP_DTYPE = {UNSIGNED_BYTE: "<u1", UNSIGNED_SHORT: "<u2", UNSIGNED_INT: "<u4", FLOAT: "<f4", BYTE: "<i1", SHORT: "<i2"}


def _r(x: float) -> float:
    """Round floats written to JSON so output is stable and compact."""
    v = round(float(x), 6)
    return 0.0 if v == 0 else v


def _byte_weights(weights) -> np.ndarray:
    """Skin weights as bytes that add up to exactly 255 (at most two influences per vertex)."""
    first = np.rint(np.asarray(weights, np.float64)[:, 0] * 255.0)
    out = np.zeros((len(first), 4))
    out[:, 0], out[:, 1] = first, 255.0 - first
    return out


class GltfBuilder:
    def __init__(self, generator: str = "SPELLSTRIKE tools/content_gen (procedural)"):
        self.buffer = bytearray()
        self.doc = {
            "asset": {"version": "2.0", "generator": generator},
            "scene": 0,
            "scenes": [{"nodes": []}],
            "nodes": [],
            "meshes": [],
            "materials": [],
            "buffers": [],
            "bufferViews": [],
            "accessors": [],
        }

    def _view(self, data: bytes, target: int | None) -> int:
        while len(self.buffer) % 4:
            self.buffer.append(0)
        view = {"buffer": 0, "byteOffset": len(self.buffer), "byteLength": len(data)}
        if target is not None:
            view["target"] = target
        self.buffer.extend(data)
        self.doc["bufferViews"].append(view)
        return len(self.doc["bufferViews"]) - 1

    def accessor(self, arr, acc_type: str, component: int, target: int | None = None,
                 minmax: bool = False, normalized: bool = False) -> int:
        arr = np.ascontiguousarray(np.asarray(arr).astype(NP_DTYPE[component]))
        count = arr.shape[0] if arr.ndim > 0 else 1
        comps = TYPE_COUNT[acc_type]
        assert arr.size == count * comps, (arr.shape, acc_type)
        view = self._view(arr.tobytes(), target)
        acc = {"bufferView": view, "componentType": component, "count": int(count), "type": acc_type}
        if normalized:
            acc["normalized"] = True
        if minmax:
            flat = arr.reshape(count, comps)
            if component == FLOAT:
                # exact float32 values (validators compare bounds bit-exactly)
                acc["min"] = [float(v) for v in flat.min(axis=0)]
                acc["max"] = [float(v) for v in flat.max(axis=0)]
            else:
                acc["min"] = [int(v) for v in flat.min(axis=0)]
                acc["max"] = [int(v) for v in flat.max(axis=0)]
        self.doc["accessors"].append(acc)
        return len(self.doc["accessors"]) - 1

    def packed(self, arr, acc_type: str, component: int, target: int | None = None) -> int:
        """An accessor of values within -1..1 (or 0..1) as normalized 16-bit integers: half the size of floats and
        finer than what the engine's own format keeps."""
        scale = 32767.0 if component == SHORT else 65535.0
        low = -1.0 if component == SHORT else 0.0
        values = np.rint(np.clip(np.asarray(arr, np.float64), low, 1.0) * scale)
        return self.accessor(values, acc_type, component, target, normalized=True)

    def add_material(self, name: str, image_uri: str | None = None) -> int:
        mat = {"name": name, "pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0}}
        if image_uri:
            d = self.doc
            d.setdefault("samplers", [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}])
            d.setdefault("images", []).append({"uri": image_uri})
            d.setdefault("textures", []).append({"sampler": 0, "source": len(d["images"]) - 1})
            mat["pbrMetallicRoughness"]["baseColorTexture"] = {"index": len(d["textures"]) - 1}
        self.doc["materials"].append(mat)
        return len(self.doc["materials"]) - 1

    def add_mesh(self, name: str, mesh, material: int) -> int:
        """mesh: object with positions (N,3) normals (N,3) uvs (N,2) indices (M,) and optional joints (N,4), weights and
        outline (N,): 0 for the surface, else the vertex's share of the ink line's thickness (attribute _OUTLINE)."""
        attrs = {
            "POSITION": self.accessor(mesh.positions, "VEC3", FLOAT, ARRAY_BUFFER, minmax=True),
            "NORMAL": self.packed(mesh.normals, "VEC3", SHORT, ARRAY_BUFFER),
            "TEXCOORD_0": self.packed(mesh.uvs, "VEC2", UNSIGNED_SHORT, ARRAY_BUFFER),
        }
        if mesh.joints is not None:
            attrs["JOINTS_0"] = self.accessor(mesh.joints, "VEC4", UNSIGNED_BYTE, ARRAY_BUFFER)
            attrs["WEIGHTS_0"] = self.accessor(_byte_weights(mesh.weights), "VEC4", UNSIGNED_BYTE, ARRAY_BUFFER,
                                               normalized=True)
        if getattr(mesh, "outline", None) is not None:
            attrs["_OUTLINE"] = self.packed(mesh.outline, "SCALAR", UNSIGNED_SHORT, ARRAY_BUFFER)
        idx_type = UNSIGNED_SHORT if len(mesh.positions) < 65535 else UNSIGNED_INT
        ind = self.accessor(mesh.indices, "SCALAR", idx_type, ELEMENT_ARRAY_BUFFER)
        self.doc["meshes"].append({"name": name,
                                   "primitives": [{"attributes": attrs, "indices": ind, "material": material,
                                                   "mode": 4}]})
        return len(self.doc["meshes"]) - 1

    def add_node(self, **node) -> int:
        clean = {}
        for k, v in node.items():
            if v is None:
                continue
            if k in ("translation", "rotation", "scale"):
                v = [_r(x) for x in v]
            clean[k] = v
        self.doc["nodes"].append(clean)
        return len(self.doc["nodes"]) - 1

    def add_skin(self, name: str, joints: list[int], inverse_bind: np.ndarray, skeleton: int) -> int:
        acc = self.accessor(inverse_bind.reshape(len(joints), 16), "MAT4", FLOAT)
        self.doc.setdefault("skins", []).append(
            {"name": name, "joints": joints, "inverseBindMatrices": acc, "skeleton": skeleton})
        return len(self.doc["skins"]) - 1

    def add_animation(self, name: str, times: np.ndarray, channels: list[tuple[int, str, np.ndarray]]) -> int:
        """channels: [(node, 'rotation'|'translation'|'scale', values (K, 3|4))]."""
        t_acc = self.accessor(times.astype(np.float32), "SCALAR", FLOAT, minmax=True)
        samplers, chans = [], []
        for node, path, values in channels:
            acc_type = "VEC4" if path == "rotation" else "VEC3"
            out = self.packed(values, acc_type, SHORT) if path == "rotation" else self.accessor(values, acc_type, FLOAT)
            samplers.append({"input": t_acc, "output": out, "interpolation": "LINEAR"})
            chans.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        self.doc.setdefault("animations", []).append({"name": name, "samplers": samplers, "channels": chans})
        return len(self.doc["animations"]) - 1

    def set_scene_nodes(self, nodes: list[int]):
        self.doc["scenes"][0]["nodes"] = nodes

    def write(self, path: Path):
        """A binary .glb container: header, JSON chunk (space padded), BIN chunk."""
        self.buffer.extend(b"\0" * (-len(self.buffer) % 4))
        doc = dict(self.doc, buffers=[{"byteLength": len(self.buffer)}])
        if not doc["materials"]:
            del doc["materials"]
        text = json.dumps(doc, separators=(",", ":")).encode("utf-8")
        text += b" " * (-len(text) % 4)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(self.buffer))
                         + struct.pack("<II", len(text), 0x4E4F534A) + text
                         + struct.pack("<II", len(self.buffer), 0x004E4942) + bytes(self.buffer))
