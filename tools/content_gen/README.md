# Content generator

Python scripts that make the art, sounds and maps. They need numpy and Pillow and are deterministic: a file depends only
on its name and its generator, so running them again without a change changes nothing (with the same numpy and Pillow
versions).

| Command | Does |
|---|---|
| `generate_assets.py [--only STEPS] [--content DIR]` | writes textures, sky, sprites, sounds and models to `content/`, then checks them; the steps are listed in the file |
| `generate_assets.py --only textures --match 'mw_*'` | paints some textures again |
| `generate_assets.py --validate-only` | checks `content/` only |
| `build_maps.py [maps] [--out DIR]` | writes `content/maps/*.map`; `tools/build_content.py` runs it when needed |
| `preview.py viewmodel\|character NAME --out DIR` | pictures of one model from the engine, without touching `content/` |

| Path | Contents |
|---|---|
| `assets/textures.py`, `sky.py`, `sprites.py` | pictures |
| `assets/texsets/` | the textures of every map, one line each; painted by `brushwork.py`, `surfaces.py`, `patterns.py`, `ornament.py`, `hangings.py`, `pictures.py` |
| `assets/sounds.py`, `voice.py` | sounds and placeholder voices |
| `assets/characters/`, `assets/viewmodels/` | one module per character and per item; `kit.py` holds the shared parts and checks |
| `assets/shapes.py`, `mesh.py` | curved shapes and their ink lines |
| `assets/clips.py`, `posing.py` | the characters' animations and the tools they are posed with |
| `mapgen/` | the map library; one layout per map in `mapgen/layouts/` |

Rules for each kind of asset are in [docs/content.md](../../docs/content.md), for maps in
[docs/maps.md](../../docs/maps.md). Commit what `generate_assets.py` writes together with the change to the generator;
maps are not committed.
