# SPELLSTRIKE playtest build @BUILD_ID@

Thank you for playing. This is the **pre-alpha** playtest build of
SPELLSTRIKE, a tactical shooter where the guns are spells: five maps, a
spell arsenal of its own (streams, arcs, walls, traps, healing ground) and
ten characters in two teams. Everything you see and hear is unfinished: the
maps, characters and effects are temporary art and the voices are
synthesised placeholders. What we want to learn is whether the core loop is
fun, and what breaks.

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

The game opens the **main menu**. The first start uses a borderless window
at your desktop resolution and the Medium graphics preset; change them in
**Settings**. **Play Offline** chooses your side (or Auto), the bots'
difficulty (Easy, Normal, Hard), the match length (Short: first to 9 of 16
rounds; Full: first to 13 of 24), whether archetypes are on and which one you
play, and the **map** (Ashford Keep, Mirewood Abbey, the Spire of Vel'Thar,
Emberforge, Frostmere Harbor, or Random), then **Start** loads a **Sunder**
match with nine bots, so both teams have five players. The bots buy, fight,
throw utilities, plant, Seal and use every spell you can buy. The **Wardens**
(defenders) wear white, gold and light blue; the **Covenant** (attackers)
black, dark red and dark blue.

**Esc** opens the pause menu (the match waits while it is open): Resume,
Settings, Controls or Leave match, which brings you back to the main menu.
When the match ends, a table shows the winner and everyone's kills, deaths,
assists and MVPs; **Back to menu** returns to the main menu.

**Sunder in one paragraph.** Two teams of five play up to 24 rounds; the first
to 13 wins (at 12-12, overtime; a short match: 16 rounds, first to 9). Each round starts with 15 s of freeze time in
which you can buy (press **B**) but not move. The **Covenant** attack: one of
them carries the **Rift Seed** and plants it at a Nexus (hold **E** inside the
marked area); 40 s later it erupts and the Covenant win the round. The
**Wardens** defend: they win by eliminating the Covenant, by letting the round
time run out, or by **Sealing** the planted Rift (hold **E** on it; past the
halfway mark the progress is kept if you are interrupted, and a Sealing Sigil
makes it faster). You earn gold for winning, losing, kills, planting and
Sealing; what you buy you keep while you survive. After round 12 the teams
swap sides (after round 8 in a short match). Dead players watch a living
teammate (left mouse switches).

**Archetypes** (on by default; Off plays the Classic rules). Each player is a
**Wizard** or a **Warlock** (at most two of each per team; a player without
a pick gets a random one). Each has one free **signature spell** per round on
**Q**: the Wizard raises an **Arcane Barrier** (hold Q to place it, let go to
raise it), the Warlock fires a **Hex Mark** that reveals and weakens the
first enemy it hits. Anyone can buy the **Grave Bell** (500 gold), a
utility that summons two Skeletons. Pick your archetype in the menu, or type
`archetype wizard` (or `warlock`) in the console during warmup, freeze time
or halftime.

To quit, choose **Quit** in the main menu.

## 2. Controls

| Key | Action |
|---|---|
| W A S D | move |
| Mouse | look |
| Space | jump |
| Ctrl | crouch |
| Shift | walk (quiet) |
| Left mouse | cast: one cast per press. Two spells are streams you hold: the Hellfire Censer's flame and the Chain Lightning Tome's arc (they use fuel, which refills when you let go) |
| Right mouse | the focus's second spell (section 3), the dagger's stab, a short throw, or zoom |
| R | recharge from your reserve |
| E (hold) | use: doors, plant the Rift Seed, Seal the Rift |
| 1 to 5 | primary, wand, melee, utility, Rift Seed |
| Q | archetype signature spell (hold to aim the Wizard's Barrier) |
| B | buy menu (number keys or the mouse; B or Esc closes it) |
| G | drop the held item (teammates can pick it up) |
| F | look at the held item (its inspect animation) |
| X | last item |
| Mouse wheel | previous / next item |
| Tab (hold) | scoreboard (kills, deaths, assists, gold, MVPs) |
| Esc | pause menu (in a match), back (in a menu) |
| `` ` `` (the key under Esc) | console |
| F12 | screenshot |

Every key can be changed in **Settings > Keys** (Enter, then the new key;
Backspace clears). **Settings** also has the video options (preset, window
mode, resolution, field of view, brightness), the volumes, the mouse
(sensitivity, invert, raw input), the crosshair (with a preview), the HUD
scale and whether the voice lines show captions; **Audio** has a voice
volume and can turn the voice lines off. Your settings are saved when you
leave the settings and when you quit. The menus work with the arrow keys,
Enter and Esc or with the mouse.

## 3. Spells

**Stop, then cast.** Every spell is most accurate when you stand still;
running and jumping spread your casts. Hopping well carries a little extra
speed (up to 1.2 times the running speed), and every landing slows you: it
is a way to travel, not to fight.

| Focus | Left mouse | Right mouse |
|---|---|---|
| Prism Wand | a bolt that bounces off two walls | |
| Thunder Rod, Stormcaller Staff (Covenant) | a bolt that jumps to a second enemy nearby | Stormcaller: Ball Lightning, a slow orb that shocks everyone near its path |
| Frostshard Staff | ice shards that slow, more with every hit | an Ice Wall (fire melts it) |
| Hellfire Censer (Covenant) | hold: a short stream of flame | Flame Carpet: a patch of burning floor |
| Gale Staff (Wardens) | a blast that throws enemies back | Wind Leap: throws you where you look |
| Fireball Staff | a fireball | Cinder Bomb: a lobbed, smaller blast that goes over low cover |
| Chain Lightning Tome | hold: an arc that jumps to a second enemy | |
| Arcane Lancet (Wardens) | a precise lance | Arcane Orb: bounces off three walls |
| Hunter's Longbow, Void Lance | a drawn arrow; a heavy lance | zoom |

| Utility | What it does |
|---|---|
| Fog Scroll, Sunburst Rune, Dragonfire Flask, Thunder Rune, Grave Bell | fog, a blinding flash, fire on the floor, a blast, two Skeletons |
| Rime Rune | a frost field: slows, nobody inside can jump, puts out fire |
| Sanctuary Rune | a circle that heals whoever stands in it and ends burning |
| Snare Glyph | a trap on a floor or wall: arms after a moment, goes off when an enemy comes close, slows and grounds them. A blast clears it |
| Stone Bulwark | a low stone wall to plant or hold behind; you can stand on it |

You carry at most four utilities.

## 4. Useful console commands

| Command | What it does |
|---|---|
| `cl_showfps 1` | frame rate in the top right corner |
| `net_graph 1` | network and timing graph (`net_graph 0` hides it) |
| `cl_showspeed 1` | your movement speed |
| `record <name>` | records a demo of the match (it restarts the map); `stop` ends it |
| `version` | prints the build id and the graphics driver |
| `buy <item>` | buys an item without the menu (for example `bind h "buy fireball_staff"`) |
| `archetype <wizard\|warlock\|auto>` | picks your archetype (warmup, freeze time, halftime) |
| `fov_desired 100` | field of view |
| `quit` | exits |

## 5. Known issues

* Temporary art and sounds everywhere; the voice lines are synthesised
  babble with the real captions. Every wand, staff, bow and blade has its own
  model and animations in your hand; the utilities (scrolls, runes, flasks,
  the bell) still show the plain staff. Each team has five different
  characters; which one a player is follows from the player's slot and
  cannot be chosen yet. A dropped item lies on the ground with an arm
  attached.
* The five maps were rebuilt after the last playtest: much smaller, with
  faster fights and more to look at. Only bots have played them so far. Tell
  us where a fight starts too early or too late, and where you get lost.
* The spells' prices, damage and timings are first values. Tell us what is
  too strong.
* Bots do not look through the Void Lance's or the Longbow's scope, so they
  miss most long shots.
* If you played an earlier build, F is not bound yet (your saved keys win):
  bind **Inspect item** in **Settings > Keys**.
* There is no archetype picker with counts per team yet: use the Play
  Offline menu or the `archetype` console command.
* Fog is a fixed-size sphere and fire a fixed-size disc: they do not flow
  around walls or through doors.
* Y and U (chat) are bound but do nothing yet.
* Items marked "not yet" in the buy menu are not in this build.
* Linux: if the game says `libOpenGL.so.0` is missing (some minimal
  installs), run `sudo apt install libopengl0`.

## 6. Where your files are

The game never writes into the folder you extracted. Settings
(`config.cfg`), the log (`spellstrike.log`), demos (`demos/`), screenshots
(`screenshots/`) and benchmark reports go to your user folder:

* Windows: `%APPDATA%\Spellstrike` (paste this into the Explorer address bar)
* Linux: `~/.local/share/Spellstrike`

So a new build can replace the old folder without losing your settings. Put
your own commands in `autoexec.cfg` in that folder; it runs at every start.

## 7. Reporting a bug

Please send:

1. what you did, what you expected and what happened;
2. the build id: **@BUILD_ID@** (also in the window title and printed by the
   `version` console command);
3. `spellstrike.log` from your user folder (copy it right after the problem,
   before you start the game again: each start overwrites it);
4. if you can, a demo: type `record bug1` in the console, reproduce the
   problem, type `stop`, and attach `demos/bug1.gdem` from your user folder.
   A demo replays the match exactly, so we can see what you saw.
