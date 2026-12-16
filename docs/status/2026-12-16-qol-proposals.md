# Developer quality-of-life proposals — 2026-12-16

Friction found while implementing MVP M1–M3
([report](2026-12-15-mvp-m1-m3-report.md)), with a proposed fix for each.
Most valuable first. None of these are scheduled yet.

## 0. Restore CI (blocker)

GitHub Actions refuses every job of every push ("recent account payments
have failed or your spending limit needs to be increased"). The MSVC build,
the `release` workflow and the packaged smoke tests have never run.

* **Fix:** restore billing or the spending limit, then re-run CI on
  `claude/funny-dijkstra-0q8h4y`. Until then, a local Windows machine is the
  only check of the Windows code paths.

## 1. Check that referenced assets exist

Items referenced 14 sounds and 8 viewmodels that did not exist. Nothing
reported it: the client silently drew the staff in their place.

* **Fix:** a `defc defs` reference check: every sound, effect, model and
  texture named in `items.gdf` / `fx.gdf` / `materials.gdf` must exist under
  `content/` (run by `dev.py validate`).
* **Fix:** the client's viewmodel fallback logs once per missing model.

## 2. Drive the player and bots in the real game

Planting and Sealing could be checked only through scripted inputs in tests
and replays, not in the client.

* **Fix:** cheat-only commands:
  * `setpos <x y z>` / `setang <p y r>` for the player (not only the free camera);
  * `bot_goto <name> <site>` and `bot_use <name>`, so bots can carry, plant
    and Seal.
* **Fix:** a shipped dev config with short Sunder timers
  (`cfg/dev_sunder.cfg`).

These also give M5 (bots) an end-to-end test path.

## 3. Golden maintenance

* `--update-goldens` rewrote every replay golden because only the reason
  line differed. **Fix:** skip files whose content is unchanged.
* The replay golden size budget (1 MB) was hit at once and raised to
  1.5 MB. **Fix:** compact checkpoints, or sparser state dumps in long
  scenarios.
* Replay scenarios are C++ (`replay_scenarios.cpp`, about 450 lines added).
  **Fix:** a small data format for scripted inputs (per-tick buttons,
  angles, player actions), so new scenarios need no code.

## 4. Faster lint feedback

clang-tidy on the branch's changed files takes about 7 minutes, so findings
arrive at the end.

* **Fix:** `dev.py lint --touched`: only files changed since the last
  commit (seconds, not minutes). `tidy.py` already takes path filters.

## 5. Environment setup

* vcpkg could not download its GitHub archives in the cloud environment
  and needed a workaround.
* The sanitizer preset rebuilt every third-party library from scratch.
* The MinGW cross compiler is missing, so lint skips the Windows syntax check.
* **Fix:** an environment setup script with a vcpkg binary cache and
  `mingw-w64` installed.

## 6. A checklist or scaffold for a new item

One item touches about seven places: `items.gdf`, `fx.gdf`,
`tools/content_gen/assets/sounds.py`, `models.py`,
`tools/design/arsenal.csv`, `docs/design/ttk-tables.md` and the buy menu in
`modes.gdf`.

* **Fix:** a checklist in [spells.md](../design/spells.md) §8, or a
  `tools/new_item.py` that creates the entries.

## 7. Smaller fixes

* **Tick in log lines.** Server game log lines carry no tick or round time,
  which made a finished match look unfinished. **Fix:** a tick prefix on
  game log lines.
* **Doc references.** Code comments cite doc sections (e.g. "sunder.md 4–5")
  that may not exist yet. **Fix:** a check that cited docs and section
  numbers exist (in `dev.py lint`).
* **Buy menu source.** A remote client draws the buy menu from its own
  `modes.gdf` instead of the server's. **Fix:** send it in config strings
  before mods or differing server configs exist.
