# Playtest packages

How a build becomes a download: the package layout, how the game starts from
it, the build id, the release workflow and how to make a package locally.
The plan is [MVP_PLAN §7](../MVP_PLAN.md#7-the-downloadable-playtest-build);
the runtime decision is [ADR-0020](../adr/ADR-0020-static-runtime-release-packages.md).

| Part | Where |
|---|---|
| Packager | `tools/package.py` |
| Package template | `tools/package/PLAYTEST.md` |
| Icon generator, icon, Windows resources | `tools/package/make_icon.py`, `apps/spellstrike/spellstrike.ico`, `apps/spellstrike/spellstrike.rc.in` |
| Package smoke test | `tools/ci/package_smoke.py` |
| Tool tests | `tools/ci/tests/test_package.py` |
| Release workflow | `.github/workflows/release.yml` |
| Base directory search | `engine/fs` (`fs_default_base_dir`, [fs.md](fs.md)) |
| Build id, `-version`, the no-argument start | `apps/spellstrike/main.cpp`, `apps/CMakeLists.txt`, `game/client/cl_menu.cpp` ([client.md](client.md)) |

## 1. Layout

```text
SPELLSTRIKE/
  SPELLSTRIKE.exe        the client (spellstrike on Linux)
  spellstrike_ds[.exe]   the dedicated server (smoke test, LAN games)
  base/
    pak0.gpk             all compiled content in one pack
    default.cfg          the configs (also inside the pack; here to read):
    firstrun.cfg         default.cfg also names the Play Offline map,
    server.cfg           firstrun.cfg holds the first start's settings
  PLAYTEST.md            how to start, controls, known issues, bug reports
  LICENSES/              third-party and asset licences, README.txt
```

Archives: `SPELLSTRIKE-mvp-<version>-windows-x64.zip` and
`SPELLSTRIKE-mvp-<version>-linux-x64.tar.gz`, each with a `<archive>.sha256`
in `sha256sum` format. The tarball keeps the executable bits.

`LICENSES/` holds the vcpkg `copyright` file of every library in the client
(the `dependencies` of `vcpkg.json` and its `client` feature: SDL3, sokol,
miniaudio, ENet, LZ4, xxHash, stb) and every licence file found in the
content directory (the fonts' OFL files). The MSVC runtime is linked
statically and needs no notice; ericw-tools and sokol-shdc only build content
and are not shipped.

## 2. Start-up

* **Base directory.** Without `-basedir` the engine looks for
  `<exe_dir>/base` first (the package) and then `<exe_dir>/../base` (a build
  tree, `<build>/bin/spellstrike` with `<build>/base`), so both work with no
  arguments. When neither exists the error box lists both folders and says
  to extract the whole archive. This is general engine behaviour
  (`fs_default_base_dir`, `fs_base_dir_candidate`).
* **User directory.** Settings (`config.cfg`), the log (`spellstrike.log`),
  demos, screenshots and benchmark reports go to SDL's per-user preference
  path, `%APPDATA%\Spellstrike` or `~/.local/share/Spellstrike` (the
  `user_dir` of `content/game.gdf`), never into the extracted folder. A new
  build replaces the old folder without losing settings.
* **No arguments.** The client runs `default.cfg`, `config.cfg` and
  `autoexec.cfg` as always. When the command line has no `+commands` and no
  `-benchmap`, it opens the main menu (MVP M4, [client.md](client.md) 8);
  the first such start (no `config.cfg` yet) also runs `firstrun.cfg`
  (borderless at the desktop resolution, the `medium` preset). Play Offline
  starts a Sunder match on the map that `default.cfg` names
  (`ui_offline_map`, `ashford_keep` since MVP M7) with
  both teams filled with bots (`mp_bots 1`). Scripted command lines (render
  and smoke tests, benchmarks) get neither the menu nor the first-run
  settings. Until M4 a shipped `playtest.cfg` loaded the map with bots
  instead; it no longer exists.
* **Windows.** The `windows-release` preset links the client for the GUI
  subsystem (`SPELLSTRIKE_GUI_SUBSYSTEM`; `main()` stays the entry point via
  `/ENTRY:mainCRTStartup`), so no console window opens; the in-game console
  (`` ` ``) is unchanged. The executable carries the icon and a
  `VERSIONINFO` resource (product version = project version + build id). It
  is not code-signed: SmartScreen asks once ("More info → Run anyway").

## 3. Build id

`<milestone>-<YYYYMMDD>-<short commit>`, for example `m1-20261215-5659414`,
or `dev`. The date is the commit date in UTC, so a commit always gets the same
id. It is a CMake cache variable, `SPELLSTRIKE_BUILD_ID` (default `dev`,
letters, digits, `.`, `+`, `-`), compiled into both executables as
`GAME_BUILD_ID`. The client shows `Spellstrike 0.1.0 (build <id>)` in the
first line of its log file, in the `version` command, in the window title and
in the console overlay; the dedicated server in its start-up line.

`python3 tools/package.py --print-version [--milestone m2]` prints the id of
the checked-out commit. `tools/package.py` names the archive after the
build's `SPELLSTRIKE_BUILD_ID` (read from `CMakeCache.txt`) and refuses a
`--version` that contradicts it, so the archive and the game always name the
same build.

`spellstrike -version` finds the game data, prints the version line and exits
without opening a window (exit code 0; 1 when the data is missing).

## 4. Release workflow

`.github/workflows/release.yml` runs on `mvp-*` tags and on manual dispatch
(input: the milestone). The milestone of a tag is its second part (`mvp-m1`,
`mvp-m1-rc2` → `m1`; the release tag `mvp-1.0` → `1.0`).

| Job | Runner | What it does |
|---|---|---|
| `version` | ubuntu-24.04 | the build id (`package.py --print-version`) |
| `content` | ubuntu-24.04 | content tools (`linux-server`), `build_content.py --pack`, `pakc verify`, the `release-content` artifact as a tar (an artifact's files lose their times, and `package.py` compares them); the content is the same on every platform |
| `linux` | ubuntu-22.04 | GCC 13 from the toolchain PPA, `linux-release` with the build id, the two executables, `package.py` |
| `windows` | windows-2022 | `windows-release` with the build id, the two executables, no MSVC warnings, `package.py`, `dumpbin` shows no runtime DLL |
| `smoke-linux` | ubuntu-22.04 | checksum, extract, `package_smoke.py` under Xvfb: `-version`, `-benchmap <map> -benchseconds 10`, the no-argument start (the main menu) and an offline match with nine bots for 1800 frames each, a 60 s dedicated-server run with ten bots |
| `smoke-windows` | windows-2022 | checksum, extract, `package_smoke.py --steps version,server` (required); the client steps are informational (the runner may have no D3D11 device) |
| `publish` | ubuntu-24.04 | tags only: a GitHub pre-release with both archives, the checksums, and as notes the testers' guide ([PLAYTESTING.md](../../PLAYTESTING.md)) and the newest MVP milestone report (`docs/status/*-mvp-*.md`) |

Archives stay as workflow artifacts for 30 days, so an untagged dispatch run
can be tested too. The smoke test uses the Play Offline map of the
package's `default.cfg` (`ashford_keep`, MVP_PLAN §4.4).

`package_smoke.py` fails on a non-zero exit code, an `ERROR` / `FATAL` log
line, graphics validation errors (`-gfxdebug -gfxstrict`), a missing asset,
a benchmark without frames, a no-argument start without the main menu (the
`menu: main` log line) or with a map, an offline match without its map or
with another bot count than both teams of five need (nine with the player,
ten on the dedicated server), a log that does not name the package's `base/`
folder (proof that it found its data next to itself) or the expected build
id. The offline match runs the console commands of the menu's Start
(`+mp_mode sunder +mp_maxrounds 16 +mp_bots 1 +map <map>`).

## 5. Building a package locally

Linux:

```bash
cmake --preset linux-release -DSPELLSTRIKE_BUILD_ID=$(python3 tools/package.py --print-version)
cmake --build --preset linux-release -j 4 --target spellstrike spellstrike_ds texc modelc grimc pakc
python3 tools/build_content.py --bin build/linux-release/bin --out build/linux-release/base -j 4 --pack
python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist
xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/package_smoke.py --package dist/SPELLSTRIKE
```

Windows (Developer PowerShell; the content can come from a Linux build or the
`release-content` artifact: extract its `release-content.tar` with `tar -xf`, which keeps the file times):

```powershell
cmake --preset windows-release -DSPELLSTRIKE_BUILD_ID=$(python tools/package.py --print-version)
cmake --build --preset windows-release --parallel --target spellstrike spellstrike_ds
python tools/package.py --build build/windows-release --config Release --content <content dir> --out dist
```

`package.py` refuses a content directory without `pak0.gpk`, a pack older
than any loose file next to it (rebuild with `--pack`; copy a content
directory only with its file times), a `default.cfg`
without `ui_offline_map` or naming a map that does not exist, a missing
executable and a library without a licence file. It replaces only `<out>/SPELLSTRIKE` and the archive it writes.

The icon is regenerated with `python3 tools/package/make_icon.py`; the tool
tests check that the committed `.ico` matches the generator.

## 6. Not verified automatically

* A clean Windows 10 and Windows 11 machine and Ubuntu 22.04 and 24.04
  desktops (double-click, SmartScreen, the user directory): the M1 exit check
  is manual (MVP_PLAN §6 M1).
* The Windows client on a real GPU: CI runners have none.
* Linux desktops without `libOpenGL.so.0` (libglvnd's `libopengl0` package):
  the client links it (`OpenGL::GL` with the GLVND preference); a minimal
  install may need `sudo apt install libopengl0`.
