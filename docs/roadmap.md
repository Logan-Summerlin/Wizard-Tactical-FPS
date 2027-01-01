# Roadmap

What is open, and what is deliberately not scheduled. The game today: Sunder 5v5 against bots or privately online, five
maps, 13 wands and foci, nine utilities, two archetypes, ten characters.

## Open

* **Playtests.** No person has judged the compact maps, the current arsenal or the pace; all balance comes from bot
  matches. Values in `items.gdf` are first values.
* **Minimum hardware.** 60 FPS at 720p on an Intel HD 520 with 2 GB of RAM has never been measured. The GPU timers for
  it exist. Decided with the results: one queued frame on Direct3D 11, drawing near walls first.
* **Bug:** on the Low preset the round shadow under a character is about 145 units across and can show round a corner.
* **To judge by eye and ear:** sky textures as BC1 (banding), sounds at their own sample rate.
* **High latency.** That the game is playable at 200 ms is measured with simulated networks and perfect aim, not felt by
  people. At 200 ms two shots in three at a running head miss, at 60 pictures a second also most at the body: the picture
  is older than `sv_maxunlag`.
* **Online.** Play between separate networks, on a public host, and with the packaged Windows build is untested. Home
  hosting needs a forwarded port; a relay or P2P is undecided. Creating and finding matches from the
  menu is [planned](online-play-plan.md), and so are the [machines](hosting-regions.md) for it.
* **Bots:** zoom, drops and jumps (navmesh links), reading splits and fakes, telling a human teammate the plan, a
  clearer skill difference on the shipped maps.
* **Simulation details:** a demo does not record the lag-compensation settings; triggers and sliding off a wall are not
  predicted; `prop_static` has no collision; the round time set in a map is not applied.
* **Art:** the voices are synthesised, characters and textures generated.
* **Undecided:** business model, launch platforms, final names, voice chat, ranked play.
* **Fair play:** the limits at which a player is kicked for their aim come from simulated hands; compare them with the
  counts of real players ([fair-play.md](fair-play.md)). A kicked player can connect again. Finer sight tests for projectiles and items.

## Designed, not built

The Mage, Necromancer, Knight and Archer; the Spellbook, Skirmish, Arena, Retakes and Practice modes (data in
`modes.gdf`); the Scrying Eye; timeouts, pauses and abandons; choosing a character.

## Not scheduled

Each needs a reason from the game first: an own map compiler, in-engine editors, a UI library, a scripting VM, a sound
compiler, HRTF audio, a Metal backend or accounts of our own.
