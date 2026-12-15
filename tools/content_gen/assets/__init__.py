"""Procedural placeholder asset generators for SPELLSTRIKE (Phase 0/1).

Every generator is deterministic: random streams are seeded from the asset
name (see ``common.rng_for``), so re-running produces byte-identical files on
the same Python/numpy/Pillow versions.

Modules
-------
common      paths, seeding, colour helpers, PNG finalisation (palette quantise)
font        original 5x7 bitmap font for labels
noise       tileable noise fields (spectral, value, cellular), wrap-around blur
textures    world, gray-box, tool and detail textures + preview contact sheet
sky         dusk sky cubemap (6 faces) and the sky_dusk map texture
modeltex    model texture atlases (blockout, blockout_mp, v_staff, props)
sprites     effect sprites/flipbooks and sprites.gdf
dsp         small numpy DSP toolkit (filters, envelopes, loudness)
sounds      synthesised sound effects and sounds.gdf
gltf        minimal glTF 2.0 writer (embedded buffer)
mesh        mesh building blocks (tubes, boxes) with UVs and skin weights
quat        quaternion / vector helpers used by models and animation
models      character blockout, staff viewmodel, props, .gqc sidecars
gdf         tiny GDF reader used by the validator
validate    re-opens every generated asset and checks it
"""

__all__ = [
    "common",
    "font",
    "noise",
    "textures",
    "sky",
    "modeltex",
    "sprites",
    "dsp",
    "sounds",
    "gltf",
    "mesh",
    "quat",
    "models",
    "gdf",
    "validate",
]
