# SPELLSTRIKE playtest build @BUILD_ID@

Thank you for playing. This is an early, offline playtest build of
SPELLSTRIKE, a tactical shooter where the guns are spells. Everything you see
is unfinished: the map and effects are temporary art, and there is no main
menu yet. What we want to learn is whether the core loop is fun, and what
breaks.

## 1. Start the game

You need a 64-bit PC with a graphics card that supports Direct3D 11 (Windows)
or OpenGL 4.1 (Linux).

**Windows 10 or 11**

1. Extract the whole `.zip` anywhere (for example your Desktop). Keep the
   `base` folder next to `SPELLSTRIKE.exe`.
2. Double-click `SPELLSTRIKE.exe`.
3. The build is not code-signed yet, so Windows SmartScreen may say
   "Windows protected your PC". Click **More info**, then **Run anyway**.
   You need nothing else: no installer, no administrator rights, no Visual
   C++ redistributable.

**Linux (Ubuntu 22.04 or newer, or any x86-64 distribution with glibc 2.35 or newer)**

```bash
tar xzf SPELLSTRIKE-mvp-*-linux-x64.tar.gz
cd SPELLSTRIKE
./spellstrike
```

The game starts straight into the gray-box Ashford map with nine bots that
wander around (four on the Covenant team, five on the Wardens). They do not
fight back yet: this build is about movement, spells and whether everything
runs. Later builds add the Sunder rounds, a buy menu, the main menu and bots
that play.

To quit, open the console with the key under Esc (`` ` ``) and type `quit`.

## 2. Controls

| Key | Action |
|---|---|
| W A S D | move |
| Mouse | look |
| Space | jump |
| Ctrl | crouch |
| Shift | walk (quiet) |
| Left mouse | cast (primary) |
| Right mouse | alternative cast, zoom or charge |
| R | recharge from your reserve |
| E | use (doors; later: plant and Seal) |
| 1 to 5 | item slots (focus, wand, melee, scrolls and runes, signature) |
| Q | last item |
| Mouse wheel | previous / next item |
| Tab (hold) | scoreboard |
| `` ` `` (the key under Esc) | console |
| F12 | screenshot |

Mouse sensitivity: open the console and type `sensitivity 2.5` (any number).
Your settings are saved when you quit.

## 3. Useful console commands

| Command | What it does |
|---|---|
| `cl_showfps 1` | frame rate in the top right corner |
| `net_graph 1` | network and timing graph (`net_graph 0` hides it) |
| `cl_showspeed 1` | your movement speed |
| `record <name>` | records a demo of the match (it restarts the map); `stop` ends it |
| `version` | prints the build id and the graphics driver |
| `fov_desired 100` | field of view |
| `quit` | exits |

## 4. Known issues

* No main menu, no settings screen and no match rules yet: the game starts
  straight into one map with wandering bots.
* Esc, B (buy menu), G (drop), Y and U (chat) are bound but do nothing yet.
* Temporary art and sounds everywhere.
* Bots wander and do not fight.
* Linux: if the game says `libOpenGL.so.0` is missing (some minimal
  installs), run `sudo apt install libopengl0`.

## 5. Where your files are

The game never writes into the folder you extracted. Settings
(`config.cfg`), the log (`spellstrike.log`), demos (`demos/`), screenshots
(`screenshots/`) and benchmark reports go to your user folder:

* Windows: `%APPDATA%\Spellstrike` (paste this into the Explorer address bar)
* Linux: `~/.local/share/Spellstrike`

So a new build can replace the old folder without losing your settings. Put
your own commands in `autoexec.cfg` in that folder; it runs at every start.

## 6. Reporting a bug

Please send:

1. what you did, what you expected and what happened;
2. the build id: **@BUILD_ID@** (also in the window title and printed by the
   `version` console command);
3. `spellstrike.log` from your user folder (copy it right after the problem,
   before you start the game again: each start overwrites it);
4. if you can, a demo: type `record bug1` in the console, reproduce the
   problem, type `stop`, and attach `demos/bug1.gdem` from your user folder.
   A demo replays the match exactly, so we can see what you saw.
