# Playtesting SPELLSTRIKE

SPELLSTRIKE is a 5v5 tactical shooter where the guns are spells. This build
is the **offline MVP**: you play full **Sunder** matches (attack and defend a
bomb-site objective) on **Ashford Keep** against nine bots. The map layout is
final; the art and sound are placeholders. **Please judge the play, not the
look.**

## 1. Get the build

1. Open the repository on GitHub → **Releases** → the newest `mvp-*`
   pre-release (the repository is private: sign in with an account that has
   access).
2. Download the archive for your system and its `.sha256` file:
   * Windows 10 or 11 (x64, Direct3D 11): `SPELLSTRIKE-mvp-<version>-windows-x64.zip`
   * Linux x86-64 (glibc 2.35+, e.g. Ubuntu 22.04+, OpenGL 4.1):
     `SPELLSTRIKE-mvp-<version>-linux-x64.tar.gz`
3. Extract it anywhere and start `SPELLSTRIKE.exe` (Windows) or
   `./spellstrike` (Linux). Nothing to install. On Windows, SmartScreen may
   warn about an unsigned app: **More info → Run anyway**.

With the GitHub CLI:
`gh release download --repo Logan-Summerlin/Wizard-Tactical-FPS --pattern "*windows-x64.zip"`

Controls, the rules in one paragraph, useful console commands, known issues
and where the log is are in **`PLAYTEST.md` inside the archive**
([source](tools/package/PLAYTEST.md)). Read it once before your first match.

## 2. What to play

Do the sessions in order; one session is about one hour.

| # | Session | What you do |
|---|---|---|
| 1 | First start (15 min) | Start the game, open every Settings page, change your sensitivity, a key and the crosshair, quit, restart: are the changes still there? Then one **Short** match on **Easy** to learn the map. |
| 2 | Core loop | Two **Short** matches on **Normal**, one on each side (Covenant attack, Wardens defend). Buy something different every round. |
| 3 | Full match | One **Full** (MR12) match on **Normal**: halftime, side swap and, if you get there, overtime. |
| 4 | Variety | One match on **Hard**; one with **Archetypes: Off** (Classic); play both the **Wizard** and the **Warlock**. |

Across the sessions, try to use each of the 12 items (some belong to one
side only), the 4 utilities (Fog, Sunburst, Dragonfire, Thunder), the Grave
Bell, Ward, Ward + Hood and the Sealing Sigil at least once, and to plant and
Seal the Rift yourself.

## 3. Feedback we need most

In order of importance:

1. **Does it run?** Crashes, freezes, the game not starting, black screens,
   missing sounds. Always include your OS, CPU, GPU and the log (below).
2. **Is it fun?** After at least five matches against Normal bots: did you
   want to play one more game? What was the best moment, and the most
   frustrating one?
3. **Bots.** Does each difficulty feel right? Did a bot get stuck, do
   something silly, or seem to know things it couldn't see (wallhacking)?
   Note the round and roughly where on the map.
4. **Spells and economy.** Which items felt too strong, too weak, or
   pointless? Did kills feel fair (time to kill, hit registration)? Could you
   usually afford what you wanted, or were you always broke?
5. **Readability.** Can you tell the teams apart at a glance? Do you always
   know which site you are at and where the planted Rift is? Can you tell
   what hit you?
6. **Archetypes.** Is the Barrier, the Hex Mark or the Grave Bell fun to use?
   Is any of them annoying to play against?
7. **Feel and performance.** Movement, aiming, recoil (Arcane Drift); frame
   rate (`cl_showfps 1` in the console) and your graphics preset.
8. **Menus and HUD.** Anything confusing, hidden or hard to find.

Out of scope for this build: art quality, online play, other maps and modes.

## 4. How to report

Open a GitHub issue in this repository (or send it to the project owner),
one issue per bug; a play session's impressions can go in one issue. Copy
this:

```text
Build id:      (main menu, window title, or the `version` console command)
System:        OS / CPU / GPU / graphics preset
Matches:       how many, length, difficulty, side, archetypes on or off
What happened: steps, what you expected, what you got
Ratings 1-5:   fun __  bots __  spell balance __  readability __  performance __
One more game? yes / no, and why
Attachments:   spellstrike.log, and a demo if you made one
```

The log is overwritten at every start, so copy it right after a problem:
`%APPDATA%\Spellstrike\spellstrike.log` on Windows,
`~/.local/share/Spellstrike/spellstrike.log` on Linux. For a bug you can
repeat, type `record bug1` in the console (`` ` ``), reproduce it, type
`stop`, and attach `demos/bug1.gdem` from the same folder: a demo replays the
match exactly.
