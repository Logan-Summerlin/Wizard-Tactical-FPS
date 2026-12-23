# Playtesting SPELLSTRIKE

A 5v5 tactical shooter where the guns are spells. In this **pre-alpha** you play full matches of **Sunder** (attack or
defend two sites) against bots on five maps. Art, sounds and voices are placeholders: **please judge the play and
whether you can read what happens, not the finish.**

## 1. Get the build

1. On GitHub open **Releases** and take the newest `mvp-*` pre-release.
2. Download the archive for Windows 10/11 (`…-windows-x64.zip`) or Linux (`…-linux-x64.tar.gz`, glibc 2.35 or newer,
   OpenGL 4.1).
3. Extract it anywhere and start `SPELLSTRIKE.exe` or `./spellstrike`. Nothing is installed. If Windows SmartScreen
   warns about an unsigned app, choose **More info → Run anyway**.

Read `PLAYTEST.md` in the archive before the first match: controls, rules, what each spell does, known issues.

## 2. What to play

| Session (about an hour) | What you do |
|---|---|
| 1. First start | Open every settings page, change the sensitivity, a key and the crosshair, restart: are the changes kept? Then a **Short** match on **Easy** on Ashford Keep. |
| 2. Core loop | Two **Short** matches on **Normal**, one per side. Buy something different every round. |
| 3. Maps | One **Short** match on each of the other four maps. |
| 4. Full match | One **Full** match on **Normal** on your favourite map. |
| 5. Variety | One match on **Hard**, one with **Archetypes: Off**; play both the Wizard and the Warlock. |

Try each weapon with both of its spells and each utility at least once, and plant and Seal the Rift yourself.

## 3. What we need to know

1. **Does it run?** Crashes, freezes, black screens, missing sounds.
2. **Is it fun?** Did you want another match? Best and most frustrating moment?
3. **Bots.** Does each difficulty feel right? Did one get stuck, act foolishly or know what it could not know?
4. **Spells and economy.** What is too strong, too weak or pointless? Did deaths feel fair? Could you afford what you
   wanted?
5. **Maps.** Right size? Do rushing teams meet within about 10 seconds, in changing places? Is a site or route hopeless?
   Could you ever see the enemy spawn from your own?
6. **Readability.** Can you tell the teams apart everywhere? Is anywhere too dark? Can you tell what hit you and where
   an area ends?
7. **Characters, voices, archetypes.** Anything annoying to hear or to play against?
8. **Feel and performance.** Movement, aim, recoil; frame rate (`cl_showfps 1`), graphics preset, memory of your PC.
9. **Menus and HUD.** What was confusing or hard to find?

## 4. How to report

One issue per bug; the impressions of a session can share one. Copy this:

```text
Build id:      (main menu, or the `version` console command)
System:        OS / CPU / GPU / memory / graphics preset
Matches:       how many, maps, length, difficulty, side, archetypes on or off
What happened: steps, what you expected, what you got
Ratings 1-5:   fun __  bots __  spell balance __  readability __  performance __
One more game? yes / no, and why
Attachments:   spellstrike.log, and a demo if you made one
```

The log is overwritten at every start: copy it right after a problem from `%APPDATA%\Spellstrike\` or
`~/.local/share/Spellstrike/`. For a bug you can repeat, type `record bug1` in the console, reproduce it, type `stop`
and attach `demos/bug1.gdem` from the same folder.
