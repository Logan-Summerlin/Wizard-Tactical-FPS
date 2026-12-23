# TrenchBroom

The game configuration for [TrenchBroom](https://trenchbroom.github.io/) 2024.1 or later, map format Valve 220.

1. Copy or link this directory into TrenchBroom's `games` folder under the name `Spellstrike`:

   ```bash
   ln -s "$PWD/editor/trenchbroom" ~/.TrenchBroom/games/Spellstrike
   ```

   On Windows the folder is `%APPDATA%\TrenchBroom\games\Spellstrike`, on macOS
   `~/Library/Application Support/TrenchBroom/games/Spellstrike`.
2. In *Preferences → Spellstrike* set the **game path** to the repository root and **grimc** to `<build>/bin/grimc`.
3. Build the content once, then open a map from `content/maps/` or make a new one.

**Generated maps:** everything in `content/maps/` except `spike_d.map` is written by a script. Your edits there are lost
at the next change of the generator; change the layout instead ([docs/maps.md](../../docs/maps.md)), or save your map
under a new name and allow it in `.gitignore`.

* Entities come from `spellstrike.fgd`, which is generated from `content/defs/entities.gdf`; do not edit it.
* Liquids appear without their `*` (`water1` for `*water1`); the compiler puts it back.
* The compile profiles call `grimc bridge` and write to `build/dev/base/maps`. For another build directory edit the `-o`
  path in the compile dialog. Save before compiling: the profiles compile the saved file.
* Keep the texture scale at 1.
