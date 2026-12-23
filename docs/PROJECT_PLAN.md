# SPELLSTRIKE — Comprehensive Project Plan

> **Working title:** SPELLSTRIKE · **Engine:** Grimoire (general-purpose; SPELLSTRIKE is its first game) · **Genre:** 5v5 round-based tactical FPS, medieval fantasy, magic-first
> **Document status:** v0.2 · **Date:** December 2026. Revised on 2026-12-15 for the repository's current direction: third-party code through vcpkg (ADR-0015), a general-purpose engine (ADR-0016), one coding guide (ADR-0017) and scope rules for this roadmap (ADR-0018). What is built today is in [§19.1](#191-phases).
>
> Every name in this document (game, engine, factions, spells, maps) is a placeholder. Every number (prices, damage, timings, budgets) is an initial tuning target to be validated in playtests and on reference hardware, not a final value.

---

## Table of Contents

1. [Executive Summary](#1-executive-summary)
2. [Vision and Design Pillars](#2-vision-and-design-pillars)
3. [Target Hardware and Performance Budgets](#3-target-hardware-and-performance-budgets)
4. [Programming Language and Technology Stack](#4-programming-language-and-technology-stack)
5. [Engine Architecture (Grimoire Engine)](#5-engine-architecture-grimoire-engine)
6. [Rendering: The Late-90s Look](#6-rendering-the-late-90s-look)
7. [Movement System](#7-movement-system)
8. [Networking](#8-networking)
9. [Gameplay Design](#9-gameplay-design)
10. [Spell System Architecture](#10-spell-system-architecture)
11. [AI: Minions and Bots](#11-ai-minions-and-bots)
12. [Audio](#12-audio)
13. [UI and HUD](#13-ui-and-hud)
14. [Maps and Level Design](#14-maps-and-level-design)
15. [Art Production Specifications](#15-art-production-specifications)
16. [Tools and Content Pipeline](#16-tools-and-content-pipeline)
17. [Security and Anti-Cheat](#17-security-and-anti-cheat)
18. [Testing, QA and Performance Engineering](#18-testing-qa-and-performance-engineering)
19. [Production Roadmap](#19-production-roadmap)
20. [Team and Staffing](#20-team-and-staffing)
21. [Risks and Mitigations](#21-risks-and-mitigations)
22. [Legal and IP Guardrails](#22-legal-and-ip-guardrails)
23. [Open Decisions](#23-open-decisions)
- [Appendix A: Default Cvars](#appendix-a-default-cvars)
- [Appendix B: Glossary](#appendix-b-glossary)
- [Appendix C: Recommended Reading](#appendix-c-recommended-reading)

---

## 1. Executive Summary

**SPELLSTRIKE** is a 5v5, round-based, competitive tactical first-person shooter in which the guns are spells. Two factions fight over two *Ley Nexus* sites in a bomb-defusal-style mode called **Sunder**: the **Ashen Covenant** (attackers) tries to plant and detonate a **Rift Seed**, and the **Lantern Wardens** (defenders) try to stop the plant or **Seal** the seed before it erupts.

Players earn gold each round and spend it on **spell foci** (staves, tomes, lances: the rifle/SMG/sniper equivalents), **wands** (pistols), **scrolls and runes** (grenades), and **wards** (armor). Before the match each player picks one of six **archetypes**: Wizard, Warlock, Mage, Necromancer, Knight or Archer. An archetype grants one passive and one free signature spell per round; everything else comes out of the shared spell arsenal. Knights' blades and Archers' bows add medieval flavor, but the game is overwhelmingly about magic. The core shooting backbone is hitscan bolt magic (lightning, arcane), supported by projectiles (fireballs, frost shards, arrows), area spells (fog, fire, frost) and summons (skeletons and thralls).

Movement follows the GoldSrc and Quake lineage: air strafing, strafe-jumping, crouch-jumps and ramp sliding. It is tempered by Counter-Strike's accuracy-versus-speed rules, so mobility is a skill that never replaces stopping to cast precisely.

The game runs on a custom engine, **Grimoire**. Grimoire deliberately caps its feature set at what a high-end PC engine could do around 2001: brush-built BSP worlds, PVS visibility, radiosity lightmaps, animated light styles, colored dynamic lights, sprite and beam effects, detail textures and cube-map reflections. Engineering practices are modern: data-oriented C++, automated tests, profiling and CI. This feature ceiling is what produces the look of *Counter-Strike 1.6*, *Half-Life*, *Quake II* and *Halo: Combat Evolved*, and it is also what lets a full 5v5 match run at **60+ FPS on a 2 GB RAM laptop with integrated graphics**.

Grimoire is a **general-purpose engine**, and SPELLSTRIKE is the first game built on it ([ADR-0016](adr/ADR-0016-general-purpose-engine.md)). The engine names no game and knows no spell, team or round. Everything that makes this game SPELLSTRIKE lives in the game's own code (`game/`, `apps/`) and data (`content/`). The roadmap builds the game on the engine: it adds to the engine only what the game needs next and another game could use unchanged, and it adds nothing ahead of need ([§5.11](#511-the-enginegame-boundary), [§19.0](#190-scope-rules-for-every-phase)).

### Key decisions at a glance

| Area | Decision | Short rationale |
|---|---|---|
| **Programming language** | **C++20**, restricted "engine subset" (no exceptions or RTTI at runtime, explicit memory) | Best performance and memory control, the ecosystem every library we need is written for, best debuggers and profilers, largest hiring pool. See [§4](#4-programming-language-and-technology-stack). |
| Engine | Custom **Grimoire** engine, not Unreal, Unity or Godot; **general-purpose**, with SPELLSTRIKE as its first game | Exact fit for BSP/lightmap rendering and competitive netcode, and a footprint small enough for 2 GB machines. The engine/game boundary is checked by tools ([§5.11](#511-the-enginegame-boundary)). |
| **Scope** | Each phase builds the game. Engine and tool work is pulled by a game need of that phase, in a form any game could use; nothing is added before its first use | Keeps the codebase small and the engine reusable ([§19.0](#190-scope-rules-for-every-phase), [ADR-0018](adr/ADR-0018-roadmap-scope.md)). |
| Platform layer | **SDL3** | Windowing, raw mouse input, gamepads, threads. Mature, zlib license. |
| Graphics API | **sokol_gfx**: Direct3D 11 on Windows, OpenGL 4.1 core on Linux, Metal on macOS later. GLSL shaders cross-compiled with **sokol-shdc** | D3D11 has the most robust Intel/AMD integrated-GPU drivers on Windows; GL 4.1 core covers Linux and Steam Deck ([ADR-0004](adr/ADR-0004-sokol-gfx-rhi.md), D-23). |
| World format | Brush-based **BSP + PVS + baked radiosity lightmaps**, authored in **TrenchBroom**, compiled by `grimc` through the external **ericw-tools** | The defining technique of the target era. Doubles as an anti-wallhack relevancy structure for netcode. |
| Netcode | Authoritative dedicated servers, **64 Hz tick**, Quake 3/Source-style delta snapshots, client prediction, lag compensation, server-side fog-of-war | Proven competitive-shooter model. |
| Transport | **Valve GameNetworkingSockets** (BSD-3) behind an abstraction; **ENet** during prototyping | Encryption, reliability and optional Steam Datagram Relay. |
| Audio | **miniaudio** plus a custom spatializer with BSP occlusion | Small, public-domain/MIT-0, fast. |
| Gameplay content | **Data-driven spells** composed from C++ effect primitives; no scripting VM in the simulation for v1 | Deterministic, fast, designer-tunable with hot reload. |
| Minimum spec | 2 GB RAM, Intel HD Graphics 520 / AMD Radeon Vega 3, dual-core 2.0 GHz | **60 FPS at 1280×720**, Low preset. |
| Memory ceiling | **640 MB hard cap** (CPU and GPU combined), 480 MB typical | Integrated GPUs allocate "VRAM" from the same 2 GB. |
| Timeline | About **24 months to 1.0**, with 12–16 people at peak | Phased, with go/no-go gates. See [§19](#19-production-roadmap). |

---

## 2. Vision and Design Pillars

### 2.1 Elevator pitch

> *Counter-Strike's round economy and bomb-site tension, Valorant's utility play, and Search-and-Destroy's one-life stakes, but every gun is a spell. It moves like Quake and Half-Life, looks like a 2001 LAN party, and runs on the laptop in your closet.*

### 2.2 Pillars

| # | Pillar | What it means in practice |
|---|---|---|
| 1 | **Spells are guns** | Engagements are decided by aim, positioning and timing. Primary bolt spells are hitscan with learnable recoil ("Arcane Drift") patterns and one-shot headshots. Projectiles, splash and summons are specialist and utility tools, never the spammy default. |
| 2 | **Information wins rounds** | Sound (footsteps, cast sounds), light (fireballs illuminate the caster), vision control (Fog Scrolls, Sunburst Runes), and recon (Scrying Eye, Hawk Familiar, skeleton scouts). The server only reveals what you could legitimately know. |
| 3 | **Movement mastery, tactical restraint** | GoldSrc/Quake air control and strafe-jumping give a high skill ceiling, but casting accuracy collapses while running or airborne. Counter-strafing and walking silently matter. |
| 4 | **Readable in a quarter second** | Every spell's school, danger radius and owner side must be identifiable in under 250 ms at 720p. Magic is the most saturated thing on screen, and environments stay muted. |
| 5 | **Runs on a potato** | 2 GB RAM and integrated graphics are design inputs. Every feature has a budget, and budgets are enforced by code and CI. |
| 6 | **Classic PC culture** | Drop-down console, cvars, config files, binds, community dedicated servers, LAN, demos and `timedemo`, a server browser, and moddable maps with public tools. |

### 2.3 What we take from each inspiration

| Inspiration | We take | We leave behind |
|---|---|---|
| **Counter-Strike 1.6 / GO / 2** | Round economy and loss bonus, two-site bomb layout, buy zones and menus, recoil patterns, accuracy versus movement, silent walking, wallbangs, utility lineups, smoke clearing with explosives, console culture | Real-world guns, its names and its maps |
| **Valorant** | Small per-character signature abilities, half-way defuse checkpoint, fog-of-war anti-wallhack networking, utility-rich rounds | Full hero kits and ultimates (for v1) |
| **Call of Duty: Search and Destroy** | One-life rounds with *preset loadouts* (our **Spellbook** mode), fast time-to-kill | Killstreaks, aim-down-sights-centric gunplay |
| **Quake / Quake II** | Air control, strafe-jumping, rocket-jump physics (fireball jumping), animated light styles, colored dynamic lights, particle trails, BSP/PVS, demos and `timedemo`, console | Arena pickups in the competitive mode (kept for Arena FFA) |
| **Half-Life / GoldSrc** | Movement constants and feel, crouch-jumping, ladders, studio-model-style animation, sprites and electric beams, texture naming conventions, HUD sensibility | — |
| **Halo: Combat Evolved (PC)** | Detail textures, cube-map reflections, team "change-color" masks, self-illumination, fog planes, lens flares, distant 3D skies, the overheat mechanic (used for beam spells) | Regenerating shields, vehicles |

### 2.4 Non-goals for 1.0

- Single-player campaign or story mode (lore lives in maps, flavor text and voice lines).
- Vehicles, open worlds, battle royale, more than 32 players per server.
- Photoreal rendering, PBR, real-time global illumination or ray tracing (see the feature ceiling in [§6.2](#62-the-2001-feature-ceiling)).
- Console ports and cross-play (the architecture keeps the door open; see the language choice).
- User scripting on competitive servers.
- Mobile.
- Engine or tool features that no phase of this game needs: a second game, a generic gameplay framework, a level editor of our own, a scripting VM. The engine stays general so that these remain possible; this plan builds none of them ([§19.0](#190-scope-rules-for-every-phase)).

---

## 3. Target Hardware and Performance Budgets

### 3.1 System requirements

| | **Minimum** | **Recommended** | **Competitive (high refresh)** |
|---|---|---|---|
| OS | Windows 10 64-bit; Linux x86-64 (glibc 2.31+, Mesa 22+); SteamOS | Windows 10/11 64-bit | Same |
| CPU | 2 cores / 4 threads @ 2.0 GHz with SSE4.2 (e.g. Intel Core i3-6006U, Pentium Gold 4415U, AMD Ryzen 3 2200U) | 4 cores @ 2.5+ GHz (e.g. i5-8250U, Ryzen 5 3500U) | 6 cores @ 3.5+ GHz |
| RAM | **2 GB** | 4 GB | 8 GB |
| GPU | **Intel HD Graphics 520 / AMD Radeon Vega 3** (Direct3D 11 FL 11_0 or OpenGL 4.1 core) | Intel Iris Xe / AMD Vega 8 / GeForce GTX 750 Ti | GTX 1050 Ti / RX 570 or better |
| Storage | 2 GB free; HDD or eMMC is fine | SSD | SSD |
| Network | 256 kbit/s broadband | Same | Same |
| **Target** | **60 FPS @ 1280×720, Low** | **144 FPS @ 1920×1080, Medium** | **240+ FPS @ 1920×1080, High** |

*Stretch goal:* playable (45+ FPS) on Intel HD Graphics 4400-class hardware at 1024×768 with the Classic preset.

Instruction-set baseline is **x86-64-v2 (SSE4.2, no AVX)**, because many Pentium and Celeron chips in budget laptops lack AVX. 32-bit Windows is not supported.

### 3.2 Why 2 GB is achievable

- *Counter-Strike 1.6* required 96 MB of RAM. *Halo: Combat Evolved* (PC) required 128 MB of RAM and a 32 MB GPU. Grimoire's budgets are roughly 4–5× Halo CE's, which buys modern resolutions, more audio and safety margin, not a modern feature set.
- Late-90s content is small: a 256×256 BC1-compressed texture with mipmaps is about 43 KB, so an entire map's world textures fit in tens of megabytes.
- No streaming system, virtual texturing or shader permutation explosion is needed. A map loads fully into memory and stays there.

### 3.3 Memory budget (client, minimum spec)

A 2 GB Windows 10 machine typically has only 0.7–0.9 GB available to applications after the OS, drivers and background services. **Integrated GPUs allocate textures and buffers from that same system RAM**, so CPU and GPU allocations share one budget.

| Category | Budget | Notes |
|---|---:|---|
| Executable, code, third-party libs | 40 MB | Release build, stripped |
| Engine core (heaps, pools, console, entity storage) | 32 MB | Fixed-capacity pools |
| Map data (BSP, PVS, collision, light grid, navmesh) | 64 MB | One map is at most 26 MB (`content/game.gdf`); a client with a listen server holds it twice. 48 MB until D-43 |
| World textures (GPU) | 64 MB | BC1/BC3 with mipmaps |
| Lightmap atlases (GPU) | 32 MB | RGBA8 RGBM, up to 8 × 1024² pages |
| Characters, viewmodels, props (meshes and textures) | 64 MB | Including 3 LODs |
| Effects (sprite atlases, particle and decal pools) | 24 MB | |
| Audio (decoded SFX, streaming buffers, VoIP) | 64 MB | Music and ambience streamed |
| UI and fonts | 16 MB | |
| Network, demo and snapshot buffers | 8 MB | |
| Driver, swap chain, depth buffer and miscellaneous | 96 MB | Estimated, measured per driver |
| **Headroom** | 136 MB | |
| **Hard ceiling** | **640 MB** | Typical match target: **480 MB** |

Budgets are tracked per category by the engine allocators and reported with the `mem_report` console command. Dev builds assert when a category exceeds its budget, and CI fails a map or content build that would exceed it.

### 3.4 CPU frame budget (client, minimum spec, 60 FPS)

Target: **≤ 8 ms on the main thread**, which leaves headroom on a 2-core CPU for the OS, the graphics driver's thread and the audio thread.

| System | Budget (ms) |
|---|---:|
| OS events, input, console, UI logic | 0.3 |
| Network receive, snapshot decode and apply | 0.4 |
| Client prediction (re-simulating up to ~10 ticks) | 0.6 |
| Client game logic (effect spawning, sound events) | 0.5 |
| Animation sampling and skinning setup (10 players, 12 minions, viewmodel) | 0.8 |
| Particles, beams, decals | 0.8 |
| Visibility (PVS, frustum, dynamic light assignment) | 0.4 |
| Render command building and submission | 2.5 |
| Slack | 1.7 |
| **Main thread total** | **8.0** |
| Audio mixing (own thread) | ~1.0 |

### 3.5 GPU budget (minimum spec iGPU at 1280×720)

| Item | Limit |
|---|---|
| GPU frame time | ≤ 12 ms |
| Visible world triangles | ≤ 60k (typical 20–40k) |
| Total triangles per frame | ≤ 150k |
| Draw calls | ≤ 800 |
| Material/texture switches | ≤ 300 |
| Dynamic lights per frame / per surface | 16 / 4 (Low), 8 (High) |
| Visible particles | ≤ 2,000 |
| Average overdraw | ≤ 2.5×, worst case (inside fog) ≤ 6× |
| Render targets | Back buffer and depth, plus one small target for flash afterimage; optional MSAA |

### 3.6 Network budget

| Item | Value |
|---|---|
| Server tick rate | 64 Hz. The tick rate is a project setting in the manifest, so a 128 Hz option for LAN and tournaments needs no engine change; it is offered only if organisers ask for it |
| Snapshot rate / command rate | 64/s each; each command packet carries the last 3 commands for loss resilience |
| Downstream per client | 15–40 KB/s typical, `rate` cap 96 KB/s |
| Upstream per client | ~6–8 KB/s |
| Max datagram | 1,200 bytes (larger messages fragmented) |
| Interpolation delay | 2 snapshots (31.25 ms) |
| Maximum lag compensation | 200 ms |
| Supported latency | Good ≤ 120 ms, playable ≤ 200 ms |

### 3.7 Server, disk and load budgets

| Item | Target |
|---|---|
| Dedicated server CPU | ≤ 2 ms average per tick (≤ 13% of a 15.6 ms tick) for 10 players, 12 minions and 60 projectiles; one match per vCPU |
| Dedicated server RAM | ≤ 128 MB per match process |
| Install size | ≤ 1.5 GB (3 maps plus all content at launch) |
| Map load time | ≤ 15 s from HDD/eMMC, ≤ 5 s from SSD |
| Cold start to main menu | ≤ 5 s |

---

## 4. Programming Language and Technology Stack

### 4.1 Language evaluation

Weighted 1–5 scores (5 is best) against the requirements of this specific project: a custom low-footprint engine, competitive netcode, and a small-to-mid-sized team.

| Criterion (weight) | C++20 | Rust | C11 | Odin | Zig | C# (.NET / FNA) |
|---|:-:|:-:|:-:|:-:|:-:|:-:|
| Performance and memory control (25%) | 5 | 5 | 5 | 5 | 5 | 3 |
| Ecosystem for this engine type (20%) | 5 | 3 | 4 | 3 | 3 | 3 |
| Debugging and profiling tools (15%) | 5 | 4 | 4 | 3 | 2 | 4 |
| Hiring pool and reference material (15%) | 5 | 3 | 4 | 2 | 2 | 4 |
| Iteration speed (10%) | 3 | 2 | 3 | 4 | 3 | 5 |
| Memory safety (10%) | 2 | 5 | 1 | 3 | 3 | 4 |
| Platform reach, consoles later (5%) | 5 | 3 | 5 | 3 | 3 | 3 |
| **Weighted score** | **4.50** | 3.75 | 3.90 | 3.45 | 3.20 | 3.60 |

**Decision: C++20, used as a restricted "engine subset."**

- **Ecosystem fit.** Every library on our list (SDL3, sokol, miniaudio, GameNetworkingSockets, Recast/Detour, Tracy) is native C or C++. Nearly all public material on BSP renderers, Quake-family movement and Source-style netcode is in C or C++.
- **Footprint.** No garbage collector and no runtime, so there are no GC hitches in a competitive shooter, and the 640 MB ceiling can be met.
- **Tooling.** Visual Studio, RenderDoc, Tracy, PIX, perf, sanitizers and libFuzzer are all first-class.
- **Reach.** Every console SDK is C++, so a later port stays possible.

Why not the runners-up:

- **Rust** was the strongest alternative, mainly for memory safety in packet parsing. It lost on ecosystem fit (its graphics stack, wgpu, no longer has a Direct3D 11 backend, our best path on old Intel iGPUs), compile times, and gameplay iteration friction.
- **C# / .NET** lost on GC pauses and memory overhead at the 2 GB target.
- **C11** is viable (Quake was written in C), but C++ gives safer abstractions for tools and containers.
- **Odin and Zig** are promising but carry ecosystem, hiring and stability risk.

**Mitigating C++'s safety weakness:** all network and file parsing goes through bounds-checked `BitReader`/`ByteReader` types and is fuzzed continuously (libFuzzer). CI runs ASan and UBSan builds of the server and client, clang-tidy, and warnings-as-errors.

### 4.2 Secondary languages

| Language | Use |
|---|---|
| **GLSL 4.10** | All shaders. Cross-compiled by sokol-shdc to HLSL 5 (D3D11), GLSL 4.10 and MSL. |
| **Python 3** | Build and asset scripts, design calculators (`tools/design`), CI checks (`tools/ci`, `tools/dev.py`). |
| **GDF** (Grimoire Definition Format) | A KeyValues/SJSON-style text format for spells, items, archetypes, materials, effects and game-mode rules. Hot-reloadable. |
| **Go** (optional) | Back-end web services (master server, matchmaking, stats) from Phase 4, in a **separate repository**, and only where the store platform's own services do not cover the need ([§8.10](#810-server-infrastructure)). |
| **Luau** (post-launch idea) | Sandboxed scripting for community game modes on non-competitive servers. **Not part of this plan:** no scripting VM is built before 1.0 (ADR-0010, ADR-0016). |

### 4.3 Build versus buy: why a custom engine

| Option | Pros | Cons | Verdict |
|---|---|---|---|
| Unreal Engine 5 | AAA tooling, built-in replication | Memory and GPU floor far above a 2 GB / iGPU target; the modern renderer fights the retro look; royalties | No |
| Unity 6 | Fast iteration, C# | GC hitches and runtime overhead; competitive lag compensation is custom work anyway; BSP/PVS pipeline absent | No |
| Godot 4 | MIT license, lightweight | No BSP/PVS/radiosity pipeline of this kind; high-level networking not built for lag-compensated competitive play; core systems would be rewritten in C++ modules anyway | Plan C |
| Quake-family open-source engine (ioquake3, FTEQW, DarkPlaces) | Exactly the right technology already working: BSP, PVS, netcode, movement | GPL-2 requires the whole game's source to be released under the GPL; 25-year-old C code; hard to extend for summons, lag compensation and modern tooling | Plan B, only if open-sourcing the game is acceptable |
| **Custom Grimoire engine** | Exact fit; tiny footprint; we own the IP; period techniques are thoroughly documented; modern libraries remove most grunt work | Engineering cost; needs experienced engine programmers | **Chosen** |

The period aesthetic is a **scope reducer**: we are building a 2001-class engine with 2026 tools, libraries and hardware headroom, not a modern AAA engine.

### 4.4 Third-party libraries

All runtime dependencies use permissive licenses (no GPL linkage), so commercial distribution stays open.

**A library is added in the change that first uses it, never in advance** ([§19.0](#190-scope-rules-for-every-phase), rule 4; [ADR-0015](adr/ADR-0015-vcpkg-dependencies.md) says how). The Status column says where each one stands; `third_party/VERSIONS.md` has the pinned versions of the ones in use.

| Library | Purpose | License | Used in | Status |
|---|---|---|---|---|
| SDL3 | Window, raw mouse, keyboard, gamepad, threads, timers | zlib | Client | In use |
| sokol_gfx + sokol-shdc | Thin graphics API (D3D11, GL 4.1 core, Metal) and shader cross-compiler | zlib | Client, tools | In use |
| miniaudio | Audio device, mixing, resampling, decoding | Public domain / MIT-0 | Client | In use |
| ENet | Plain UDP channels for LAN, lab and internal play | MIT | Client, server | In use; replaced by GameNetworkingSockets for internet play |
| LZ4 | Pack compression at runtime | BSD-2 | All | In use |
| xxHash | Asset IDs, checksums | BSD-2 | All | In use |
| stb_image, stb_truetype, stb_vorbis | Image decoding (tools), font rasterization, Ogg decoding | Public domain / MIT | Tools, client | In use |
| cgltf | glTF 2.0 import | MIT | Tools | In use |
| meshoptimizer | Vertex cache optimization, quantization | MIT | Tools | In use |
| bc7enc_rdo / rgbcx | BC1/BC3/BC4 texture compression | MIT / public domain | Tools | In use |
| Tracy | Frame profiler | BSD-3 | Dev builds | In use |
| doctest | Unit tests | MIT | Tests | In use |
| GameNetworkingSockets | Encrypted reliable and unreliable UDP; Steam Datagram Relay when on Steam | BSD-3 | Client, server | Implemented for direct IP (ADR-0021) |
| Recast / Detour | Navmesh generation and pathfinding for minions and bots | zlib | Tools, server | Planned: with the first bots that navigate (offline MVP, ADR-0019) |
| Opus | Voice chat codec | BSD-3 | Client, server relay | Planned: Phase 4, only if open decision 8 chooses in-house voice |
| Steamworks SDK | Distribution, auth, relay, Workshop | Proprietary (free) | Release | Planned: Phase 5 |
| Clay | UI layout for menus | zlib | Client | Only if a menu needs flow layout that the HUD's anchor layout cannot express ([§13.4](#134-technology)) |
| Dear ImGui | Developer tools and debug UI | MIT | Dev builds | Only with the first in-game developer tool that the console and hot reload cannot replace ([§10.6](#106-tooling)) |
| zstd | Compression of downloads and patches | BSD-3 | Tools, patcher | Only if patches are delivered outside a store platform |
| Embree | Ray tracing for a native lightmap baker | Apache-2.0 | Tools only | Not scheduled: the native map compiler is deferred ([§14.5](#145-map-build-pipeline), ADR-0018) |
| *TrenchBroom* | Level editor (external application) | GPL-3, used as a separate tool, never linked | Content | In use |
| *ericw-tools* | The BSP, visibility and light compilers that `grimc` drives | GPL, run as a separate process, never linked | Content | In use |

### 4.5 Graphics API strategy

- **sokol_gfx** gives a small, explicit API with **D3D11** (the Windows default, since Intel and AMD D3D11 drivers have historically been more reliable than their Windows OpenGL drivers), **OpenGL 4.1 Core** (Linux, Steam Deck, Windows fallback; the pinned sokol_gfx and sokol-shdc no longer support GL 3.3, D-23) and **Metal** (macOS, post-launch).
- The renderer stays inside the **D3D11 FL 11_0 / GL 4.1 core intersection**: vertex and fragment shaders, uniform blocks, instancing, texture arrays, MSAA. It does **not** require compute shaders, geometry or tessellation shaders, bindless resources or Vulkan.
- Shaders are written once in GLSL 4.10 with sokol-shdc annotations and compiled offline for every backend. There are no runtime shader permutations beyond a small, fixed set of compile-time variants.

### 4.6 C++ coding standard (summary)

The binding standard is the [coding guide](design/coding-guide.md) ([ADR-0017](adr/ADR-0017-coding-guide.md)); this is its summary.

- **Correct, then clear, then simple, then fast.** One job per function (clang-tidy rejects more than 150 lines or a cognitive complexity above 100), one definition of every constant, format and rule, and no code, option or dependency before something uses it.
- **C++20** on MSVC 2022, Clang 18 and GCC 13. Builds use **CMake**; third-party libraries come from **vcpkg** in manifest mode, pinned to exact versions (`vcpkg.json`, `third_party/VERSIONS.md`; ADR-0015 replaced the original vendoring in `third_party/`).
- **No exceptions and no RTTI** in runtime code (`-fno-exceptions -fno-rtti`). Errors are return values or `Result<T>`.
- **No heap allocation in steady-state frames.** Engine containers (`FixedArray`, `Span`, `Pool<T>`, `HandleMap`, `StringId`) take explicit allocators. A debug allocator hook counts per-frame allocations and asserts on any.
- **Data-oriented, POD-first.** Virtual functions only at module seams (RHI, transport, filesystem backends).
- **Shared simulation code** (`game/shared`) must be deterministic given its inputs: no globals, no wall-clock reads, only seeded RNG streams keyed by `(tick, entity)`, `-ffp-contract=off` / `/fp:precise`, and never `-ffast-math`. Exact cross-platform bit-equality is *not* required, because the server is authoritative. Consistency just keeps prediction errors near zero.
- **STL is allowed in tools**, and restricted in runtime hot paths.
- clang-format, clang-tidy, warnings as errors. Every new module needs unit tests and a design note. The Definition of Done is in [quality.md](design/quality.md) (ADR-0014).
- Architecture Decision Records (ADRs) live in `docs/adr/`. This plan's major choices became ADR-0001 through ADR-0013 in Phase 0 (content formats got their own record). Later decisions: quality gates (0014), vcpkg (0015), the general-purpose engine (0016), the coding guide (0017) and this roadmap's scope rules (0018).

---

## 5. Engine Architecture (Grimoire Engine)

### 5.1 Principles

1. **2001 feature ceiling, 2026 engineering.** Period-limited rendering and simulation features, built with modern practices: data-oriented design, tests, profiling, CI and sanitizers.
2. **One codebase, three products:** the client, the headless dedicated server and the content tools share the same engine modules.
3. **Server-authoritative simulation.** Gameplay rules live in shared code that the server runs authoritatively and the client runs for prediction.
4. **Fixed-tick simulation, variable-rate rendering.** Simulation runs at 64 Hz on both sides. Rendering and mouse look run as fast as the hardware allows.
5. **Budgets are code.** Memory, frame time and content limits are asserted in dev builds and checked in CI.
6. **Everything tunable without recompiling:** cvars for engine and rules, GDF files for content.
7. **A general-purpose engine with one production game.** `engine/` names no game and holds no game rule. SPELLSTRIKE is everything in `game/`, `apps/` and `content/`. A second, small project (`examples/sandbox`) is built on the engine alone and played to the end in CI, which tests the boundary on every commit ([§5.11](#511-the-enginegame-boundary), ADR-0016).
8. **Pulled, not pushed.** A module, tool, option or library enters the tree in the change that first uses it. The roadmap schedules game features, and engine work follows from them ([§19.0](#190-scope-rules-for-every-phase)).
9. **The smallest codebase that does the job.** Data before code, an existing module before a new one, an existing library before our own implementation, and code that nothing calls is deleted ([coding guide](design/coding-guide.md) §4 and §5).

### 5.2 Module map

The map shows the tree as it is today. A dashed box or arrow is planned and does not exist yet. [architecture.md](design/architecture.md) has the exact dependency graph and is the working contract.

```mermaid
flowchart TB
    subgraph Executables
        CL["spellstrike (client + listen server)"]
        DS["spellstrike_ds (headless dedicated server)"]
        SB["grim_sandbox (examples/sandbox: a second project, engine only)"]
        TL["tools: grimc, texc, modelc, pakc, defc"]
    end
    subgraph Game["Game: SPELLSTRIKE"]
        GC["game/client: view, HUD, effects, input, demos"]
        GCN["game/client_net: prediction, interpolation (no rendering)"]
        GSV["game/server: rules, economy, lag compensation, relevancy, bots"]
        GSH["game/shared: pmove, spells, entities, damage, netfields"]
    end
    subgraph Engine["Engine: Grimoire (names no game)"]
        CORE["core: memory, containers, math, cvars, console, GDF, jobs"]
        FMT["formats: on-disk layouts shared with the tools"]
        FS["fs: virtual filesystem, .gpk packs"]
        BSP["bsp: map loading, PVS, light grid"]
        COLL["collision: brush traces, hulls, hitboxes"]
        ANIM["anim: skeletal sampling, blending"]
        NET["net: transports, channels, fake lag and loss"]
        PLAT["platform: SDL3 window, input"]
        REND["render: sokol_gfx RHI, world, models, effects, 2D"]
        AUD["audio: miniaudio mixer, 3D, occlusion"]
        NAV["nav: navmesh queries (planned, offline MVP)"]
    end
    CL --> GC
    GC --> GCN
    GC --> GSV
    DS --> GSV
    GCN --> GSH
    GSV --> GSH
    GC --> REND
    GC --> AUD
    GCN --> NET
    GSV --> NET
    GSV -.-> NAV
    GSH --> BSP
    GSH --> COLL
    GSH --> ANIM
    REND --> PLAT
    SB --> BSP
    SB --> COLL
    TL --> BSP
    TL --> FMT
    BSP --> CORE
    COLL --> CORE
    NET --> CORE
    FS --> CORE
    style NAV stroke-dasharray: 5 5
```

| Module | Responsibility | Key dependencies |
|---|---|---|
| `engine/core` | Arenas and pools, containers, math, `StringId`, logging, cvars, console and command buffer, the GDF parser, the project manifest and the entity schema, bitstreams, RNG, job system, profiling hooks, time | Tracy (profiling builds) |
| `engine/formats` | The on-disk layouts that tools write and the runtime reads: `.gbsp`, `.gpk`, `.gtex`, `.gmdl`. Headers only | — |
| `engine/fs` | Virtual filesystem, search paths, `.gpk` packs | LZ4, xxHash |
| `engine/bsp` | `.gbsp` loading, leaf lookup, PVS, the entity lump, light grid queries | — |
| `engine/collision` | Brush-model traces (point, ray, AABB sweep), point contents, movers, hitbox (OBB) raycasts | — |
| `engine/anim` | Skeletal sampling, blending, upper/lower body layering, attachments, hitbox transforms | — |
| `engine/net` | Transport abstraction (loopback, ENet; GameNetworkingSockets by default), channels, clock sync, fake lag and loss | ENet |
| `engine/platform` | Window, raw mouse input, keyboard, clipboard, user paths. Gamepads are added with the first game feature that reads one | SDL3 |
| `engine/render` | RHI wrapper with budget tracking; world, model, sprite, particle, beam, decal and sky renderers; 2D batcher; fonts | sokol_gfx |
| `engine/audio` | Mixer, voice management, 3D spatialization, occlusion, streaming. Voice-chat playback is added only if open decision 8 chooses in-house voice | miniaudio |
| `engine/nav` *(planned, Phase 3)* | Navmesh loading and path queries for any game's computer-controlled characters. Created together with the first minion | Detour |
| `game/shared` | Player movement (pmove), entity definitions, spell effect primitives, status effects, damage model, netfield declarations | core, fs, bsp, collision, anim |
| `game/server` | Authoritative tick loop, round rules and economy, lag compensation, relevancy, bots, server demos, the network server. Minion AI is added in Phase 3 | shared, net (and nav from Phase 3) |
| `game/client_net` | Client netcode without rendering: connection, prediction and reconciliation, interpolation. The headless test client uses it | shared, net |
| `game/client` | Camera and viewmodel, effects, HUD, input, sound events, demo playback, the in-process listen server. Menus are added in Phase 2 | client_net, server, render, audio, platform |
| `tools/*` | `grimc` (maps), `texc` (textures), `modelc` (models), `pakc` (packs), `defc` (definition files: schema checks, generated editor file and catalogue) | core, fs, bsp, anim, formats; cgltf, meshoptimizer, rgbcx, stb |
| `examples/sandbox` | A second project that uses only the engine: its own rules, host, manifest, entity schema and map | core, fs, bsp, collision |

**Dependency rules:** `engine/*` never includes `game/*` and names no game. `game/shared` never includes render, audio, platform or net. `game/server` and `game/client_net` never include render, audio or platform, so the dedicated server binary links none of them. `examples/*` and the tools use only non-graphical engine modules and never include `game/*` (`movelab`, which runs pmove headless, is the one recorded exception). `tools/ci/check_arch.py` checks every rule on each push; the rules are in `tools/ci/arch_rules.json`.

### 5.3 Executables and process model

| Executable | Contains | Notes |
|---|---|---|
| `spellstrike` | Engine, `game/client`, and `game/server` for listen servers | Offline practice with bots runs a real server in-process over a **loopback transport**, so every mode exercises the networked code path. |
| `spellstrike_ds` | Engine without render or audio, plus `game/server` | Headless on Linux and Windows; ~30 MB binary; ≤ 128 MB RAM per match; one process per match. |
| `grimc`, `texc`, `modelc`, `pakc`, `defc` | Tools | Command-line, used by artists, designers and CI. They take a project's files as arguments and contain nothing about SPELLSTRIKE. |
| `grim_sandbox` | Engine without render or audio, plus the sandbox example's own rules | Headless. CI compiles its map through the real pipeline and plays it to the end. |

A host executable takes its identity from the project manifest, `content/game.gdf`: display name, version, user directory, tick rate and budget profile ([projects.md](design/projects.md)). The engine code in `spellstrike` and `grim_sandbox` is the same.

### 5.4 Main loop and timing

Simulation runs at a fixed 64 Hz tick on both client and server. The client renders at an uncapped (or `fps_max`) rate, applies mouse look every frame for minimal input latency, and interpolates the local player between predicted ticks.

```cpp
// Client main loop (simplified)
constexpr double TICK = 1.0 / 64.0;

while (running) {
    const double now = platform::time_seconds();
    const double dt  = std::min(now - last_time, 0.25);   // clamp long hitches
    last_time = now;

    platform::pump_events();                 // SDL3 events, raw mouse deltas
    view.apply_mouse_look(input.mouse_delta);  // aim updates every frame
    net::receive();                          // snapshots and reliable messages

    accumulator += dt;
    while (accumulator >= TICK) {
        UserCmd cmd = input.build_cmd(view.angles, tick_fraction_of_fire);
        net::send_cmd(cmd);                  // packet also carries 2 previous cmds
        prediction.run_tick(cmd);            // pmove + predicted spell casts
        accumulator -= TICK;
    }

    const float alpha = float(accumulator / TICK);
    prediction.interpolate_local_player(alpha);
    interp.update_remote_entities(clock.server_time() - interp_delay);
    effects.update(dt);                      // particles, beams, decals, dlights
    renderer.draw_frame(view);
    audio.update_listener(view);
}
```

- Because simulation is tick-based, **movement physics are identical at every frame rate**. This fixes GoldSrc's famous frame-rate-dependent jump and speed quirks (the `fps_max 100` era).
- **Sub-tick firing:** each `UserCmd` records `fire_fraction`, the moment within the tick when the cast button was pressed, plus the view angles at that moment. The server's lag compensation uses tick + fraction, so shots land where the player aimed even at 64 Hz.

### 5.5 Threading model

Designed for a 2-core / 4-thread minimum spec. Simplicity beats parallelism here.

| Thread | Work |
|---|---|
| Main | OS events, input, network polling, game simulation and prediction, render submission (sokol_gfx is single-threaded by design) |
| Audio | miniaudio device callback and mixer; fed by a lock-free command queue from the main thread |
| Workers (1–2) | Job system: asset decompression and decoding at load, particle simulation, animation sampling, background sound decoding |
| Network service | Internal to GameNetworkingSockets |
| Dedicated server | **Single-threaded simulation per match.** Scale by running more processes, which is deterministic, simple and cache-friendly. |

### 5.6 Memory model

- **Arenas:** *Permanent* (process lifetime), *Level* (reset on map change), *Frame* (double-buffered, reset every frame), and *Scratch* (one per thread).
- **Fixed pools** with hard caps: entities (2,048), particles (4,096), decals (256), sound voices (48), dynamic lights (32), snapshots (32 per client).
- **Tracked categories** (`render.textures`, `render.lightmaps`, `audio.sfx`, `map.bsp`, and so on) with budgets from [§3.3](#33-memory-budget-client-minimum-spec). GPU allocations are tracked by the RHI wrapper as estimated bytes.
- **Zero steady-state allocations:** after map load, frames must not touch the general heap. The debug allocator enforces this.

### 5.7 Entity model and replication

A small, typed, handle-based entity system: a "lite ECS" in which a common header is stored struct-of-arrays and sparse component pools are keyed by entity index. At ≤ 2,048 entities, simplicity beats a general archetype ECS.

```cpp
struct EntityHandle { uint32_t index : 11; uint32_t generation : 21; };

enum class EntityType : uint8_t {
    Player, Projectile, AreaField, Minion, Barrier, DroppedItem,
    RiftSeed, Corpse, Mover, Trigger, Info,
};

// Hot common data, stored as struct-of-arrays in practice
struct EntityCore {
    EntityType   type;  uint8_t team;  uint16_t flags;
    Vec3         origin, velocity;  Angles angles;
    Bounds       bounds;  EntityHandle owner;
    uint32_t     model_id;  float next_think;
};

// Replicated subset: a POD described by a netfield table
struct EntityNetState {
    Vec3q    origin;            // 18-bit fixed point, 1/8 unit resolution
    uint16_t yaw, pitch;
    uint16_t model_id, anim_seq;
    uint8_t  anim_cycle, team;
    uint16_t effect_bits, owner_index;
    Trajectory traj;            // projectiles: base, delta, type, start tick
    // ...
};

NETFIELDS(EntityNetState,
    NF(origin.x,   18, Quant::Fixed8),
    NF(origin.y,   18, Quant::Fixed8),
    NF(origin.z,   18, Quant::Fixed8),
    NF(yaw,        16, Quant::Angle16),
    NF(anim_cycle,  8, Quant::Unorm8),
    /* ... */);
```

- Delta encoding per field against the last acknowledged snapshot: a changed bit per field, a "last changed field index" header, and zero run-length encoding, in the style of Quake 3.
- **Projectiles replicate trajectories, not positions.** The base position, velocity, gravity type and start tick are sent once, and clients simulate deterministically. Updates are sent only on bounce, impact or correction, so projectiles cost almost no bandwidth.

### 5.8 Filesystem and packages

- **Search path:** `base/` → active mod directory → user directory (`%APPDATA%/Spellstrike`, `~/.local/share/Spellstrike`; the directory name is the manifest's `user_dir`). Later entries override earlier ones, as in Quake and Half-Life.
- **`.gpk` packs:** a header, a table of contents sorted by path hash (xxHash64) with offsets, sizes and flags, and LZ4-compressed data chunks. Packs are memory-mapped and read sequentially at load, which suits slow HDD and eMMC storage.
- **Pure servers (`sv_pure 1`):** the server sends the checksums of its pack manifest, and clients with modified textures, models, sounds or shaders are refused. This blocks the classic see-through-texture and bright-model cheats.

### 5.9 Console, cvars and commands

The drop-down console (`~`) is a first-class feature, not a debug tool.

- **Cvar flags:** `ARCHIVE` (saved to `config.cfg`), `CHEAT` (needs `sv_cheats 1`), `REPLICATED` (the server pushes the value to clients, used for anything prediction reads such as `sv_gravity` and `sv_airaccelerate`), `USERINFO`, and `COMPETITIVE_LOCKED` (clamped on ranked servers, such as brightness ranges).
- **Commands:** `bind`, `unbind`, `alias`, `exec`, `connect`, `disconnect`, `map`, `changelevel`, `record`, `stop`, `playdemo`, `timedemo`, `net_graph`, `mem_report`, `screenshot`, `buy <item>`, `drop`, and a built-in `+jumpthrow`, so nobody needs alias tricks for consistent throws. The engine provides the console, the cvar and command registries and the generic commands. Game commands (`buy`, `drop`, `+jumpthrow`, the round and economy cvars) are registered by the game's code.
- Configs load in order: `default.cfg` → `config.cfg` → `autoexec.cfg`. Servers have `server.cfg`, per-mode configs and `mapcycle.txt`.
- Mouse sensitivity uses the industry-standard yaw of **0.022°/count** (`m_yaw`, `m_pitch`), so players can bring their Quake, CS or Source sensitivity across unchanged.

### 5.10 Repository layout

The layout today. [architecture.md §1](design/architecture.md#1-repository-layout) lists every directory.

```text
Wizard-Tactical-FPS/
├── CMakeLists.txt, CMakePresets.json, cmake/, vcpkg.json
├── docs/
│   ├── PROJECT_PLAN.md            (this document)
│   ├── adr/                       Architecture Decision Records
│   ├── design/                    One design note per module, the coding guide
│   ├── status/                    Status and gate reports
│   └── glossary.md
├── engine/                        Grimoire: names no game
│   ├── core/  formats/  fs/  bsp/  collision/  anim/  net/
│   └── platform/  render/  audio/                       (client builds only)
├── game/                          SPELLSTRIKE's code
│   ├── shared/                    pmove, spells, entities, damage, netfields
│   ├── server/                    rules, economy, lag compensation, relevancy, bots
│   ├── client_net/                prediction, interpolation (no rendering)
│   └── client/                    view, HUD, effects, input, demos
├── apps/
│   ├── spellstrike/               client main
│   ├── spellstrike_ds/            dedicated server main
│   ├── modelview/                 engine tool: model and effect viewer
│   └── spike_netsim/              netcode test harness
├── examples/sandbox/              a second project on the engine alone
├── tools/
│   ├── grimc/  texc/  modelc/  pakc/  defc/             content compilers
│   ├── movelab/  design/  content_gen/                  movement lab, design reports, placeholder content
│   └── ci/, dev.py, build_content.py                    checks and the task runner
├── content/                       SPELLSTRIKE's source assets
│   ├── game.gdf                   the project manifest
│   ├── maps/  textures/  models/  sounds/  sprites/  fonts/  cfg/
│   └── defs/                      GDF: entities (the schema), items, archetypes, modes, economy, materials, fx
├── editor/trenchbroom/            game configuration; the FGD is generated from the entity schema
├── shaders/                       GLSL 4.10 with sokol-shdc annotations
├── tests/                         unit, client, golden, replay, render, fuzz, bench
├── third_party/                   dependency targets, vcpkg overlay ports and triplets, versions and licenses
└── .github/workflows/             CI
```

A directory is created with the first code that lives in it. `engine/nav/` (Phase 3) is the only engine module this plan still adds.

### 5.11 The engine/game boundary

Grimoire is a general-purpose engine and SPELLSTRIKE is one game on it. The roadmap keeps that true with three rules. They apply to every phase and every change.

1. **Game knowledge stays in the game.** A spell, school, archetype, team, round rule, price, item, map-entity class or HUD element is defined in `game/`, `apps/` or `content/`. The engine never names one, never branches on one, and has no cvar, constant, limit or file format that only this game could use.
2. **The engine gains general capabilities only.** When a game feature needs something the engine lacks, the engine gets the general capability and the game supplies the specifics as data or as game code. An area spell needs fog volumes: the renderer gets fog volumes that take a shape, a color and a density, and the Fog Scroll is a definition file that uses them.
3. **The engine is not narrowed to fit the game.** The plan never removes or hard-codes an engine capability because SPELLSTRIKE uses only one value of it. A limit that is really this game's choice (64 Hz, 10 players, the minimum-spec budgets) is a project setting in the manifest or a game constant, not an engine constant.

**The test for an engine change:** *would this change still make sense, unchanged, in a game with no spells and no rounds?* If yes, it may go into the engine. If no, it belongs in the game, or it must be split into a general part and a game part.

The table applies the rules to this plan's sections.

| Feature (section) | The engine provides | The game adds |
|---|---|---|
| Rendering ([§6](#6-rendering-the-late-90s-look)) | World, model, sprite, particle, beam, decal, sky, fog and 2D renderers; materials; quality presets | Effect and material definitions, school colors, the HUD, the visual-integrity policy for ranked play |
| Movement ([§7](#7-movement-system)) | Collision traces, hulls, movers | `pmove` and all movement constants (`game/shared`). Another game writes its own controller, as the sandbox does |
| Networking ([§8](#8-networking)) | Transports, channels, bitstreams, clock sync, fake lag and loss | The protocol, snapshots and netfield tables, prediction, lag compensation, relevancy |
| Spells and gameplay ([§9](#9-gameplay-design), [§10](#10-spell-system-architecture)) | The GDF parser, hot reload, seeded random streams, deterministic math | Effect primitives, the cast state machine, items, economy, modes, archetypes |
| AI ([§11](#11-ai-minions-and-bots)) | Navmesh queries (`engine/nav`, Phase 3), traces, PVS | Minion and bot behaviour, tactical knowledge of a map |
| Audio ([§12](#12-audio)) | Mixer, 3D spatialization, occlusion, streaming, buses | Sound definitions, footstep and cast rules, the mix |
| UI ([§13](#13-ui-and-hud)) | 2D batcher, fonts, the console, input events | HUD, menus, buy wheel, scoreboard |
| Maps ([§14](#14-maps-and-level-design)) | `.gbsp` format, loader, PVS, light grid; `grimc` with a project's entity schema and budget profile | The entity classes, the map rules of a tactical shooter, the maps |
| Tools ([§16](#16-tools-and-content-pipeline)) | Every compiler and checker. They take a project's files as input | Content, definition files, design reports (`tools/design`) |
| Security ([§17](#17-security-and-anti-cheat)) | Pure-pack checksums, cvar flags, demo recording | Which cvars are locked, what a server validates, relevancy policy |

Three tools keep the boundary: `check_arch.py` (include and link rules, rule `engine-no-game-identity`), the sandbox example in CI (it fails if the engine stops working without `game/`), and `dev.py validate` (one entity schema per project, with the editor file generated from it).

**Shared gameplay code** (a `framework/` or `sdk/` layer between engine and game) is not part of this plan. Gameplay code moves out of `game/` only when a second project needs the same code, and then only the part both use (ADR-0016). Until then a general-looking helper in `game/` stays in `game/`.

---

## 6. Rendering: The Late-90s Look

The goal is the **rendering character** of CS 1.6, Half-Life, Quake II and Halo: CE (how textures, light and effects look and behave), not their art style. That character comes from a specific, limited set of techniques, which Grimoire reproduces deliberately.

### 6.1 What creates the look

| Visual trait | Where you saw it | How Grimoire reproduces it |
|---|---|---|
| Soft, slightly blotchy baked lighting with colored bounce light | Quake II, Half-Life, Halo CE | Radiosity lightmaps at **16 units per luxel**, bilinear-filtered, RGBM-encoded with overbright |
| Low texel density with crisp hand-painted or photo-sourced textures and limited palettes | Half-Life, CS 1.6, Quake II | 128–256 px textures at about 1 texel per unit, palette-quantized in the pipeline |
| Flickering torches and pulsing lights | Quake, Half-Life | Animated **light styles** (`a`–`z` brightness strings at 10 Hz) composited into lightmaps |
| Colored dynamic light from projectiles and muzzle flashes | Quake II, Halo CE | Per-pixel point lights from spells (≤ 8 per surface) |
| Additive sprite explosions, glows and lens flares | Half-Life, Halo CE | Flipbook sprites; glow sprites with occlusion fade |
| Jagged electric beams | Half-Life | Segmented, noise-displaced beam ribbons, re-randomized at 20 Hz |
| Small, square, colored particle trails | Quake II | "Pixel" particles: screen-size-clamped quads from a palette |
| Hard-edged, chunky architecture | All four | Brush (CSG) geometry; ≤ 40k visible world triangles |
| Low-poly characters lit by the world around them | Half-Life, Quake II | Light-grid ambient and directional lighting with wrapped Lambert shading |
| Fine tiled detail on nearby surfaces | Halo CE | Detail textures (multiply ×2) |
| Shiny armor reflecting the environment | Halo CE | Baked environment cubemaps, masked per pixel |
| Team-colored armor | Halo CE | Change-color mask channel |
| Warping water and painted skies | Quake, Half-Life | Turbulent UV-warp shader; cubemap skies plus optional 3D sky geometry |
| No post-processing haze | All four | Forward renderer; no TAA, depth of field, motion blur or film grain |

### 6.2 The 2001 feature ceiling

The feature ceiling is an aesthetic, performance and scope decision at once. New rendering features must pass one test: *could a high-end 2001 PC engine plausibly have done this?*

| ✅ In | ❌ Out (by design) |
|---|---|
| Lightmaps, light styles, light grid | PBR materials, image-based lighting |
| Per-pixel dynamic point lights (no shadows) | Real-time shadow maps, cascaded shadows |
| Detail textures, environment cubemaps, normal maps for dynamic lights (High preset only) | SSAO, SSR, screen-space GI, ray tracing |
| Alpha-tested foliage, fences and grates | Tessellation, virtual geometry, streaming |
| Additive and alpha sprites, beams, decals, glow sprites and lens flares | Volumetric lighting and fog, GPU particle simulation |
| Distance fog and fog planes | Temporal AA, TAA upscalers, motion blur, depth of field |
| Blob shadows and planar projected shadows | Chromatic aberration, film grain, vignettes |
| MSAA, anisotropic filtering | HDR tone mapping, auto exposure |
| Optional light "glow" (cheap downsampled bloom, High only) | — |

### 6.3 Frame pipeline

| # | Pass | Details |
|---|---|---|
| 1 | **Visibility** | Find the camera's BSP leaf → its precomputed PVS row → frustum-cull leaves and surfaces → build draw lists; assign dynamic lights to the leaves they touch. |
| 2 | **Opaque world** | Static vertex and index buffers for the whole map; draws sorted by *(material, lightmap page)*. |
| 3 | **Brush entities** | Doors, portcullises, breakables, Arcane Barriers. Lightmapped like the world. |
| 4 | **Static props** | Baked per-vertex lighting plus light-grid ambient; instanced. |
| 5 | **Characters and minions** | GPU skinning (≤ 2 weights per vertex), light grid, dynamic lights, team-color mask. |
| 6 | **Sky** | Sky surfaces drawn with the cubemap sky shader; optional 3D sky geometry with its own depth range. |
| 7 | **Alpha-tested** | Fences, banners, foliage, grates. |
| 8 | **Translucent** | Water (warp shader), glass, Arcane Barrier shimmer; sorted back to front. |
| 9 | **Effects** | Decals → beams → particles and sprites (additive unsorted, alpha coarsely sorted) → glows and flares. |
| 10 | **Viewmodel** | Separate field of view (`viewmodel_fov`, default 68) and depth range so it never clips into walls. |
| 11 | **Screen effects** | Damage flash, Sunburst whiteout with afterimage, underwater warp, fog-inside tint, gamma; optional palette mode and glow (High). |
| 12 | **HUD and UI** | Batched 2D quads, bitmap fonts. |

### 6.4 World rendering

**BSP and PVS.** The map compiler builds a BSP tree from brushes, generates portals, and computes a **Potentially Visible Set** per cluster of leaves (Quake's `vis`). At runtime, the camera leaf's PVS row eliminates most of the map before frustum culling. The **same PVS drives network relevancy** on the server ([§8.8](#88-relevancy-and-anti-wallhack-fog-of-war)), so one precomputation serves both rendering and anti-cheat.

**Lightmaps.**
- Baked by the ericw-tools `light` program, which `grimc` drives ([§14.5](#145-map-build-pipeline)): direct light, sun and sky light, bounced light, ambient-occlusion "dirt," and 4× supersampling.
- Luxel size 16 units by default (8 for hero areas, 32 for large exterior faces), packed into 1024² atlas pages.
- Stored as **RGBA8 RGBM** with range 4, which gives period-style overbright highlights near fire and spells without floating-point textures.
- `r_lightmap_filter 0` gives nearest-filtered "chunky luxel" lighting for the Classic preset.

**Light styles.** Each surface can reference up to 4 styles (for example torch flicker, pulse or a switchable lamp). Styles are strings such as `"mmnmmommommnonmmonqnmmo"`, evaluated at 10 Hz. Only surfaces whose style values changed are recomposited on the CPU into the dynamic region of the atlas and re-uploaded. Most of the map never changes, so this costs well under 0.2 ms a frame.

**Light grid.** A 3D grid (64 × 64 × 128 units per cell) storing ambient color, directed color and dominant direction (8 bytes per cell, about 1 MB per map). Characters, minions, props and dropped items sample it, so they darken in shadows and pick up the color of a torch-lit corridor, the way Half-Life models did.

**Dynamic lights.** Spells emit colored point lights with a radius and decay (fireballs orange, lightning blue-white, arcane violet). Lights are assigned to BSP leaves on the CPU, and each draw batch receives at most 4 (Low) or 8 (High) lights.

```glsl
// World surface fragment shader (simplified, Medium preset)
vec3 albedo = texture(u_albedo, v_uv).rgb;
vec4 lm     = texture(u_lightmap, v_lm_uv);
vec3 light  = lm.rgb * lm.a * LM_RANGE;                     // RGBM decode, LM_RANGE = 4
for (int i = 0; i < u_num_dlights; ++i) {                    // at most 8, per-batch list
    vec3  L   = u_dlight_pos[i] - v_world_pos;
    float att = max(0.0, 1.0 - length(L) / u_dlight_radius[i]);
    light    += u_dlight_color[i] * att * att * max(dot(v_normal, normalize(L)), 0.0);
}
vec3 detail = texture(u_detail, v_uv * u_detail_scale).rgb * 2.0;   // Medium and up
frag_color  = vec4(albedo * detail * light, 1.0);
```

### 6.5 Textures and materials

- **Resolution and density:** world textures are 64²–256² (512² for rare hero surfaces) at about **1 texel per unit**: a 256 px brick texture covers 256 units, about 6.5 m. That low density is a big part of the period look.
- **Palette workflow:** source art is painted or photo-sourced at higher resolution, then `texc` downsamples it and quantizes each texture to a 256-color palette (optionally a shared per-map palette for a unified mood) before BC1/BC3 compression. This gives the slightly posterized, hand-tuned color of 8-bit-era textures without paying for palette lookups at runtime.
- **Compression:** BC1 for opaque, BC3 for alpha, BC4 for detail and mask maps. Mipmaps use gamma-correct, palette-aware filtering.
- **Filtering options:** Nearest (software-renderer look), Bilinear, Trilinear, and Anisotropic 2–16×.
- **Fullbright and self-illumination:** a mask (in the spirit of Quake's fullbright palette range and Halo CE's self-illumination) makes runes, lanterns and magic glyphs glow in the dark, unaffected by lightmaps.
- **Halo CE-style multipurpose map:** one texture packs a specular/reflection mask (R), self-illumination (G), team change-color mask (B) and detail mask (A).
- **Animated textures:** frame sequences (flowing lava, rune pulses) and scrolling UVs.

Material definition (GDF):

```text
material "castle/stone_wall_03" {
    albedo        "textures/castle/stone_wall_03.png"
    detail        "textures/detail/stone_grain.png"   scale 8   // Medium and up
    surface       stone          // footsteps, impact effects, penetration resistance
    normal        "textures/castle/stone_wall_03_n.png"         // High only, dynamic lights
    multipurpose  "textures/castle/stone_wall_03_mp.png"        // reflection and self-illum masks
    lightmap_scale 16
}
```

For fast authoring in TrenchBroom, the familiar name prefixes are also recognized: `{` for alpha-tested, `!` for liquids, `+0`/`+1` for animated frames, and `sky` for sky surfaces.

### 6.6 Models and animation rendering

- **Skeletal models** with ≤ 48 bones and ≤ 2 weights per vertex, skinned on the GPU via a uniform buffer of 3×4 bone matrices (about 2.3 KB per draw).
- **Lighting:** ambient plus directional from the light grid with **wrapped Lambert** (the soft, slightly flat Half-Life look), plus dynamic lights. Per-vertex on Low, per-pixel on Medium and up. High adds specular and environment-cubemap reflections masked by the multipurpose map, for Knights' plate and enchanted metal.
- **Team identification:** Halo CE-style change-color mask, tinted with the team color (Covenant ember, Warden azure) or a colorblind-safe override.
- **LODs:** 3 levels (100% / 50% / 25%) chosen by projected screen size. Hitboxes never change with LOD.
- **Shadows:** blob shadow decals (Low), or planar projected shadows onto the ground plane beneath the character (Medium and up), as in Half-Life and Quake II. No shadow maps.
- **Deaths use animations, not ragdolls.** Corpses are deterministic, server-known and persist for the whole round, which matters for Necromancy ([§9.11](#911-minions-and-necromancy)).

### 6.7 Effects

| Effect type | Implementation | Used for |
|---|---|---|
| **Sprites** | Camera-facing or axis-aligned quads; flipbooks of 8–16 frames at 64²–128²; render modes: alpha, additive, alpha-test, glow | Fireball cores, explosions, fog puffs, impacts, runes |
| **Glow sprites and flares** | Constant screen size, faded by a CPU BSP trace for occlusion | Lanterns, torches, Void Lance charge glint, spell cores |
| **Beams** | Segmented ribbon with per-segment noise displacement, re-randomized at 20 Hz, optional branching | Lightning bolts, Chain Lightning, Hex Mark tether |
| **Particles** | CPU-simulated fixed pool (4,096), one dynamic vertex buffer; Quake II-style pixel particles and Half-Life-style sprite particles; defined in GDF | Ember trails, sparks, frost shards, bone dust |
| **Trails** | Ribbon strips attached to projectiles | Arrows, Arcane Darts, Frostshard |
| **Decals** | Projected onto BSP faces and clipped to the polygons (Quake 3 "mark fragments"); 256-entry pool, oldest-first reuse | Scorch marks, frost patches, arcane glyph burns |
| **Dynamic lights** | See [§6.4](#64-world-rendering) | Every spell cast and impact |
| **Screen shake and view punch** | Camera-space offsets | Explosions, Shock status, recoil |

**Readability rule:** an enemy projectile must stay at least **2 pixels in apparent size at 3,000 units at 720p**. A glow sprite scales up with distance to guarantee this. Gameplay-relevant effects are never reduced by graphics settings ([§6.11](#611-competitive-visual-integrity)).

### 6.8 Sky, fog and water

- **Sky:** a 6-face cubemap (256² Classic/Low, 512² Medium/High) plus optional *3D sky* geometry: distant castles and mountains drawn at reduced scale with their own depth range, as in Halo CE.
- **Fog:** per-area linear or exponential distance fog, plus **fog planes** (dense volume below a height, such as swamp ground fog) evaluated analytically in the shader.
- **Water:** Quake-style turbulent UV warp, fixed alpha; an environment cubemap reflection on Medium and up; full-screen underwater warp and tint.

### 6.9 First-person view and screen effects

- `viewmodel_fov`, right- or left-handed viewmodels, `cl_bob` view bob, sway, and an inspect animation.
- Horizontal FOV defaults to 90 at 4:3 with Hor+ scaling (about 106 at 16:9), capped at 110.
- **Aspect modes:** native, 4:3 black bars, and **4:3 stretched**, which competitive players still use.
- **Render scale** of 50–100% with nearest or bilinear upscaling, for the weakest GPUs.
- **Sunburst blindness:** full whiteout that fades, plus an afterimage of the last frame before the flash, captured into a small offscreen target (the CS 1.6 flashbang effect).
- **Palette mode** (Classic preset): optional final pass quantizing to a 256-color palette with ordered dithering, a nod to the Quake software renderer.

### 6.10 Graphics presets

| Setting | **Classic** | **Low** | **Medium** | **High** |
|---|---|---|---|---|
| Texture filtering | Nearest | Bilinear | Trilinear | Trilinear + 16× AF |
| Max texture size | 128 | 256 | 512 | Full |
| Detail textures | Off | Off | On | On |
| Lightmap filtering | Nearest | Bilinear | Bilinear | Bilinear |
| Dynamic lights per surface | 2 | 4 | 6 | 8 |
| Model lighting | Per-vertex | Per-vertex | Per-pixel | Per-pixel + specular |
| Environment reflections | Off | Off | On | On |
| Normal maps (dynamic lights) | Off | Off | Off | On |
| Character shadows | Blob | Blob | Planar | Planar |
| Cosmetic particle density | 50% | 50% | 100% | 100% |
| Soft particles | Off | Off | On | On |
| Glow (cheap bloom) | Off | Off | Off | On |
| MSAA | Off | Off | 2× | 4× |
| Palette mode | On | Off | Off | Off |

### 6.11 Competitive visual integrity

- **Gameplay-relevant visuals are identical on every preset:** Fog Scroll opacity and size, fire and frost fields, Sunburst blindness, projectile and beam visibility, minions, barriers, the Rift Seed and its glow, and alpha-tested foliage (no distance culling).
- Only cosmetic layers scale: extra sparks, debris, soft-particle edges, decal lifetime.
- **Brightness and gamma are clamped** on competitive servers (`COMPETITIVE_LOCKED`), and maps must meet a **minimum ambient light** level ([§14.3](#143-lighting-rules-for-fair-play)), so cranking gamma gives no advantage.
- `sv_pure` prevents texture, model and shader tampering ([§5.8](#58-filesystem-and-packages)).

### 6.12 Performance guardrails

- The whole map's static geometry lives in **one vertex buffer and one index buffer**. Visible surfaces are merged into index ranges per *(material, lightmap page)*, so a typical frame issues 150–400 world draw calls.
- Dynamic geometry (sprites, particles, beams, decals, HUD) goes through **per-frame ring buffers**: one upload per buffer per frame.
- Props are **instanced**, and characters share skeletons and materials per faction.
- A fixed, small **shader set** (about 20 programs, each with ≤ 4 compile-time variants) means no runtime compilation hitches. All pipelines are created at map load.
- A built-in `r_speeds` overlay (a Quake homage) shows draw calls, triangles, lights, particles, overdraw estimate and GPU time per pass.

---

## 7. Movement System

### 7.1 Goals

- **Feel:** instantly familiar to anyone who played Half-Life, CS 1.6 or Quake. Crisp ground acceleration, real air control, strafe-jumping and crouch-jumping.
- **Tactical restraint:** the fastest way to move is never the most accurate way to cast. Counter-strafing, walking and crouching matter, as in Counter-Strike.
- **Fairness:** identical physics at every frame rate, using the fixed 64 Hz tick ([§5.4](#54-main-loop-and-timing)).
- **Prediction-safe:** the movement code (`pmove`) lives in `game/shared` and runs identically on client and server, so prediction errors are near zero in normal play.

### 7.2 Units and dimensions

**1 unit = 1 inch (2.54 cm).** This matches Quake and GoldSrc, so the map metrics and intuition from those games carry over.

| Quantity | Value |
|---|---|
| Standing hull | 32 × 32 × 72 units |
| Crouched hull | 32 × 32 × 36 units |
| Eye height standing / crouched | 64 / 30 units |
| Step height | 18 units |
| Jump apex | 45 units (crouch-jump about 63) |
| Standable slope | Surface normal z ≥ 0.7 (about 45°); steeper surfaces slide, which enables surfing |

### 7.3 Movement constants

All are `REPLICATED` server cvars, so community servers can run their own variants (for example an uncapped bunny-hop Arena server).

| Cvar | Default | Half-Life / CS 1.6 reference | Notes |
|---|---|---|---|
| `sv_gravity` | 800 | 800 / 800 | u/s² |
| `sv_maxspeed` | 320 | 320 / 320 | Hard cap; real speed comes from the held item |
| Item move speed | 200–250 | — / 210–260 | Dagger 250 · wands 240 · staves 215–240 · Void Lance 200 |
| `sv_accelerate` | 5.5 | 10 / 5 | Ground acceleration |
| `sv_airaccelerate` | 12 | 10 / 10 | Air acceleration |
| `sv_air_wishcap` | 30 | 30 / 30 | Air wish-speed clamp: the source of air strafing |
| `sv_friction` | 5.0 | 4 / 4 | Slightly snappier stops for counter-strafing |
| `sv_stopspeed` | 80 | 100 / 75 | |
| `sv_stepsize` | 18 | 18 / 18 | |
| `sv_jump_impulse` | 268.3 | 268.3 / 268.3 | √(2 × 800 × 45) |
| `sv_walk_scale` | 0.52 | 0.3 / 0.52 | Walking is silent |
| `sv_duck_scale` | 0.34 | 0.333 / 0.333 | |
| `sv_duck_time` | 0.25 s | 0.4 s / — | Duck-spam fatigue after 3 quick toggles |
| `sv_bhop_cap` | 1.15 | 1.7 / stamina-based | Horizontal speed cap on jump, as a multiple of item speed |
| `sv_landing_penalty` | 1 | — / on | CS 1.6-style stamina slowdown after landing |
| `sv_autobunnyhop` | 0 | 0 / 0 | Jump must be re-pressed |
| `sv_edgefriction` | 2 | 2 / 2 | Extra friction near ledges |
| `sv_fall_safe` / `sv_fall_fatal` | 580 / 1024 | 580 / 1024 | Fall damage scales between these speeds (u/s) |
| `sv_tagging` | 0.55 | — / — | Speed multiplier when hit, recovering over 0.4 s (CS:GO-style) |
| `sv_accelerate_min_speed` | 120 | — / — | Floor of the ground-acceleration *rate* so slow states (walk, crouch) reach their target speed despite friction (D-11) |
| `sv_landing_time` / `sv_landing_slow` | 0.5 s / 0.80 | — / — | Landing penalty: wish speed and the next jump's bunny-hop cap ramp from 0.80× to 1.0× over 0.5 s (D-12) |

### 7.4 Per-tick order of operations

1. **Categorize position:** trace 2 units down; the player is grounded if the hit surface normal has z ≥ 0.7 and vertical velocity ≤ 180 u/s.
2. **Duck:** transition the hull. Ducking in the air raises the legs (pulls the hull bottom up 18 units), which is what makes crouch-jumping work.
3. **Ladders and ivy:** if touching a climbable surface, use ladder movement.
4. **Jump:** if grounded, jump is newly pressed, and the player is not ducking under a ceiling: apply the jump impulse, apply the bunny-hop cap, and *skip friction for this tick*.
5. **Friction:** grounded only, including edge friction.
6. **Wish velocity:** forward and side input rotated by yaw only (pitch is ignored on the ground), clamped to the held item's speed, then scaled for walk or duck.
7. **Ground move:** `Accelerate`, then `StepSlideMove` (try the move; if blocked, step up 18 units and down again).
8. **Air move:** `AirAccelerate`, half gravity, `FlyMove` (up to 4 bumps, clipping velocity against hit planes), half gravity.
9. **Re-categorize:** on landing, apply fall damage, the landing penalty and footstep or landing events.

### 7.5 Core algorithms

These are written from the publicly documented behavior of Quake-family movement, not copied from any codebase (see [§22](#22-legal-and-ip-guardrails)).

```cpp
// Ground acceleration: accelerate toward wishdir up to wishspeed.
void Accelerate(Vec3& vel, Vec3 wishdir, float wishspeed, float accel, float dt) {
    const float current = dot(vel, wishdir);
    const float add     = wishspeed - current;
    if (add <= 0.0f) return;
    const float step = std::min(accel * wishspeed * dt, add);
    vel += wishdir * step;
}

// Air acceleration: identical, except the *target* speed along wishdir is clamped
// to sv_air_wishcap (30 u/s) while the acceleration *rate* still uses the
// unclamped wishspeed. Turning the view smoothly while strafing keeps wishdir
// nearly perpendicular to velocity, so 'current' stays small and speed can be
// gained every tick: this is air strafing and strafe-jumping.
void AirAccelerate(Vec3& vel, Vec3 wishdir, float wishspeed, float accel, float dt) {
    const float capped  = std::min(wishspeed, cvars.air_wishcap);
    const float current = dot(vel, wishdir);
    const float add     = capped - current;
    if (add <= 0.0f) return;
    const float step = std::min(accel * wishspeed * dt, add);
    vel += wishdir * step;
}

// Ground friction with a minimum "control" speed for crisp stops.
void Friction(Vec3& vel, float friction, float stopspeed, float edge_mult, float dt) {
    const float speed = length(vel);
    if (speed < 0.1f) return;
    const float control  = std::max(speed, stopspeed);
    const float drop     = control * friction * edge_mult * dt;
    const float newspeed = std::max(speed - drop, 0.0f);
    vel *= newspeed / speed;
}

// Remove the velocity component into a plane (with a tiny overbounce).
Vec3 ClipVelocity(Vec3 vel, Vec3 normal, float overbounce = 1.0f) {
    const float backoff = dot(vel, normal) * overbounce;
    Vec3 out = vel - normal * backoff;
    for (float& c : out) if (std::fabs(c) < 0.0001f) c = 0.0f;
    return out;
}

// On jump: cap horizontal speed to keep bunny-hopping a skill, not an exploit.
void ApplyBhopCap(Vec3& vel, float item_speed) {
    const float cap   = item_speed * cvars.bhop_cap;          // default 1.15x
    const float speed = length2d(vel);
    if (speed > cap) { vel.x *= cap / speed; vel.y *= cap / speed; }
}
```

**Collision** uses axis-aligned box sweeps against convex brushes, in the style of Quake II and III: brush planes are expanded by the box extents, entry and exit fractions are found, and a `DIST_EPSILON` of 1/32 unit keeps the player off surfaces. Point contents (water, lava, ladder, Nexus zones) come from the same brush set.

### 7.6 Tactical layer

| Rule | Value | Why |
|---|---|---|
| **Accurate-speed threshold** | ≤ 34% of item speed | Counter-strafing (tapping the opposite key) snaps you into accuracy, as in Counter-Strike |
| **Spread by state** (Stormcaller, degrees) | Stand 0.30 · crouch 0.20 · walk 1.10 · run 6.0 · airborne 14.0 | Moving and jumping casts are gambles |
| **First-cast accuracy** | Perfect 0.2 s after the last cast while standing or crouching, once the Arcane Drift has settled | Rewards precise, deliberate engagements |
| **Walking** | 0.52× speed, silent footsteps | The core information game |
| **Crouching** | 0.34× speed, smaller hitbox, best accuracy | |
| **Tagging** | Hits slow you (0.55×, recovering over 0.4 s) | Peekers who get hit can't just sprint away |
| **Landing penalty** | Stamina slowdown for about 0.5 s after landing | Bunny-hopping into a site is risky, not free |
| **Item weight** | Speed depends on the held item | Holding the dagger to rotate is a real tradeoff |

### 7.7 Supported movement techniques

These are deliberately supported, documented, and covered by golden tests so they never regress.

| Technique | Status in competitive Sunder | Notes |
|---|---|---|
| Air strafing | ✅ Full | Core skill expression |
| Strafe-jumping / bunny-hopping | ✅ Capped at 1.15× | Uncapped in Arena mode (`sv_bhop_cap 0`) |
| Crouch-jumping | ✅ | Mounts ledges up to about 62 units (design ledges at 56) |
| Surfing and ramp sliding | ✅ | Emerges from slope rules; maps may include surfable ramps |
| **Fireball jumping** | ✅ | Self-knockback from Fireball splash (a nod to Quake's rocket jump); costs about 12 HP |
| Jump-throw | ✅ | Built-in `+jumpthrow` bind for consistent throws |
| Boosting (standing on teammates) | ✅ | Player hulls are solid to teammates; enables boost spots |
| Ladders and ivy | ✅ | Climb at 200 u/s; can strafe off |
| Swimming | ✅ | Water slows movement and casting; Storm spells electrify water |

### 7.8 Movement validation

- **Movement lab maps:** a bunny-hop course, a strafe-jump gap course, a surf ramp, a crouch-jump height ladder (32/40/48/56/64-unit ledges), ladder and ivy tests, and slope and stair tests.
- **Golden tests:** recorded `UserCmd` streams with expected final position and velocity hashes. They run on every compiler and platform in CI, and any intentional feel change must update the goldens with a design sign-off.
- **Expert feel panel:** experienced GoldSrc and Quake players blind-compare builds against agreed reference feel every milestone.

---

## 8. Networking

### 8.1 Model overview

- **Authoritative dedicated server.** The server owns all state: positions, health, wards, gold, charges, cooldowns, spells, minions and round state.
- **Client prediction** for the local player's movement, spell casts, resources, viewmodel animation and own projectiles.
- **Entity interpolation** for everything else, rendered about 2 ticks in the past.
- **Lag compensation:** the server rewinds hitboxes to what the shooter saw.
- **Server-side fog of war:** clients only receive enemies they could plausibly see or hear.

```mermaid
sequenceDiagram
    participant C as Client
    participant S as Server
    loop Every client tick (15.6 ms)
        C->>C: Sample input into UserCmd n
        C->>C: Predict tick n (pmove + predicted cast)
        C->>S: UserCmd n (+ n-1 and n-2 for loss resilience)
    end
    S->>S: Tick T: run queued UserCmds, simulate world
    S->>S: Lag-compensate hitscan and melee to client view time
    S->>C: Snapshot T (delta vs last ack, PVS-filtered, acks cmd n)
    C->>C: Reset to server state at cmd n, replay n+1 to latest
    C->>C: Render remote entities at T minus interp delay
```

### 8.2 Protocol layers

| Layer | Responsibility |
|---|---|
| **Transport** | GameNetworkingSockets (release), ENet (prototype) or loopback (listen server and offline). Datagrams ≤ 1,200 bytes. Encryption and authentication come from GNS. |
| **Channels** | *Unreliable sequenced:* snapshots and user commands. *Reliable ordered:* gamestate, config strings, chat, buy requests, round events, rcon. *Fragmented:* initial gamestate and large messages. |
| **Messages** | Bit-packed with `BitWriter`/`BitReader`, bounds-checked, versioned by protocol number. |
| **Game** | Netfield-table delta encoding, events and commands. |

**Connection flow:** challenge (anti-spoof) → connect with auth ticket and protocol version → gamestate (config strings, baselines, map name and checksum, pack manifest for `sv_pure`) → client loads the map → `begin` → in game.

### 8.3 User commands

```cpp
struct UserCmd {                    // about 16–20 bytes after bit-packing and deltas
    uint32_t command_number;
    uint32_t tick;
    int16_t  pitch, yaw;            // 16-bit quantized view angles
    int8_t   forward, side, up;     // -127..127 movement intent
    uint16_t buttons;               // cast, alt, jump, duck, walk, use, recharge, inspect, drop...
    uint8_t  fire_fraction;         // sub-tick moment the cast was pressed (0-255)
    uint8_t  item_select;           // item slot change requests
    uint8_t  interp_ticks;          // client interpolation delay, validated by the server
};
```

Each command packet carries the newest command and the previous two, so a single lost packet never loses input.

### 8.4 Snapshots and delta compression

- The server keeps a ring of the last 32 snapshots per client and **delta-encodes each new snapshot against the last one the client acknowledged**, or against static baselines if none.
- A snapshot contains a header (tick, delta base, acknowledged command number), the **local player's full predicted state** (velocity, charges, heat, cooldowns, status effects), the relevant entity deltas, one-shot **events** (impacts, sounds, kills, round messages) and changed config strings.

| Quantity | Encoding |
|---|---|
| Position | 18-bit signed fixed point, 1/8 unit resolution (±16,384 units) |
| Velocity (local player) | 16-bit signed, 1/8 u/s resolution (±4,096 u/s) |
| View angles | 16-bit for players, 8-bit for minions and projectiles |
| Health, ward, charges | 8-bit |
| Animation | Sequence 8-bit, cycle 8-bit, aim pose parameters 8-bit each |
| Projectiles | Trajectory sent once (base, delta, type, start tick); resent only on bounce, impact or correction |
| Area fields (fog, fire, frost) | Spawn event with shape, radius and timestamps; nothing per tick |

### 8.5 Prediction and reconciliation

- On each snapshot, the client restores its own player state from the server's state at the acknowledged command, then **replays all unacknowledged commands**. The cost is about 7 pmove ticks at 100 ms RTT, well under 0.1 ms.
- **Prediction errors** (rare, mostly from collisions with other players or knockback) are smoothed visually over 100 ms instead of snapping.
- **Predicted casts:** the client immediately plays the cast animation, sound and cosmetic effect, and spends the charge. If the server rejects the cast (for example because the player was already dead), the charge is restored and effects are cancelled.
- **Predicted projectiles** carry a `predict_id` (command number plus slot). The server echoes it to the owner, so the client merges its predicted projectile with the authoritative one and blends any position difference over 150 ms.
- **Hit confirmation is server-driven.** Hit markers, damage numbers, kill feed entries and death screens come only from the server, so a client never shows a hit that didn't happen. World impact sparks may be predicted.

### 8.6 Interpolation

- Remote entities render at `server_time - interp_delay`, where `interp_delay = cl_interp_ratio / tick_rate` (default 2/64 = 31.25 ms; range 1–3).
- On packet loss, entities extrapolate for at most 2 ticks, then freeze. A teleport bit (Blink, respawn) disables interpolation for that update.

### 8.7 Lag compensation

| Spell class | Method |
|---|---|
| **Hitscan and beams** (Storm, Arcane, Void Lance, Chain Lightning ticks) and **melee** | Rewind all player and minion hitboxes to `cmd.tick - interp + fire_fraction` (capped at `sv_maxunlag` = 200 ms), trace, restore. History ring: 1 s of hitbox transforms per character (about 0.5 MB in total). |
| **Fast projectiles** (≥ 4,000 u/s: arrows, darts, Frostshard, crossbow bolts) | Spawned at the shooter's rewound eye position. The first `min(latency, 100 ms)` of flight is swept against progressively rewound hitboxes, then the projectile continues in real time. |
| **Slow projectiles** (Fireball, Hex Mark) and **thrown runes** | Spawned at current server time with a forward catch-up of `min(RTT/2, 50 ms)`. The client's predicted projectile blends into the authoritative one. |
| **Area fields** | Not rewound. They begin when the server processes the cast, and the client shows a predicted "forming" effect in the meantime. |

**Peeker's advantage mitigations:** 64 Hz tick with optional 128 Hz, low interpolation delay, the 200 ms unlag cap (beyond it, the shooter must lead), regional servers, and a ping limit on ranked servers.

### 8.8 Relevancy and anti-wallhack (fog of war)

Each tick, for each client, the server decides which entities to send:

1. **Always relevant:** teammates (for the HUD and radar), the Rift Seed (for attackers), the player's own minions, global round entities, and enemies under a server-granted reveal (Marked, Scrying Eye, Hawk Familiar).
2. **PVS candidates:** enemy entities in clusters within the PVS of the client's eye position (and of any controlled familiar).
3. **Line-of-sight refinement (at 32 Hz):** for enemy players and minions inside the PVS, trace 8–12 rays from the client's eye to the enemy's expanded bounds. Bounds are expanded by `velocity × (RTT + 2 ticks)`, the "potentially visible soon" margin that prevents pop-in. **Fog Scroll spheres and Arcane Barriers count as occluders.** If no ray passes, the enemy is not sent (it becomes dormant on the client). Cost: 25 enemy pairs × 12 rays × 32 Hz ≈ 9,600 traces per second, under 1 ms per tick.
4. **Audible events:** footstep, cast and impact sounds are sent only to clients within that sound's audible radius. Their position is genuinely needed and legitimately known.
5. **Radar:** enemies appear on the radar only while spotted by a teammate's line of sight (server-computed), as in Counter-Strike.

This approach, similar to the one Riot published for Valorant, means a wallhack can show at most what is already about to become visible.

Relevancy is a **policy of the game server** (`game/server`). It is written with the engine's general queries (PVS lookup in `engine/bsp`, traces in `engine/collision`). The engine has no notion of teams, reveals or fog spells, and another game on Grimoire writes its own policy or sends everything.

### 8.9 Bandwidth estimate

| Snapshot component (typical mid-round) | Bytes |
|---|---:|
| Header, acknowledgments, tick, delta base | 12 |
| Local player state delta | 20–40 |
| 4 teammates (always relevant) | ~48 |
| 2–5 visible enemies | ~30–70 |
| New or changed projectiles, fields, minions | 30–120 |
| Events (impacts, sounds, kills) | 20–80 |
| **Total** | **~160–370 bytes**, about **10–24 KB/s** at 64 Hz |

Worst case (a five-way fight with summons and utility): about 900 bytes per snapshot, around 58 KB/s, which is within the 96 KB/s default `rate`. Upstream is about 90 bytes per packet × 64 ≈ 6 KB/s.

### 8.10 Server infrastructure

- **One process per match**, single-threaded, `spellstrike_ds +map ashford_keep +exec sunder_comp.cfg`. Linux containers for official servers, plain executables for the community.
- **Community-first at launch:** direct connect and LAN discovery by broadcast first (Phase 2). The internet server list uses the store platform's server-list service (Phase 5). A master server of our own is built only if the game ships somewhere without such a service.
- **Official services (Phase 4–5):** authentication, stats, optional matchmaking with ranked play, and region selection. The platform's services are used where they cover the need. Anything beyond them is a small Go service in a **separate repository**, so no back-end code enters this codebase.
- **Admin:** authenticated rcon, `mapcycle`, per-mode configs, HLDS-style structured logs for stats tools, and **server-side demo recording** of every match for review.
- **Spectating and broadcast:** in-game spectating of live matches and demo playback are the baseline. The "Seer Relay", which fans out a delayed (default 90 s) stream to many spectators and casters, replays the server demo stream that already exists. It is built only when an event or community need asks for it (Phase 5 or later).

### 8.11 Diagnostics

- `net_graph 1–3`: FPS, ping, loss, choke, in/out rate, snapshot size, prediction errors and server tick time.
- `cl_showerror`: logs prediction mismatches with the differing fields.
- `sv_showlagcomp` (cheat-protected): draws rewound hitboxes, for validating hit registration.
- `net_fakelag`, `net_fakeloss` and `net_fakejitter` on both client and server, so developers test under bad conditions every day.
- **Hit-registration telemetry:** when the client's predicted impact and the server's result disagree, both are logged (sampled) with ping and tick data, so hit-reg complaints become actionable data.

---

## 9. Gameplay Design

### 9.1 Core loops

- **Round loop (about 2–2.5 minutes):** buy (15 s freeze) → take map control or set up a defense → execute or hold (1:55) → plant and retake → round end (7 s) → economy update.
- **Match loop (35–50 minutes):** 24 rounds (MR12), halftime side swap, first to 13; overtime is MR3 with 10,000 starting gold.
- **Mastery loop:** aim, Arcane Drift patterns, movement tech, utility lineups, archetype play, map knowledge and economy management.

### 9.2 Game modes

| Mode | Players | Description | Purpose |
|---|---|---|---|
| **Sunder** (flagship) | 5v5 | Attack or defend two Ley Nexus sites with the Rift Seed; Counter-Strike-style economy; one life per round | Competitive core and ranked |
| **Sunder: Spellbook** | 5v5 | Same objective with **no economy**: each round, pick one of 5 saved loadouts built from a 10-page budget (Search-and-Destroy style) | Fast onboarding and casual competitive play |
| **Skirmish** | Up to 8v8 | Team deathmatch with respawns and free spell selection | Warm-up, aim practice |
| **Arena** | 2–12 FFA | Quake-style free-for-all with map pickups (mana flasks, wards, power runes) and uncapped bunny-hop | Movement showcase and community fun |
| **Retakes** | 3v4 / 4v5 | Rounds start after a plant at a random site | Practice post-plant situations |
| **Practice** | 1 + bots | Offline, unlimited gold, trajectory preview for thrown runes, bot opponents | Learn lineups and maps |

### 9.3 Sunder rules

```mermaid
stateDiagram-v2
    [*] --> Warmup
    Warmup --> FreezeTime: all ready or warmup timer ends
    FreezeTime --> Live: 15 s buy freeze ends
    Live --> RoundEnd: a team is eliminated
    Live --> RoundEnd: round timer expires, Wardens win
    Live --> RiftPlanted: Rift Seed planted at Nexus A or B
    RiftPlanted --> RoundEnd: Seal completed, Wardens win
    RiftPlanted --> RoundEnd: Rift erupts after 40 s, Covenant wins
    RiftPlanted --> RoundEnd: Wardens eliminated, Covenant wins
    RoundEnd --> FreezeTime: next round
    RoundEnd --> Halftime: after round 12
    Halftime --> FreezeTime: sides swap, economy resets
    RoundEnd --> Overtime: score 12 to 12
    Overtime --> FreezeTime: MR3, 10000 gold each
    RoundEnd --> MatchEnd: a team reaches 13
    MatchEnd --> [*]
```

After a plant, eliminating the attackers does **not** end the round: the Wardens still have to Seal the Rift Seed.

| Parameter | Default |
|---|---|
| Freeze time / buy window | 15 s freeze; buying allowed until 20 s after freeze ends, inside a buy zone |
| Round time | 1:55 |
| Plant channel | 3.2 s, standing still in a Nexus zone; audible chant |
| Rift eruption timer | 40 s; pulse audio quickens as it nears eruption |
| Seal channel | 10 s, or 5 s with a Sealing Sigil; **progress is kept once it reaches 50%** |
| Round end delay | 7 s |
| Match format | MR12 (first to 13), halftime swap; overtime MR3 with 10,000 gold |
| Friendly fire | On: 33% for direct damage, 50% for area and utility damage |
| Corpses | Persist for the round (needed for Necromancy) |
| Dead players | Spectate living teammates in first person (competitive) |

**The Rift Seed:** a random attacker spawns with it. It drops on death, can be picked up by any attacker, and is always visible to attackers on the radar. Defenders see a dropped seed only when it is spotted. It glows faintly when carried, and planting it creates a large dynamic light and an audible pulse.

### 9.4 Factions

| | **Ashen Covenant** (Attackers) | **Lantern Wardens** (Defenders) |
|---|---|---|
| Fantasy | Pact-bound warlocks, necromancers and battle cultists who want to tear open the Rift for power | An order of mage-knights sworn to guard the ley nexuses |
| Silhouette | Hooded and angular, horned cowls, tattered robes | Open hoods and helms, lantern sigils, structured mantles |
| Team color | Ember orange (change-color mask) | Azure blue (change-color mask) |
| Default wand | Hex Wand | Warden Wand |
| Side-exclusive items | Stormcaller Staff, Hellfire Censer | Arcane Lancet, Gale Staff, Sealing Sigil |

Each faction ships with two character models at launch, plus archetype accessories. Silhouettes are designed to read **team first, archetype second**. Every player plays both sides each match.

### 9.5 Archetypes

Chosen before the match (and changeable at halftime). Each gives **one passive** and **one signature spell** that is free and has one charge per round. All other spells come from the shared arsenal. At most two players per team may share an archetype (`mp_archetype_limit 2`).

| Archetype | Fantasy and school | Signature spell (free, 1 per round) | Passive |
|---|---|---|---|
| **Wizard** | Scholar of arcane and divination magic; control | **Arcane Barrier:** raise an opaque runic wall (256 × 128 × 16 units) at a point up to 900 units away. Rises in 0.75 s, has 600 HP, lasts 10 s, blocks movement, spells and vision. | **Studious:** recharge (reload) time −15% |
| **Warlock** | Pact magic, hexes and hellfire; aggression | **Hex Mark:** a curse bolt (3,000 u/s). A hit enemy is *Marked* for 4 s: visible to the Warlock's team through walls and takes +10% damage. Refunded on kill (up to 2 charges). | **Soul Siphon:** +15 HP on kill (max 100) |
| **Mage** | Raw elemental power (fire, frost, storm); mobility | **Blink:** teleport up to 320 units along the view direction in 0.2 s, keeping 50% of horizontal speed. A loud crack and flash at both ends. | **Attunement:** carry 5 utility items instead of 4 |
| **Necromancer** | Death magic and minions | **Raise Thrall:** target a corpse within 600 units in line of sight; it rises as a Thrall (150 HP, 260 u/s, 35 damage per hit) that hunts the nearest visible enemy for 15 s. Without a corpse, raises one Skeleton at your feet. | **Grave Pact:** your minions last 50% longer, and Grave Bell costs 350 |
| **Knight** | Martial order knight; auxiliary blade combat | **Bulwark:** a spectral tower shield, usable for up to 6 s total per round. Blocks 100% of frontal projectiles and melee and 70% of hitscan; movement 140 u/s; no casting. *Shield Bash:* 20 damage and a 300 u/s knockback. | **Plate Training:** Ward and Ward + Hood cost 40% less; carries an Arming Sword instead of a Dagger |
| **Archer** | Ranger and scout; auxiliary archery | **Hawk Familiar:** pilot a hawk for 5 s at 600 u/s (20 HP). Enemies it sees are spotted on the team radar; an optional dive marks one enemy for 2 s. | **Light Step:** walk at 0.60× speed instead of 0.52×, quieter landings, bows draw 15% faster |

**Classic rule set:** `mp_archetypes 0` disables archetypes (everyone uses the Dagger, and there are no passives or signatures), giving pure Counter-Strike-style purity for leagues that want it.

### 9.6 Health, wards and damage model

- **Health:** 100, with no regeneration. The only healing at launch is Soul Siphon.
- **Ward** (armor, 650 gold): 100 points covering the body. **Ward + Hood** (1,000 gold): also covers the head.
- Each damage source has a **ward penetration** value: the fraction of damage that passes through the ward.

```cpp
float ApplyDamage(Target& t, float raw, HitGroup hg, float ward_pen) {
    const bool covered = t.ward > 0.0f && (hg != HitGroup::Head || t.has_hood);
    float to_health = raw;
    if (covered) {
        float absorbed  = raw * (1.0f - ward_pen);
        float ward_cost = absorbed * 0.5f;              // ward drains at half rate
        if (ward_cost > t.ward) {                       // ward breaks mid-hit
            absorbed  = t.ward / 0.5f;
            ward_cost = t.ward;
        }
        t.ward   -= ward_cost;
        to_health = raw - absorbed;
    }
    t.health -= to_health;
    return to_health;
}
```

| Hit group | Multiplier |
|---|---|
| Head | ×4.0 for hitscan bolts and arrows; ×3.0 for darts, frost shards and crossbow bolts; ×1.5 for beams and cones (set per item) |
| Chest and arms | ×1.0 |
| Stomach | ×1.25 |
| Legs | ×0.75 |
| Area damage (splash, fields) | No hit group; ward applies with the item's penetration |

### 9.7 Spell resources

| Resource model | Used by | Behavior |
|---|---|---|
| **Charges / reserve** (ammo) | Bolt staves, wands, Fireball, Frostshard | Each cast spends a charge. *Recharge* (R) refills from reserve, like a reload. Switching items cancels it. |
| **Per-charge recharge** | Hellfire Censer, Gale Staff | Charges refill one at a time (like a shotgun) and can be interrupted to cast. |
| **Heat** | Chain Lightning Tome | Continuous casting builds heat; overheating locks the tome for 2.5 s. Heat dissipates when not casting (Halo CE's plasma overheat). |
| **Draw / charge-up** | Bows, Void Lance, Greater Fireball | Hold to charge; release to cast. Partial charge means reduced speed and damage. |
| **Fuse** | Thrown runes | Primary throws long, alt-fire throws short, both together throw at medium range. |
| **Round charge** | Signature spells | One charge per round (Hex Mark refunds on kill). |

### 9.8 The arsenal

All values are **initial tuning targets**. Kill rewards are listed in [§9.12](#912-economy).

**Playtest change (2026-12-16):** every weapon's damage was halved (melee, wands, foci, and their
electrify), except the Void Lance, the Hunter's Longbow and the utilities (scrolls, runes, the
Skeletons they raise). The numbers below are the halved ones.

**Melee** (free, always carried)

| Item | Attacks | Range | Speed |
|---|---|---|---|
| **Dagger** | Slash 12.5 (0.4 s) / Stab 32.5 (1.0 s); backstab slash 45, backstab stab 90 | 48 / 32 units | 250 |
| **Arming Sword** (Knight) | Slash 20 (0.55 s) / Overhead 50 (1.1 s, visibly telegraphed); backstab ×2 | 64 units | 240 |

**Wands** (secondary slot)

| Item | Side | Cost | Delivery | Damage | Head | Ward pen | Interval | Charges / reserve | Recharge | Speed |
|---|---|---:|---|---:|---|---:|---|---|---|---:|
| **Hex Wand** | Covenant | 0 | Hitscan bolt; alt-fire 3-bolt burst | 14 | ×4 | 47% | 0.15 s | 20 / 120 | 2.2 s | 240 |
| **Warden Wand** | Wardens | 0 | Hitscan bolt; precise first shot, quiet | 17.5 | ×4 | 50% | 0.17 s | 12 / 24 | 2.2 s | 240 |
| **Arcane Darts** | Both | 300 | 3-dart burst, 6,000 u/s projectiles | 3 × 10 | ×3 | 60% | 0.5 s | 6 / 24 bursts | 2.4 s | 240 |
| **Hand Crossbow** | Both | 500 | Bolt, 4,500 u/s, slight drop, **near-silent** | 35 | ×3 | 75% | 1.6 s reload | 1 / 12 | — | 240 |
| **Thunder Rod** | Both | 700 | Heavy hitscan bolt; big kick | 31.5 | ×4 | 93% | 0.25 s | 7 / 35 | 2.2 s | 230 |

**Primary foci** (primary slot)

| Item | Side | Cost | Role | Delivery | Damage | Head | Ward pen | Interval | Charges / reserve | Speed |
|---|---|---:|---|---|---|---|---:|---|---|---:|
| **Frostshard Staff** | Both | 1,250 | SMG | 5,000 u/s shards; *Chill* on hit | 13 | ×3 | 60% | 0.075 s | 30 / 120 | 240 |
| **Hellfire Censer** | Covenant | 1,100 | Close range | Cone, 8 flame pellets, 500 units; *Burn* | 8 × 7 | ×1.5 | 50% | 0.85 s | 7 / 28 (per charge) | 230 |
| **Gale Staff** | Wardens | 1,200 | Close range | Cone, 9 wind pellets, 450 units; knockback | 9 × 6.5 | ×1.5 | 50% | 0.9 s | 6 / 24 (per charge) | 230 |
| **Hunter's Longbow** | Both | 1,700 | Scout sniper | Arrow with drop, 5,500 u/s at full draw (0.55 s); 2× zoom | 88 | ×4 | 85% | Draw + 0.6 s nock | 1 / 20 | 230 |
| **Fireball Staff** | Both | 2,100 | Heavy / splash | 1,650 u/s fireball; splash radius 160; self-knockback | 32.5 direct + up to 27.5 splash | — | 70% | 1.0 s | 4 / 12 | 215 |
| **Stormcaller Staff** | Covenant | 2,700 | Rifle | Hitscan lightning bolt; penetration 2 | 18 | ×4 | 77.5% | 0.100 s | 30 / 90 | 221 |
| **Arcane Lancet** | Wardens | 3,000 | Rifle | Hitscan arcane bolt; less drift, quieter; penetration 2 | 16.5 | ×4 | 70% | 0.090 s | 25 / 75 | 225 |
| **Chain Lightning Tome** | Both | 3,500 | Heavy beam | Continuous beam, 20 ticks/s, 1,400 units; arcs to 1 more enemy within 220 units for 50% | 4.5 per tick | ×1.5 | 80% | Heat: 4 s to overheat | Heat | 200 |
| **Void Lance** | Both | 4,750 | AWP-class sniper | Hitscan beam; 2.5× / 6× zoom; inaccurate unzoomed; lingering violet trail reveals the shooter; enemies see a charge glint while zoomed; penetration 3 | 115 | ×4 | 97.5% | 1.5 s re-attune | 5 / 30 | 200 (150 zoomed) |

*Fireball alt-fire:* hold for 1.2 s to cast a **Greater Fireball** (spends 2 charges, 1,100 u/s, splash radius 220, up to 35 splash damage).

**Scrolls and runes** (utility; carry 4, or 5 as a Mage)

| Item | Cost | Max | Delivery | Effect |
|---|---:|:-:|---|---|
| **Fog Scroll** | 300 | 1 | Thrown, blooms on rest | Opaque magical fog, radius 144 units, 18 s. Parted for 3 s by a Thunder Rune or Gale blast. **Extinguishes fire.** |
| **Sunburst Rune** | 200 | 2 | Thrown, 1.6 s fuse | Blinds players with line of sight for up to 4.5 s (scaled by view angle and distance), then an afterimage |
| **Dragonfire Flask** | 400 | 1 | Thrown, shatters on impact (2 s airburst) | Fire pool, radius 150 units, 7 s, 35 dps plus *Burn*. Destroys wooden barricades. |
| **Thunder Rune** | 300 | 1 | Thrown, 1.6 s fuse | Blast radius 350 units, up to 98 damage with falloff (ward reduces it); parts fog |
| **Rime Rune** | 250 | 1 | Thrown, sticks where it lands | Frost field, radius 180 units, 6 s: −45% speed, no jumping, **loud ice-crunch footsteps even when walking**; extinguishes fire |
| **Grave Bell** | 500 | 1 | Thrown | Raises 2 Skeletons (60 HP each) for 20 s; they advance along the throw direction, then guard |
| **Scrying Eye** | 400 | 1 | Launched, bounces once, sticks | Two pulses (at 1 s and 3 s) reveal enemies in line of sight within 900 units for 1.5 s; destructible (1 HP) |

**Equipment**

| Item | Cost | Effect |
|---|---:|---|
| **Ward** | 650 | 100 ward points, body coverage |
| **Ward + Hood** | 1,000 (350 as an upgrade) | Adds head coverage |
| **Sealing Sigil** (Wardens only) | 400 | Seal time 10 s → 5 s |

All primaries and wands can be **dropped for teammates** (`drop`), and dropped items can be picked up, just like buying a rifle for a teammate in Counter-Strike.

### 9.9 Accuracy, Arcane Drift and penetration

- **Spread** is defined per item and per movement state (standing, crouching, walking, running, airborne), with first-cast accuracy and a recovery rate ([§7.6](#76-tactical-layer)).
- **Arcane Drift** (recoil): every automatic focus has a **fixed, learnable pattern** for its first ~20 casts (a list of pitch and yaw offsets), then a small random wander. About 50% of the drift moves the camera (view punch), so players see and learn the pattern. The Spell Workbench tool ([§10.6](#106-tooling)) visualizes each pattern.
- **Wallbangs:** bolt spells have a *penetration power* (wands 1, Stormcaller and Lancet 2, Thunder Rod 2, Void Lance 3), and materials have a *resistance* (glass 0.5, wood 1, thin metal 2, stone 4 per 8 units of thickness). Each layer reduces damage. Projectiles and cones never penetrate.

### 9.10 Elemental interactions

There are only a few, and all are visible, consistent and learnable. These are systemic rules, not special cases.

| Interaction | Result |
|---|---|
| Frost meets fire | A Rime field extinguishes Dragonfire in its radius, and Dragonfire thrown onto a Rime field melts it: **whichever lands second wins** |
| Fog meets fire | Fog extinguishes fire pools inside it (the mist is water) |
| Thunder Rune or Gale blast meets fog | Parts the fog in the blast radius for 3 s |
| Storm magic meets water | A Storm bolt or Chain Lightning hitting water electrifies it: 7.5 damage plus *Shock* to anyone standing in it within 96 units |
| Fire meets wood | Fireball and Dragonfire destroy wooden barricades and doors flagged as breakable |
| Sunburst meets fog | A Sunburst inside fog lights it up, blinding only the players inside the cloud |

**Status effects**

| Status | Sources | Effect | Stacking |
|---|---|---|---|
| **Burn** | Dragonfire, Hellfire Censer, direct Fireball hit | 4 damage per second for 3 s | Refreshes, doesn't stack |
| **Chill** | Frostshard, Rime field | −20% speed per hit for 0.5 s (max −40%); −45% inside a Rime field | Stacks to the cap |
| **Shock** | Storm bolts, electrified water | Aim punch (view flinch) | Refreshes |
| **Blind** | Sunburst | Whiteout and afterimage, muffled audio | Takes the longest |
| **Marked** | Hex Mark | Visible to enemies through walls; +10% damage taken | Refreshes |
| **Revealed** | Scrying Eye, Hawk Familiar | Shown on the enemy radar and outlined for 1.5–2 s | Refreshes |
| **Knockback** | Gale Staff, Shield Bash, Fireball splash | Velocity impulse | Additive, capped |

### 9.11 Minions and necromancy

Raising minions is a core fantasy, so it is designed as **information and pressure, not a damage engine**.

- **Skeletons** (from a Grave Bell or a Necromancer without a corpse): 60 HP, 230 u/s, 20 damage per swing (1 s cooldown). They advance along the throw direction for up to 1,500 units using the navmesh, then guard that spot and attack enemies they see within 600 units.
- **Thralls** (Necromancer signature): a corpse rises with an undead tint. 150 HP, 260 u/s, 35 damage per swing. A Thrall hunts the nearest visible enemy for 15 s. Raising an enemy's corpse is a taunt; raising a teammate's corpse is a resource.
- Minions die to any headshot, **cannot plant, seal or pick up items**, and *do* interrupt plants and seals by dealing damage.
- **Caps:** at most 4 Skeletons and 1 Thrall per team at once; the oldest collapses if the cap is exceeded.
- **Rewards:** a player killed by your minion gives you a 300 gold kill reward. Destroying a minion gives 50 gold.
- **Cost:** server AI thinks at 10 Hz and costs ≤ 0.3 ms per tick at the cap. Each minion replicates as a small entity (position, yaw, animation).

### 9.12 Economy

| Event | Gold |
|---|---:|
| Starting gold (each half) | 800 |
| Maximum gold | 16,000 |
| Round win: elimination or time expiry | 3,250 |
| Round win: Rift eruption / Seal | 3,500 |
| Round loss (loss bonus ladder) | 1,400 → 1,900 → 2,400 → 2,900 → 3,400 |
| Loss-bonus reset | Steps down one level on a win |
| Covenant lose after planting | +800 each |
| Plant / Seal (to the player) | +300 |
| Overtime starting gold | 10,000 |

| Kill reward by item | Gold |
|---|---:|
| Dagger, Arming Sword | 1,500 |
| Hellfire Censer, Gale Staff | 900 |
| Frostshard Staff | 600 |
| Wands, rifles, Fireball, Longbow, Chain Lightning, utility, signatures, minions | 300 |
| Void Lance | 100 |

Typical buy rounds: **pistol round** (800: Ward, or a wand plus utility) → **eco or force** → **full buy** (rifle or Void Lance, Ward + Hood, 3–4 utility items, Sealing Sigil for Wardens), about 4,500–6,500.

### 9.13 Spellbook mode (Search-and-Destroy style)

There is no gold. Each player builds **5 Spellbooks** before the match, each with a **10-page budget**, and picks one at the start of every round.

| Item class | Page cost |
|---|---:|
| Void Lance | 5 |
| Rifles, Chain Lightning Tome | 4 |
| Fireball Staff, Hunter's Longbow | 3 |
| Frostshard Staff, Censer, Gale Staff | 2 |
| Thunder Rod, Hand Crossbow, Arcane Darts | 1 |
| Each utility item | 1 (Grave Bell 2) |
| Ward / Ward + Hood | 1 / 2 |
| Sealing Sigil | 1 |

*Example:* Stormcaller (4) + Ward + Hood (2) + Fog Scroll (1) + Sunburst × 2 (2) + Thunder Rune (1) = 10 pages.

### 9.14 Readability and feedback rules

- **School colors are fixed and distinct:** Fire is orange-red, Frost is cyan-white, Storm is electric blue-white, Arcane is violet, Death is sickly green. A colorblind palette remaps them.
- **Casting is never silent** except for the Hand Crossbow (a deliberate stealth niche). Cast sounds carry 2,000–3,000 units.
- **Light reveals:** fireballs, Chain Lightning and Void Lance light their surroundings and their caster. Strong magic has an information cost.
- **Charge-ups are telegraphed** to enemies: Void Lance glint, Greater Fireball glow, Arming Sword overhead wind-up.
- **Hit feedback is server-confirmed:** a distinct headshot crack, a "ward break" chime, directional damage indicators, and a kill confirmation sound.
- **Spell effects stay out of your own face:** first-person cast flares are small and brief, and your own spell particles are faded near the camera.

### 9.15 Balance philosophy

The time-to-kill targets in this table predate the 2026-12-16 playtest, which halved weapon damage
except the Void Lance, the Longbow and the utilities (§9.8): the rifle, Frostshard and Fireball
targets no longer hold (see [ttk-tables.md §10](design/ttk-tables.md#10-balance-targets-check-915)).
New targets are an open decision ([open-decisions.md](design/open-decisions.md)).

| Target | Value |
|---|---|
| Rifle time-to-kill (unwarded body) | Stormcaller 3 bolts (about 0.2 s), Lancet 4 bolts (about 0.27 s); **one headshot kills** (Stormcaller even through a Hood) |
| Rifle time-to-kill (warded body) | Stormcaller 4 bolts (about 0.3 s), Lancet 5 bolts (about 0.36 s) |
| Frostshard time-to-kill (unwarded body) | 4 shards, about 0.23 s |
| Void Lance | One body shot kills (unless hit in the legs) |
| Longbow | Headshot kills; two body shots |
| Fireball | Direct hit plus splash kills unwarded players; warded players need a follow-up |

- **Hitscan bolts are the backbone.** Splash and area damage exist to flush and deny positions, not to farm kills. They are limited by charges, cost and self-damage.
- **Information tools outnumber damage tools** among signatures and utility.
- **Telemetry-driven balance** (opt-in): pick, buy and win rates per item, per map and per side; kill distances; damage-source share. Patches change one or two numbers at a time.
- **Balance cadence:** weekly during alpha and beta, monthly after launch, with a public patch-notes culture.

---

## 10. Spell System Architecture

### 10.1 Goals

- Designers create and tune spells **without code changes**, with **hot reload** in dev builds.
- Spells are **compositions of a small set of C++ effect primitives**, which keeps simulation fast, deterministic and predictable.
- The same definition drives the server's authoritative logic, the client's prediction, and the client's cosmetic effects, so they cannot drift apart.

### 10.2 Definition format (GDF)

```text
item stormcaller_staff {
    display_name    "Stormcaller Staff"
    slot            primary
    school          storm
    side            covenant
    cost            2700
    kill_reward     300
    spellbook_pages 4
    move_speed      221
    viewmodel       "models/v_staff_storm.gmdl"
    worldmodel      "models/w_staff_storm.gmdl"

    resource { type charges   charges 30   reserve 90   recharge_time 2.5 }

    primary_cast {
        delivery        hitscan
        interval        0.100
        automatic       true
        damage          18
        falloff         0.98 per 500
        headshot_mult   4.0
        ward_pen        0.775
        penetration     2
        spread          { stand 0.30  crouch 0.20  walk 1.10  run 6.0  air 14.0 }
        first_cast      { idle_time 0.2  spread 0.0 }
        drift           "drift/storm_arc_v1"
        on_hit          [ status shock 0.10   decal scorch_small   fx bolt_impact ]
        on_water        [ electrify radius 96 damage 7.5 ]
        cast_fx         storm_cast
        cast_sound      { sound "storm/cast"  audible 2600  far_layer "storm/cast_far" }
        dlight          { color 0.55 0.65 1.0  radius 180  time 0.06 }
        tracer          { beam storm_bolt  segments 12  noise 6 }
    }
}
```

### 10.3 Effect primitives

| Primitive | Parameters (abridged) | Examples |
|---|---|---|
| `Hitscan` | Range, falloff, penetration, spread, drift, hit groups; melee: `hull` (swept box instead of a ray), `backstab_mult` (from behind) | Stormcaller, Lancet, wands, Void Lance; Dagger, Arming Sword, Shield Bash, minion swings |
| `Projectile` | Speed, gravity, radius, lifetime, bounce, `on_impact`; `draw` (min/max draw time, speed and damage scaling with the time held, see §9.7) | Fireball, Frostshard, arrows, darts, Hex Mark; Longbow, Greater Fireball (draw) |
| `Beam` | Tick rate, range, heat per tick, chain count and radius | Chain Lightning |
| `Cone` | Pellets, angle, range, falloff | Hellfire Censer, Gale Staff |
| `Thrown` | Throw strengths, fuse, bounce, stick, airburst | All scrolls and runes |
| `AreaField` | Shape, radius, duration, tick effects, blocks vision, tags (fire, frost, fog) | Fog, Dragonfire, Rime |
| `Explosion` | Radius, max damage, falloff, knockback, self-damage scale | Thunder Rune, Fireball splash |
| `Summon` | Minion type, count, lifetime, behavior, caps | Grave Bell, Raise Thrall |
| `Barrier` | Dynamic collision box, HP, rise time, duration | Arcane Barrier |
| `Guard` | Status with a facing arc and a damage filter: hits from inside the arc are scaled by `front_mult` (and may be blocked up to `block_amount`), hits from outside take full damage | Bulwark |
| `Blink` | Distance, safe-destination traces, momentum kept | Blink |
| `Familiar` | Controlled entity, speed, duration, vision sharing | Hawk Familiar |
| `ApplyStatus` | Status, duration, magnitude; target selector: radius (default) or `flash` (line of sight from the source, strength scaled by view angle to the source and by distance) | Burn, Chill, Shock, Marked; Sunburst (`flash` → Blind) |
| `Reveal` | Radius, line of sight required, duration, pulses | Scrying Eye, Hawk dive |
| `Impulse` | Direction, magnitude | Gale knockback, Shield Bash |
| *Cosmetic (client only)* | `fx`, `sound`, `dlight`, `decal`, `tracer`, `screen_shake` | Everything |

Interactions ([§9.10](#910-elemental-interactions)) are implemented as **tag rules** between area fields and impacts (`fire` vs `frost`, `fog` vs `blast`) in one table, not as special cases inside individual spells.

### 10.4 Cast lifecycle

```mermaid
flowchart LR
    A["Input: cast pressed"] --> B["Client predicts: anim, sound, charge spent, cosmetic projectile"]
    B --> C["UserCmd with fire_fraction sent"]
    C --> D{"Server validates: alive, owns item, charges, interval, not stunned, not in buy freeze"}
    D -- valid --> E["Execute primitives with lag compensation"]
    D -- invalid --> F["Reject: client restores charge, cancels effects"]
    E --> G["Replicate: entities, events, damage, statuses"]
    G --> H["Client reconciles predict_id and resources; server-confirmed hit feedback"]
```

### 10.5 Determinism and anti-abuse

- Cast intervals, charges, heat and cooldowns are enforced on the server tick. Clients can't cast faster by sending more commands (command timing is validated; see [§17](#17-security-and-anti-cheat)).
- Spread and drift random numbers come from a seeded stream `(match_seed, player, command_number)`. The client predicts the same spread as the server, so predicted tracers match server hits. The seed is only revealed per command, so it can't be used for "no-spread" cheats ahead of time.

### 10.6 Tooling

Tuning uses what exists before anything new is built.

- **Definition files and reload.** Every tunable value is in a GDF file. Phase 2 adds reloading of the definition files on a running listen server (the filesystem already watches files in dev builds), so a designer changes a number and sees it without a restart.
- **Design reports** (`tools/design`, in CI): time-to-kill tables against each ward level, movement metrics and economy simulations are generated from the same definition files, and CI fails when a generated document is stale.
- **Definition checks** (in CI): `defc` checks definition files against typed schemas. The entity schema is done; items, effects and materials follow as their files grow (Phase 2). Reference checks make sure every referenced sound, effect and model exists. The schema checker is engine tooling and knows no game. Rules about *this* game's numbers (for example, no item's kill reward exceeding its cost by more than a set threshold) are tests in the game's own test suite.
- **Spell Workbench** (ImGui, dev builds; *conditional*): an in-game editor with Arcane Drift pattern plots and spread cones. It is built only if playtest tuning with reload and the reports proves too slow, and that is decided at the Phase 2 gate. Until then Dear ImGui is not a dependency.

---

## 11. AI: Minions and Bots

### 11.1 Minion AI

A tiny finite-state machine on the server, thinking at 10 Hz:

`Rise → Advance (along the throw direction, or toward a target corpse's killer) → Engage (enemy in sight within 600 units) → Guard (hold position) → Collapse (lifetime over or killed)`

- **Perception:** line-of-sight traces to enemies within range at 10 Hz. Minions respect Fog Scrolls and Arcane Barriers, so they are blinded like players.
- **Navigation:** Detour path queries on a navmesh baked by `grimc`, with simple separation steering among minions. Navmesh baking and queries are general engine features (`engine/nav`, added for bots in the offline MVP, ADR-0019): they know walkable surfaces and agent sizes, nothing about minions. The state machine above is game code.
- **Combat:** melee only. A wind-up animation telegraphs each swing (0.4 s), so a skilled player can backpedal out of it.
- **Budget:** at most 10 minions alive (both teams combined), at most 0.3 ms per server tick.

### 11.2 Bots

Bots provide offline practice, fill empty slots in casual modes, and **drive automated testing**.

- Bots submit **`UserCmd`s exactly like players**, so they exercise the real movement, casting, netcode and anti-cheat paths.
- Bots start from what exists: per-map **route files** (`maps/<map>.route.gdf`) and the wander behaviour. In the offline MVP ([MVP_PLAN.md](MVP_PLAN.md)) they add **tactical annotations**: hiding spots, sniper perches, chokepoints, Nexus approaches and plant spots, computed from the map's navmesh and visibility data. The annotation step is game-side code that reads the compiled map; `grimc` itself gains no knowledge of bomb sites or tactics ([§5.11](#511-the-enginegame-boundary)).
- Behavior: a utility-AI layer chooses goals (buy, rush, default, retake, save) and a behavior layer executes them (path, check corners, use utility from a lineup table, engage).
- Difficulty is set by reaction time, aim error model (with tracking lag and overshoot), utility knowledge and team coordination, never by cheating information.
- Phase 4 adds radio chatter and simple teamwork ("I'll go A, you watch mid").

### 11.3 Automated play testing

Nightly CI runs **headless bot matches** (a server plus 10 bot clients over real UDP with simulated 80 ms latency and 2% loss) on every map, recording crashes, desyncs, prediction errors, tick-time spikes, memory growth and economy anomalies.

---

## 12. Audio

### 12.1 Technology

- **miniaudio** with a custom mixer graph: 48 voices (32 on minimum spec), with priority classes so gameplay-critical sounds are never stolen.
- **3D:** distance attenuation curves per sound class, stereo panning, and a front/back low-pass cue (a cheap head-shadow approximation). **HRTF is not planned for 1.0** (ADR-0009 keeps it as a later option): it would add a large library for an optional preset.
- **Occlusion:** 1–3 BSP traces per audible sound at 15 Hz. Occluded sounds get a 1.5 kHz low-pass and −6 dB. Portal-path estimation for footsteps (sound "comes around the corner") is added in Phase 4 only if playtests show that players misjudge footstep direction with the trace model.

### 12.2 Sound design rules

| Category | Rule |
|---|---|
| **Footsteps** | Material-based (stone, wood, metal, grass, water, snow, ice). Running steps are audible to 1,100 units; walking and crouching are silent. Landings are audible. Inside a Rime field, ice crunch is audible even when walking. |
| **Cast sounds** | Each school has a sonic identity: Fire roars and whooshes, Storm cracks and zaps, Frost is crystalline, Arcane has harmonic chimes, Death uses reversed whispers. Each cast has *near* and *far* layers (audible to 2,000–3,000 units), so distance and spell are identifiable. |
| **Objective sounds** | Plant chant, Rift pulse (speeding up toward eruption) and Seal chant are audible map-wide at their importance level and are never culled. |
| **Feedback** | Headshot crack, ward-break chime, kill confirmation and damage-taken grunt, all server-confirmed. |
| **Music** | Minimal, as in Counter-Strike: menu theme, a 3 s round-start sting, a final-10-seconds tension bed, and an MVP sting. Volume is separate. |
| **Voice lines and radio** | Faction-voiced radio commands on Z/X/C menus ("Rift Seed spotted!", "Fall back to the nexus!", "Need backup!"). |

### 12.3 Formats and budgets

- Sound effects: 44.1 kHz (some deliberately 22.05 kHz for period crunch), 16-bit mono PCM or IMA-ADPCM in packs, decoded at load.
- Music and ambience: Ogg Vorbis, streamed from disk.
- **Voice chat:** Opus at 24 kbps, team-only, push-to-talk, relayed by the server with mute and report controls.

---

## 13. UI and HUD

### 13.1 HUD layout

```text
+--------------------------------------------------------------------------+
| [RADAR]          COVENANT  07   1:23   05  WARDENS         Killfeed ---> |
|  spotted                   (round timer / Rift)            Hex > Lancet  |
|                                                                          |
|                                                                          |
|                                    +                                     |
|                                (crosshair)                               |
|                                                                          |
|                                          [Sealing 63% ==========    ]   |
| Gold 3250                                                                |
| HP 100   WARD 85 [HOOD]        Utility: FOG SUN SUN THUNDER   27 / 90    |
|                                Signature: ARCANE BARRIER (1)  STORMCALLER|
+--------------------------------------------------------------------------+
```

- **Health, Ward and Hood** bottom-left; **gold** above it; **charges / reserve** (or the heat bar) bottom-right with the item name; utility and signature slots in between.
- **Score, round timer and Rift status** top-center; **kill feed** top-right with item icons, headshot and wallbang markers; **radar** top-left, with teammates, spotted enemies, the Rift Seed and Nexus outlines.
- Channel progress bars (plant and seal), directional damage indicators, the Sunburst whiteout, and spectator overlays.
- **Two HUD styles:** *Classic* (chunky sprite numerals and translucent amber, on an integer-scaled virtual 640×480 canvas, in the spirit of 1999–2001 HUDs) and *Clean* (modern and minimal). HUD scale is adjustable.

### 13.2 Menus and flows

- **Buy menu (B):** categories (1 Wands, 2 Foci, 3 Scrolls & Runes, 4 Equipment) with numeric hotkeys in the Counter-Strike 1.6 tradition (B-2-5 muscle memory) *and* mouse support. `buy <item>` console binds, a "request" ping, and drop-for-teammate.
- **Scoreboard (Tab):** kills, deaths, assists, MVPs, ping, gold (teammates only), archetype icons, alive/dead state.
- **Main menu:** Play (server browser with filters and favorites, create server, offline with bots, practice), Spellbooks, Archetypes, Demos, Settings, Console, Quit.
- **Settings:** Video (preset plus every option in [§6.10](#610-graphics-presets)), Audio, Controls (full rebinding, raw input, sensitivity with `m_yaw` readout), Crosshair, Gameplay (viewmodel, bob, HUD style), Accessibility.

### 13.3 Crosshair

Counter-Strike-style options (style, size, gap, thickness, outline, dot, color, alpha, dynamic spread display) with **shareable crosshair codes**.

### 13.4 Technology

- A custom 2D batcher on the render module (one dynamic buffer, one atlas per font and per UI sprite set). The engine provides the batcher, fonts and input events. The HUD and every menu are game code and game data.
- The HUD is laid out with anchors from a GDF file, so it is moddable. **Menus start on the same anchor layout** (Phase 2). **Clay** (zlib) is added only if a menu needs flow layout that anchors cannot express, such as a long scrolling settings list.
- Bitmap fonts: pixel fonts for the Classic HUD and stb_truetype-rasterized atlases at fixed sizes for menus. UTF-8 string tables for localization.

### 13.5 Accessibility

Colorblind modes (team colors and school colors remapped to safe palettes), HUD and text scale, subtitles for radio and voice lines, full rebinding, toggle or hold for walk, crouch and zoom, and a cosmetic-flash reduction option. Gameplay effects such as Sunburst are not reduced, for fairness.

---

## 14. Maps and Level Design

### 14.1 Scale and metrics

| Metric | Value |
|---|---|
| Scale | 1 unit = 1 inch; player 72 units tall |
| Playable bounds | ≤ 6,000 × 6,000 × 1,500 units (Counter-Strike-scale) |
| Doorways | ≥ 64 units wide (single player), ≥ 128 for main lanes; ≥ 112 units tall |
| Main corridors | ≥ 128 units wide |
| Crouch cover | 36–40 units tall |
| Standing cover | ≥ 80 units tall |
| Jumpable ledges | 32 or 40 units (normal jump), 56 units (crouch-jump only); avoid in-between heights |
| Typical / maximum sightline | ≤ 3,000 / 4,000 units |
| Covenant spawn → Nexus (running) | 18–24 s |
| Warden spawn → Nexus | 7–12 s |
| Warden rotation between sites | 12–18 s |
| Contested mid choke | Wardens arrive 2–4 s before the Covenant |
| Lightmap luxel size | 16 units (8 for hero areas, 32 for large exteriors) |
| Visible triangles | ≤ 40k typical, ≤ 60k worst case per leaf |
| Map entities | ≤ 512 |

### 14.2 Layout principles

- **The classic three-lane structure:** an A lane, mid and a B lane with connectors. Each Nexus has at least 3 entrances (main, from mid, and the Warden rotation).
- **Spell-aware geometry:** mix tight interiors (where Fireball and Censer shine) with long lanes (Void Lance and Longbow) and medium angles (rifles). Every major choke must be foggable from a reasonably safe spot, and every site needs a post-plant position that can be attacked with utility.
- **Verticality in moderation:** ledges, catwalks and crouch-jump spots reward movement mastery but are never required.
- **Minion-friendly paths:** the navmesh must connect every lane, and Grave Bell skeletons need clear "advance" corridors.
- **Breakables:** wooden barricades, hatches and doors that Fireball and Dragonfire can destroy, opening routes mid-round.
- **Optional one-way teleporters** (a Quake homage) for Warden rotations on specific maps.

### 14.3 Lighting rules for fair play

- **Minimum ambient light:** no luxel in a playable area falls below a set floor (about 12% brightness), so there are no pitch-black camping corners. `grimc` validates this.
- Avoid strong backlighting at chokepoints that silhouettes one side unfairly, unless it is deliberate and symmetric.
- **Site color identity:** Nexus A is warm (torches, braziers) and Nexus B is cool (moonlight, arcane lanterns), so players always know where they are.
- Light styles (flicker) stay subtle near sightlines so they never mask movement.

### 14.4 Launch maps

| Map | Setting | Layout notes |
|---|---|---|
| **Ashford Keep** | A besieged castle at dusk | Nexus A in the great hall's throne room; Nexus B in the courtyard chapel. Mid is the gatehouse with a portcullis that opens on a timer. Long A runs along the ramparts (bow and Void Lance territory); the catacombs make a tight underpass to B. |
| **Mirewood Abbey** | A ruined monastery in a fog-bound marsh | Water channels (Storm electrification), tight cloisters, Nexus B in the scriptorium, ground fog planes, wooden walkways that can be burned. |
| **Spire of Vel'Thar** | A mage academy tower | A vertical library atrium; Nexus A on the observatory balcony, Nexus B in the alchemy labs; arcane lanterns; one-way rotation teleporter. |

Post-launch candidates: **Frostmere Harbor** (a frozen port) and **Emberforge** (a dwarven forge with lava light styles).

### 14.5 Map build pipeline

```mermaid
flowchart LR
    TB["TrenchBroom .map (Valve 220) + generated FGD"] --> ENT["grimc entities: check against the entity schema"]
    ENT --> ERICW["ericw-tools (separate programs): qbsp, vis, light"]
    ERICW --> LEAK{"Leak check (pointfile)"}
    LEAK -- leak --> TB
    LEAK -- sealed --> CONV["grimc convert: faces, lightmap atlas, PVS, collision brushes, light grid"]
    MAT["materials.gdf + textures"] --> CONV
    CONV --> NAV["Navmesh (Recast, from the offline MVP)"]
    NAV --> VAL["grimc validate: budgets, light floor, entities"]
    VAL --> GBSP["ashford_keep.gbsp"]
    GBSP --> PAK["pakc: .gpk pack + manifest"]
```

- **The map compiler is `grimc` driving ericw-tools.** The content build runs `grimc entities`, which checks the map's entities against the project's schema, and then `grimc bridge`, which runs the external `qbsp`, `vis` and `light` programs and converts their output into `.gbsp`: render faces, the lightmap atlas, PVS, collision brushes and the light grid for models. This pipeline builds every map today, and it is the pipeline for 1.0 ([grimc.md](design/grimc.md)).
- **A native compiler is not scheduled.** The first version of this plan replaced ericw-tools in Phase 3 with our own CSG, BSP, visibility and radiosity code and the Embree library. That is a large amount of new code that would produce what the bridge already produces, so it is no longer on the roadmap ([ADR-0018](adr/ADR-0018-roadmap-scope.md)). It comes back only if one of these happens:
  1. The game needs a lighting or visibility feature that ericw-tools cannot produce and the converter cannot add.
  2. A full-quality compile of a launch map takes more than 10 minutes on a workstation.
  3. A licence or maintenance problem stops us from giving modders ericw-tools as a separate program.
- **Iteration speed:** `grimc bridge --fast` (fast vis, single-pass light) is the gray-box loop, with a target of under 30 s. A full-quality compile must stay under 10 minutes on a workstation, and CI rebuilds all maps nightly.
- **Navmesh:** `grimc` adds a navmesh lump with Recast when bots first need it (the offline MVP, ADR-0019). Agent size and walkable slope are project settings, so the feature serves any game.
- **Modders** get `grimc`, the generated editor files and the pinned ericw-tools release that `tools/fetch_tools.py` downloads (Phase 5).

### 14.6 Entity set

The entity classes are declared once, in `content/defs/entities.gdf` (the entity schema). The TrenchBroom FGD and the [entity catalogue](design/entity-catalogue.md) are generated from it, and every map is checked against it in the content build and in CI ([entity-schema.md](design/entity-schema.md)). The classes belong to SPELLSTRIKE. The engine knows the schema format and none of the classes.

The set planned for 1.0: `info_player_covenant`, `info_player_warden`, `func_buyzone`, `func_nexus` (A or B), `func_detail`, `func_wall`, `func_door`, `func_portcullis`, `func_breakable` (with material), `func_ladder` / `func_ivy`, `func_water`, `trigger_hurt`, `trigger_push`, `trigger_teleport` + `info_teleport_destination`, `light`, `light_spot`, `light_environment` (sun and sky), `light_style_controller`, `env_glow`, `env_sprite`, `env_fog_volume`, `env_fog_plane`, `env_cubemap`, `env_3dsky_camera`, `ambient_sound`, `prop_static`, `info_nav_hint`, `info_map_params` (round settings, palette and fog defaults).

**A class is added to the schema and to the spawner in the phase whose feature first uses it.** The catalogue lists the classes that exist today.

### 14.7 Automated map validation

Validation has two layers, split along the engine/game boundary.

- **General checks, in `grimc validate`** (any project): the map loads; PVS statistics and worst-case visible triangles per leaf; map memory and lightmap pages against the project's **budget profile**; the minimum light floor; spawn points in open space; every entity against the project's schema. From Phase 3, with the navmesh: unreachable areas and stuck spots (hull tests on a grid).
- **SPELLSTRIKE's map rules, as a check in the game's own tests** (Phase 3, with the first final-quality map): spawn-to-site timings computed from navmesh path lengths at run speed; maximum sightline lengths; buy zone and Nexus coverage. These rules read the compiled map through the engine's loader. They are not in `grimc`, which knows nothing about sites or rounds.

Today `grimc validate` still carries SPELLSTRIKE's budget numbers as its defaults and a list of this game's spawn class names. Phase 2 moves both into the project's files (the budget profile named in the manifest, and the schema's class kinds), so the tool is as general as the engine.

---

## 15. Art Production Specifications

### 15.1 Art direction

**Grounded dark fantasy with saturated magic.** Environments use muted, earthy palettes (stone gray, timber brown, moss green, iron black) and hand-painted or photo-sourced textures. **Magic is the most saturated and brightest thing on screen**, which serves both mood and readability. The *rendering* recalls 1998–2001 PC games. The *art style* is our own.

### 15.2 Asset budgets

| Asset | Geometry | Textures | Notes |
|---|---|---|---|
| Player character (third person) | 1,500–2,200 triangles (LOD0), 900 (LOD1), 400 (LOD2) | 512² albedo (BC1) + 512² multipurpose (spec / self-illum / team mask / detail mask) | ≤ 48 bones, ≤ 2 weights per vertex |
| First-person arms + focus | 2,500–4,000 triangles | 512² arms, 256–512² focus | Authored for `viewmodel_fov` 68 |
| Focus world model | 300–800 triangles | 256² | Shares the viewmodel texture where possible |
| Minion (Skeleton, Thrall) | 800–1,200 triangles | 256²–512² | Thralls reuse player models with an undead tint |
| Static props | 50–1,500 triangles | 64²–512² | Baked vertex lighting; instanced |
| World textures | — | 64²–256² (512² rare) | Palette-quantized source, BC1 / BC3 |
| Detail textures | — | 128² grayscale (BC4) | Medium preset and up |
| Sprites and flipbooks | — | 32²–128² frames, 1024² atlases | 8–16 frames per effect |
| Skybox | — | 6 × 256² (Low) / 6 × 512² (High) | Plus optional 3D sky props |
| Decals | — | 64²–128² | Scorch, frost, glyph, blood |

The MVP's ten roster characters are above the player character row (about
4,500 triangles at LOD 0, twice that with their outline shell). The deviation
and its options are open decision D-36
([open-decisions.md](design/open-decisions.md)).

### 15.3 Texture guidelines

- Paint or source at 2–4× the target resolution, then let `texc` downsample and quantize. Keep hand-tuned contrast and crisp edges, the period look of HL1 and Quake II textures.
- **No baked lighting in albedo** (lightmaps handle it), except subtle grime and ambient occlusion in crevices.
- Tileable, with grid-friendly dimensions (64, 128, 256 units) so brushwork aligns.
- Use self-illumination sparingly and purposefully: runes, lanterns, Nexus glyphs.

### 15.4 Animation

- 30 fps sampling, compressed with keyframe reduction in `modelc`. Animation events (footsteps, cast release, recharge sounds) are listed in the model's `.gqc` text file, next to its hitboxes and attachments.
- **Third person:** 8-way locomotion for walk, run and crouch; jump and land; a cast set per focus type (wand, staff, tome, bow, lance, melee, thrown); recharge; plant and seal; 4 directional deaths; flinches. An **aim layer** uses a 9-pose pitch/yaw blend on the upper body.
- **First person:** draw, idle (2 variants), cast, alt-cast or charge, recharge, inspect and holster for every item.
- Server-side, only hitbox-relevant bones (about 15) are evaluated per player per tick, for lag compensation.

### 15.5 Visual effects

- Additive flipbooks, glows, Quake II-style pixel particles, jagged beams, decals and colored dynamic lights. "Chunky and bright," not dense and noisy: **few large particles beat many tiny ones**.
- Every spell has an effect kit: *cast flare* (first and third person), *projectile or tracer*, *impact*, *dynamic light*, *decal* and *lingering* (fields). All are reviewed for readability at 720p on the Low preset.

---

## 16. Tools and Content Pipeline

Tools are general: each takes a project's files as arguments and contains nothing about SPELLSTRIKE. **A new tool is built only when content production is blocked or measurably slowed without it**, and the gate report records the measurement.

| Tool | Input → output | Key features | Status |
|---|---|---|---|
| **grimc** | `.map` (TrenchBroom, Valve 220) → `.gbsp` | Drives ericw-tools (BSP, PVS, lightmaps), converts to `.gbsp` (lightmap atlas, light styles, light grid, collision brushes), entity checks against the schema, validation ([§14.7](#147-automated-map-validation)); `--fast` mode | In use. Navmesh lump in Phase 3 |
| **texc** | PNG / TGA → `.gtex` | Palette quantization, gamma-correct mips, BC1/BC3/BC4, cube maps | In use |
| **modelc** | glTF 2.0 + `.gqc` sidecar → `.gmdl` | Quantization (16-bit positions, oct-encoded normals), meshoptimizer, skeleton, animation compression, hitboxes, attachments, events, LODs | In use |
| **pakc** | Directory trees → `.gpk` + manifest | LZ4 chunks, sorted TOC, checksums for `sv_pure` | In use |
| **defc** | `game.gdf`, `defs/*.gdf` | Manifest and schema checks; generates the editor's FGD and the entity catalogue; typed checks for the other definition files in Phase 2 | In use |
| **TrenchBroom game config** | — | Generated FGD, material browser, compile profiles calling `grimc` | In use |
| **`tools/dev.py`, `tools/ci`** | — | One command for every check CI runs: build, lint, tests, sanitizers, replay, render, fuzz, benchmarks, project validation | In use |
| **`tools/design`** | Definition files → design documents | Time-to-kill tables, movement metrics, economy simulation; CI fails on a stale document | In use |
| **Developer views** | — | Console, cvars, `r_speeds`, `net_graph`, `mem_report`, Tracy, the model and effect viewer (`modelview`) | In use |
| **sndc** | WAV → PCM / ADPCM / Ogg | Loudness normalization, near/far layer pairing, loop points | Not scheduled ([§19.4](#194-not-scheduled)): sounds load as WAV and Ogg today |
| **Blender add-on** (Python) | — | Export presets, hitbox editing (`.gqc`), animation event markers | Not scheduled ([§19.4](#194-not-scheduled)): glTF export and the `.gqc` text file work |
| **In-engine editors** (ImGui) | — | Spell Workbench, particle editor, entity inspector | Not scheduled ([§19.4](#194-not-scheduled), [§10.6](#106-tooling)) |

**Hot reload in dev builds:** textures reload without restarting the map, and the filesystem watches files for any loader that asks. Reload of GDF definitions and effects follows in Phase 2, when playtest tuning needs it ([§10.6](#106-tooling)). Maps reload with `map <name>` after a `--fast` compile.

**Source control:** Git. Trunk-based development with short-lived branches, code review on every merge, and compiled packs built by CI (never committed). Source assets are small text and image files today and live in the repository; **Git LFS** is turned on when the first large binary source assets arrive (final-quality art, Phase 3).

---

## 17. Security and Anti-Cheat

| Layer | Measures |
|---|---|
| **Authority** | The server owns every outcome: damage, economy, charges, cooldowns, movement and round state. Clients send intent only. |
| **Input validation** | Command timing accounting (a speed hack can't produce more ticks than wall-clock time allows, with a small burst allowance); pitch and angle limits; cast interval and resource checks; buy zone and buy time checks; item ownership; plant and seal positional checks. |
| **Information hiding** | PVS plus line-of-sight fog of war ([§8.8](#88-relevancy-and-anti-wallhack-fog-of-war)), audibility culling of sound events, radar only for spotted enemies, reveals granted only by the server. |
| **Content integrity** | `sv_pure` pack checksums; shaders are compiled into packs, so they can't be swapped for see-through versions. |
| **Network security** | Encrypted, authenticated connections (GameNetworkingSockets), challenge-response, rate limiting, and Steam Datagram Relay for official servers (hides server IPs, absorbs DDoS). |
| **Detection and review** | Server-side heuristics (snap-angle statistics, reaction-time outliers, pre-fire through walls), and every official match is recorded as a server demo, ready for review. Community review tooling comes later. |
| **Client anti-cheat** | Decided in Phase 4: **Easy Anti-Cheat via Epic Online Services** (free; supports Linux and Steam Deck) or **VAC** if shipping on Steam. |
| **Engineering hygiene** | Fuzzed parsers (packets, packs, maps, GDF), ASan/UBSan CI builds, no trust in any client-supplied size or index, and rcon over authenticated channels only. |

---

## 18. Testing, QA and Performance Engineering

### 18.1 Automated tests

| Test type | What it covers | When |
|---|---|---|
| Unit tests (doctest) | core containers, math, bitstreams, delta codec, damage model, economy | Every commit |
| **Golden movement tests** | Recorded `UserCmd` streams → expected position and velocity hashes | Every commit, every compiler |
| Prediction consistency | Loopback client vs server: zero prediction errors without packet loss | Every commit |
| Network simulation | Bot matches at 80/150/250 ms latency with 2–5% loss and jitter; checks hit-reg disagreement rate and correction counts | Nightly |
| Bot soak | 24-hour dedicated server with bots; memory growth, tick-time stability, crash-free | Weekly |
| Fuzzing (libFuzzer) | Packet, pack, map and GDF parsers | Continuous |
| Sanitizer builds | ASan and UBSan client and server running bot matches | Nightly |
| Content validation | `grimc` validation, GDF validator, texture and model budgets | Every content commit |
| **Performance: `timedemo`** | Reference demos per map played back as fast as possible; median frame time, 1% lows and peak memory | Nightly on lab hardware |

### 18.2 Reference hardware lab

| Rig | Purpose |
|---|---|
| Intel Core i3-6006U, **HD Graphics 520**, **2 GB RAM**, HDD, Windows 10 | Primary minimum spec |
| AMD Ryzen 3 2200U, **Radeon Vega 3**, **2 GB RAM**, eMMC or HDD, Windows 10 | AMD minimum spec |
| Intel Core i5 with **UHD 620**, 4 GB, Linux (Mesa) | Recommended spec, Linux |
| Intel Haswell with **HD 4400**, 2 GB | Stretch target |
| Steam Deck | Linux, handheld |
| Mid-range desktop with a discrete GPU | Competitive high-refresh target |

Machines with more RAM can be limited for testing with `bcdedit /set truncatememory` (Windows) or the `mem=2G` kernel parameter (Linux), but **at least two rigs physically have 2 GB**, because a truncated machine with a fast SSD hides paging behavior.

### 18.3 Performance process

- **Regressions over 5%** in `timedemo` median or 1% lows, or any memory category over budget, fail the nightly run and alert the owning team.
- `r_speeds`, `mem_report` and Tracy captures are attached to every performance bug.
- Each milestone gate includes a **perf certification** on all lab rigs.

### 18.4 Human playtesting

- **Internal playtests** twice weekly from Phase 2: structured surveys, `net_graph` captures and demos of every session.
- **External playtests** from Phase 4 (closed alpha), with opt-in telemetry: heatmaps of kills and deaths, buy and win rates, round-end reasons, hit-registration disagreement samples, and frame-time distribution per GPU model.
- **Feel panels:** experienced Counter-Strike, Valorant and Quake players evaluate movement and gunplay feel at every milestone.

### 18.5 Codebase health at every gate

A phase gate checks the codebase as well as the game. The gate report ([§19.0](#190-scope-rules-for-every-phase), rule 6) must show:

- `python3 tools/dev.py lint` clean on the whole tree: formatting, clang-tidy with the coding guide's limits (no function over 150 lines or over a cognitive complexity of 100), the layering rules, suppressions with reasons.
- **Nothing unused:** a scan for functions that nothing calls, no library in `vcpkg.json` without a user, and no CMake target that links a module it does not include. What the scan finds is deleted or gets a named first user in the next phase.
- **The boundary holds:** `check_arch.py` passes, the sandbox example builds on the engine alone and plays to the end in CI, and `dev.py validate` passes for every project.
- **Growth is explained:** lines of first-party code now and at the previous gate, every new module, tool and library with the feature that first uses it, and every engine change with the game need that pulled it.

---

## 19. Production Roadmap

The roadmap assumes a January 2027 start and the staffing in [§20](#20-team-and-staffing). **Each phase ends in a go/no-go gate**, and a phase is not complete until its exit criteria are met on the reference hardware.

From Phase 2 on, every phase is described by what **the game** gains. The engine and its tools already exist; they change only where a phase's game features need a general capability that is missing ([§19.0](#190-scope-rules-for-every-phase)).

### 19.0 Scope rules for every phase

These rules decide what may enter a phase. They are recorded in [ADR-0018](adr/ADR-0018-roadmap-scope.md).

1. **A phase builds the game.** Every deliverable is something a player, designer, level designer or server operator uses by the end of the phase. Engine work is never a deliverable on its own.
2. **Engine and tool work is pulled by a game need of the current phase, and it is built in general form.** It must pass the test in [§5.11](#511-the-enginegame-boundary). The phase table lists each engine item next to the game feature that needs it.
3. **The engine is not narrowed.** No phase removes an engine capability or fixes one to SPELLSTRIKE's value. Where a general tool still carries this game's names or numbers, the next phase that touches the tool moves them into the project's files.
4. **Nothing before its first use.** No module, library, tool, option, file format or abstraction is added for a later phase. A library enters `vcpkg.json` in the change that first calls it.
5. **Reuse first.** To deliver a feature, try in this order: data in an existing definition file, then an existing engine module, then an existing library or external tool, then new code. New code that duplicates a working external tool needs an ADR.
6. **Growth is measured at the gate.** The gate report lists the size of the codebase and its change since the last gate, every new module, tool and library with its first user, and every engine change with the need that pulled it ([§18.5](#185-codebase-health-at-every-gate)). Anything without a user is removed before the gate passes.
7. **The 2001 feature ceiling still holds** ([§6.2](#62-the-2001-feature-ceiling)).

### 19.1 Phases

See the [online plan](ONLINE_PLAN.md) and [validation status](status/online.md).

**Where the project stands (December 2026).** The code was started ahead of the calendar below.

| Phase | State |
|---|---|
| 0 | Engineering is done: Spikes A to D, ADR-0001 to ADR-0013 and the design documents. Still open: the hardware lab does not exist yet, so the gate's measurements on the minimum-spec rigs and the movement feel panel have not happened. |
| 1 | Implemented: the engine core, renderer, audio, collision, movement with golden tests, the content compilers and a playable client. The gate stays open until it is measured on the lab; the measurement on a software rasterizer is in the [gate report](status/2026-12-15-wave4-gate-report.md) and does not decide the gate. |
| 2 | Partly implemented, because the spikes needed it: dedicated, listen and loopback servers, user commands, delta-compressed snapshots, prediction and interpolation, lag compensation for hitscan and melee, PVS relevancy, `net_graph`, fake lag and loss, route-following bots, and two spells in the client (Fireball, Stormcaller). The rest is in the table below. |
| 3 to 6 | Not started. Items, modes, archetypes and the economy exist as definition data; their rules are built in the phase that needs them. |

After Phase 1 the engine has also been made general-purpose (ADR-0016), third-party code moved to vcpkg (ADR-0015), and the code was brought under one coding guide (ADR-0017). None of this changed the game's schedule.

**Next: the offline MVP ([MVP_PLAN.md](MVP_PLAN.md), [ADR-0019](adr/ADR-0019-offline-mvp.md)).** Before the rest of Phases 2 and 3, the project builds an offline MVP: a complete 5v5 Sunder match against bots on Ashford Keep with its final layout and temporary art, shipped as a downloadable playtest build for Windows and Linux. It takes the offline, single-map parts of Phases 2 and 3 and pulls Sunder bots forward from Phase 4. Online play (the rest of Phase 2) follows it; final-quality art and the external fun test stay Phase 3 gate items. The engine and tool items it pulls are marked "MVP" in the second table below.

**What each phase builds.** Phases 0 and 1 built the foundation and are kept as a record. From Phase 2 on, every deliverable is a game feature or game content.

| Phase | Months | Goal | Key deliverables | Exit criteria (gate) |
|---|---|---|---|---|
| **0. Pre-production: "Spikes"** | 0–2 | Prove the riskiest technology and lock decisions | ADR-0001 to ADR-0012 (language, libraries, formats, tick, transport); hardware lab; **Spike A:** SDL3 + sokol_gfx rendering a TrenchBroom map compiled by ericw-tools, with lightmaps and PVS; **Spike B:** pmove in a box map; **Spike C:** 10 headless clients plus server with prediction under fake lag; **Spike D:** Fireball and lightning bolt in gray-box; paper design for modes, economy and archetypes | Spike A at ≥ 200 FPS on the HD 520 rig with < 250 MB RAM; movement feel panel approves Spike B; Spike C stable at 100 ms / 2% loss; all ADRs signed |
| **1. Engine foundation: "First Light"** | 2–6 | A playable, lit, moving single-player sandbox | Core (arenas, containers, cvars, console, fs, packs, logging, Tracy); platform and raw input; renderer v1 (world, light styles, dynamic lights, sky, models, sprites, particles, beams, decals, viewmodel, 2D, fonts); brush collision and movers; pmove v1 with golden tests; texc and modelc v1; BSP2 → `.gbsp` converter; audio v1; demo record and `timedemo` | Bunny-hop through a lit gray-box map on the minimum-spec rigs at ≥ 100 FPS at 720p and < 300 MB RAM; golden tests green on all compilers |
| **2. Networked prototype: "First Blood"** | 6–9 | Feels-good online combat | **Skirmish mode** over the internet for 10 players; 6 items (Hex Wand, Warden Wand, Stormcaller, Fireball, Longbow, Dagger) with health and wards; lag compensation and prediction for fast and slow projectiles; scoreboard; main menu, connect and settings screens; reload of definition files for tuning; internal playtests twice a week | 10-player internet Skirmish at 64 Hz; blind hit-registration satisfaction ≥ 80% at 80 ms; ≤ 40 KB/s per client; server ≤ 2 ms per tick; playtesters "want one more game" |
| **3. Vertical slice: "Sunder"** | 9–14 | The full game loop, at shippable quality, on one map | Sunder rules, economy, buy menu, Rift Seed plant and seal; **Ashford Keep at final quality** plus one gray-box map; 12 items and 4 utilities (Fog, Sunburst, Dragonfire, Thunder); Grave Bell minions; 2 archetypes (Wizard, Warlock); one character model per faction; HUD v1, radar with spotting, kill feed, spectating; line-of-sight relevancy on top of the PVS; the game's map rule checks ([§14.7](#147-automated-map-validation)) | Weekly internal 5v5 nights; minimum spec 60 FPS with 1% lows ≥ 45 FPS and < 480 MB; external fun test: ≥ 4/5 average and ≥ 70% "would play again" |
| **4. Closed alpha** | 14–19 | Content- and feature-complete for 1.0 | All 6 archetypes and signatures; full arsenal (14 items, 7 utilities); 3 maps; Spellbook, Arena, Retakes and Practice modes; bots that play every mode; rcon and admin; spectating of live matches and demo review; anti-cheat v1 and vendor integration; full settings, crosshair editor, accessibility; voice chat (open decision 8); opt-in telemetry and crash reporting | 500-player closed alpha; crash rate < 0.5 per 100 play hours; all lab rigs certified; no blocker bugs open |
| **5. Open beta** | 19–24 | Polish, balance, scale and launch readiness | Balance passes from telemetry; final audio and UI; localization (5 languages); store integration (accounts, server list, relay, Workshop for maps); optional matchmaking and ranked (see [§23](#23-open-decisions)); the modding kit: documentation for the tools that already exist (TrenchBroom config, generated FGD, `grimc`, `defc`); load test with 200 concurrent servers | Launch readiness review: stability, performance, live-ops and support playbooks |
| **6. Launch and live** | 24+ | Grow and sustain | 1.0 release; a new map per quarter; a new archetype every six months; seasonal balance; community server and modding support; tournament tooling | KPIs: retention, concurrent players, server health, cheat-report resolution time |

**What the engine and tools gain in each phase.** Each item is general, and each is listed with the game feature that pulls it. A phase adds nothing else to `engine/` or to the content compilers; a need found during the phase is added to this table with its reason before it is built.

| Phase | Engine or tool item (general form) | Pulled by |
|---|---|---|
| MVP | `engine/nav` and a navmesh lump baked by `grimc` (Recast and Detour), moved from Phase 3 (ADR-0019) | Bots must walk Ashford Keep in the offline MVP; then Grave Bell minions |
| MVP | The client finds its content folder next to its executable; `tools/package.py` and a release workflow | The downloadable, double-click playtest build |
| 2 | Done — GameNetworkingSockets as a third transport behind the existing transport interface (ADR-0008) | The internet playtest needs encrypted, authenticated connections |
| 2 (in the MVP) | Typed checks in `defc` for item, effect and material definition files, reusing the entity schema's value checks | Six items become playable and playtest tuning edits their definition files daily |
| 2 (in the MVP) | `grimc validate` takes its limits from the project's budget profile and its spawn classes from the schema | Rule 3: the tool carries this game's numbers and names; the sandbox project found it |
| 3 | Renderer features of [§6](#6-rendering-the-late-90s-look) that the final-quality Ashford Keep uses and the renderer lacks. Each one is named in the gate report | The first final-quality map. Nothing in §6 is built for a map that does not use it |
| 4 | Gamepad input in `engine/platform` | Steam Deck as a launch platform (open decision 4) |
| 4 | Voice capture and playback in `engine/audio` with Opus, only if open decision 8 chooses in-house voice | Voice chat |
| 4 | A crash-report hook in `engine/core` (a callback with the log tail and build id) | Opt-in crash reporting in the alpha |
| 5 | Store services behind the existing platform and transport interfaces (Steamworks: accounts, server list, relay, Workshop) | Distribution on a store |
| 5 | String tables for translated text (`engine/core`) | Localization |
| 6 | Fixes, and whatever a live feature pulls under the same rules | — |

Gameplay systems are absent from this table on purpose: rounds, economy, spells, archetypes, minion behaviour, bots, relevancy policy, HUD and menus are all game code and game data ([§5.11](#511-the-enginegame-boundary)).

### 19.2 Timeline

```mermaid
gantt
    title SPELLSTRIKE roadmap (assumes a January 2027 start)
    dateFormat YYYY-MM-DD
    axisFormat %b %Y
    section Pre-production
    Phase 0 Spikes and hardware lab          :p0, 2027-01-04, 60d
    section Engine
    Phase 1 First Light                      :p1, after p0, 120d
    section Prototype
    Phase 2 First Blood                      :p2, after p1, 90d
    section Vertical slice
    Phase 3 Sunder slice                     :p3, after p2, 150d
    section Alpha
    Phase 4 Closed alpha                     :p4, after p3, 150d
    section Beta
    Phase 5 Open beta                        :p5, after p4, 150d
    section Launch
    1.0 launch                               :milestone, launch, after p5, 0d
```

### 19.3 The first 90 days (Phase 0 and early Phase 1)

This sprint plan is kept as a record; its engineering column is done (see the state table in [§19.1](#191-phases)). Dependencies are no longer vendored: they come from vcpkg (ADR-0015).

Two-week sprints:

| Sprint | Engineering | Design and art |
|---|---|---|
| **1** | Repository skeleton, CMake, CI (Windows MSVC, Linux Clang and GCC), vendored dependencies, SDL3 window, sokol_gfx clear screen, console and cvar skeleton, ADR template | Pillars review; Sunder rules and economy paper draft; reference board for the rendering look |
| **2** | Load ericw-tools BSP2 output: world rendering with lightmaps, free-fly camera, PVS culling; buy and configure the hardware lab | Gray-box Ashford Keep layout v0 in TrenchBroom; texture style tests (palette quantization) |
| **3** | Brush collision traces; pmove v0; movement lab maps; golden-test framework | Movement metrics sheet; archetype paper designs |
| **4** | Networking spike: loopback and UDP, user commands, snapshots, prediction, fake lag | Spell list v1 with numbers; time-to-kill calculator spreadsheet |
| **5** | `modelc` (glTF → `.gmdl`), skinned rendering, hitboxes; first viewmodel; Fireball sprite with dynamic light and trail | First character blockout; first staff viewmodel; Fireball and lightning effect kits |
| **6** | Hitscan lightning with lag compensation; Skirmish loop with 2–10 players; Playtest #1; **Phase 0 gate review** | Playtest #1 survey; Ashford Keep gray-box v1 |

### 19.4 Not scheduled

These items were in earlier versions of this plan or are common requests. None is built unless its condition is met; when one is, it enters the phase table above with its reason. This list is how the roadmap avoids growing the codebase ahead of need.

| Item | Why it is not scheduled | Comes back when |
|---|---|---|
| Native map compiler in `grimc` (own CSG, BSP, PVS, radiosity; Embree) | The ericw-tools bridge builds every map | One of the three conditions in [§14.5](#145-map-build-pipeline) |
| `sndc` sound compiler | WAV and Ogg files load directly | The audio memory budget ([§3.3](#33-memory-budget-client-minimum-spec)) is exceeded, or loudness differences between sounds become a recurring playtest finding |
| Blender add-on | glTF export and the `.gqc` text file cover models, hitboxes and events | Artists name hitbox or event authoring as their largest time cost at a gate review |
| In-engine editors (Spell Workbench, particle editor, entity inspector; Dear ImGui) | The console, cvars, file reload, `tools/design` and `modelview` cover tuning today | A named tuning job is shown to be too slow with them ([§10.6](#106-tooling)) |
| Clay layout library | Menus use the HUD's anchor layout | A menu needs flow layout that anchors cannot express |
| Master server and other back-end services of our own; Go | The store platform provides server lists, accounts and matchmaking | The game ships somewhere without those services. Such services live in a separate repository |
| Seer Relay (mass spectating with a delay) | In-game spectating and server demos exist | An event needs more spectators than a game server can carry |
| zstd delta patches in `pakc` | Store platforms deliver patches | The game is distributed outside a store |
| HRTF audio, portal-path sound | Stereo panning with occlusion is the design | Playtests show players misjudging direction ([§12.1](#121-technology)) |
| Metal backend (macOS) | Windows and Linux are the launch platforms | macOS becomes a target after launch |
| Scripting VM (Luau) | Spells and modes are data plus C++ primitives (ADR-0010) | After 1.0, as its own decision |
| `framework/` and `sdk/` layers, more example games | One game and the sandbox do not share gameplay code | A second project needs the same code as SPELLSTRIKE (ADR-0016) |

---

## 20. Team and Staffing

### 20.1 Core team (peak, about 15 people)

| Role | Count | From phase | Notes |
|---|---:|---|---|
| Technical director / lead engine programmer | 1 | 0 | Owns architecture and ADRs; ideally has shipped a custom engine or deep Quake/Source experience |
| Rendering engineer | 1 | 0 | Renderer, `grimc` lighting, performance |
| Network and server engineer | 1 | 0 | Netcode, lag compensation, relevancy, servers, anti-cheat |
| Gameplay engineers | 2 | 1 | Movement, spells, rules, AI, UI code |
| Tools engineer | 1 | 1 | `grimc`, `texc`, `modelc`, pipelines, editor integration |
| Game designer (systems and balance) | 1 | 0 | Economy, spells, archetypes, telemetry |
| Level designers | 2 | 0 (one), 2 (two) | Gray-box from Phase 0; final maps |
| Environment artists (textures and props) | 2 | 1 | Period texture craft is a key skill |
| Character artist and animator | 2 | 1 | Characters, viewmodels, animation |
| VFX / technical artist | 1 | 2 | Sprites, particles, beams, material setup |
| Sound designer | 1 | 2 (contract), 4 (full time) | School sonic identities, footsteps, voice direction |
| UI/UX designer | 0.5 | 3 | HUD, menus, accessibility |
| QA (including lab ownership) | 1 → 3 | 1 | Grows for alpha and beta |
| Producer | 1 | 0 | Planning, gates, external partners |
| Community and live-ops / DevOps | 1 | 4 | Servers, platform services, community programs |

### 20.2 Lean alternative

A **6–8 person** team (3 engineers, 1 designer who also builds levels, 2 artists, contracted audio and QA) can deliver the same plan in roughly **36–40 months** by cutting launch content to 2 maps and 4 archetypes, and deferring matchmaking and Spellbook mode to post-launch.

---

## 21. Risks and Mitigations

| # | Risk | Likelihood | Impact | Mitigation |
|---|---|:-:|:-:|---|
| 1 | Custom engine scope creep | High | High | The 2001 feature ceiling ([§6.2](#62-the-2001-feature-ceiling)) as a hard rule; the scope rules of [§19.0](#190-scope-rules-for-every-phase) (engine work only when a game feature of the current phase pulls it); mature libraries for everything that isn't core; phase gates; a technical director with veto power on new engine features |
| 2 | Spell gameplay undermines tactical precision (splash spam, visual noise) | High | High | Hitscan bolt backbone; splash limited by charges, cost and self-damage; readability rules ([§9.14](#914-readability-and-feedback-rules)); playtests from Phase 2 |
| 3 | Memory overruns on 2 GB machines | Medium | High | Per-category budgets enforced in code and CI; real 2 GB rigs; BC compression and LZ4; no streaming system to get wrong |
| 4 | Integrated GPU driver bugs (especially Intel OpenGL on Windows) | Medium | Medium | D3D11 as the Windows default; GL 4.1 core fallback; driver workaround table; broad lab coverage |
| 5 | Projectile netcode feels unfair | Medium | High | Early spike (Phase 0); per-class lag compensation strategy ([§8.7](#87-lag-compensation)); hit-registration telemetry; tunable caps |
| 6 | Cheating | High | High | Server authority, fog of war, `sv_pure`, server demos, client anti-cheat vendor in Phase 4 |
| 7 | Movement tech breaks tactical pacing | Medium | Medium | Bunny-hop cap and landing penalty as replicated cvars; uncapped play lives in Arena mode |
| 8 | The map pipeline depends on an external compiler (ericw-tools) | Low | Medium | The version is pinned and fetched by `tools/fetch_tools.py`; `.gbsp` is our own format, so the converter is the only code that knows the external one; the conditions that bring back a native compiler are written down ([§14.5](#145-map-build-pipeline)) |
| 9 | Hiring experienced engine programmers | Medium | High | Well-documented period techniques; clear ADRs and design docs; contractors with Quake/Source modding backgrounds |
| 10 | Legal similarity to existing games | Low | High | Original names, maps and assets; clean-room implementation policy; trademark search on the final title ([§22](#22-legal-and-ip-guardrails)) |
| 11 | Minion AI costs (CPU, bandwidth) | Low | Medium | Hard caps (10 alive), 10 Hz thinking, small net state |
| 13 | Game features leak into the engine, or the engine is bent to fit this one game | Medium | High | The boundary rules and the test of [§5.11](#511-the-enginegame-boundary); `check_arch.py` on every push; the sandbox example built on the engine alone in CI; engine changes listed at each gate with the need that pulled them |
| 14 | The codebase grows faster than its use (speculative tools, options and layers) | Medium | Medium | Scope rules 4 to 6 of [§19.0](#190-scope-rules-for-every-phase); the not-scheduled list ([§19.4](#194-not-scheduled)); the unused-code scan and size report at each gate ([§18.5](#185-codebase-health-at-every-gate)); the coding guide's limits enforced by clang-tidy |
| 12 | Cold-start player population for a multiplayer-only game | High | High | Bots and offline play from day one; community servers and LAN; Arena and Skirmish for casual players; low price or free-to-play (see [§23](#23-open-decisions)); creator and modding outreach; regional playtest communities during alpha |

---

## 22. Legal and IP Guardrails

- **Names:** never use "Counter-Strike," "Search and Destroy," "Valorant," "Halo" or other third-party marks in the product, store page copy or in-game text. Run a trademark search on the final title before announcement.
- **Maps:** no 1:1 recreations of existing competitive maps. Layouts follow general genre principles (lanes, sites, chokes), with original geometry and art.
- **Code:** the Half-Life SDK license restricts its code to use with Valve's engine, and the Quake engine source releases are GPL. **No code from either is copied into Grimoire.** Behavior is reimplemented from public descriptions and this specification (a clean-room policy for movement and netcode), and verified by golden tests and feel panels.
- **Tools:** TrenchBroom and ericw-tools (GPL) are used only as **separate programs**. Their output data is ours; their code is never linked or copied into our codebase.
- **Third-party licenses:** tracked in `third_party/LICENSES.md` and shown in the in-game credits. GPL and LGPL dependencies are not allowed in runtime binaries.
- **Fantasy terminology:** use generic spell names. Avoid terms that are product identity of existing tabletop or video-game franchises.
- **Fonts and audio:** licensed for commercial use (for example SIL OFL fonts); voice actor contracts cover in-game use and marketing.

---

## 23. Open Decisions

| # | Decision | Options | Recommendation | Needed by |
|---|---|---|---|---|
| 1 | Business model | Premium ($15–20) vs free-to-play with cosmetics | **Low-price premium** at launch: less cheating pressure, simpler economy; revisit free-to-play after launch | End of Phase 3 |
| 2 | Archetypes | Hybrid archetypes vs pure loadout | **Hybrid**, with the `mp_archetypes 0` Classic rule set for leagues | Phase 0 gate |
| 3 | Ranked matchmaking at launch | Community servers only vs official matchmaking | **Community servers plus official casual at launch; ranked within 3 months** | Phase 4 |
| 4 | Platforms at launch | Windows only vs Windows + Linux/Steam Deck | **Windows + Linux/Steam Deck** (GL 4.1 core path is already required) | Phase 3 |
| 5 | Client anti-cheat vendor | EOS Anti-Cheat vs VAC vs none | **EOS Anti-Cheat** (free, cross-store, Linux support) | Phase 4 |
| 6 | Bunny-hop default | Cap 1.0 / 1.15 / uncapped | **1.15**, validated in Phase 2 playtests | Phase 2 gate |
| 7 | Friendly fire default | Off / reduced / full | **Reduced** (33% direct, 50% area) | Phase 3 |
| 8 | Voice chat | In-house Opus vs platform voice | **In-house Opus** (cross-store, server-moderated) | Phase 4 |
| 9 | Open-source the engine | Closed vs open (GPL or permissive) | **Closed engine, open modding SDK**; revisit after launch | Phase 0 gate |
| 10 | Final title and faction names | Placeholder names | Naming exercise plus trademark search | End of Phase 3 |
| 11 | Map compiler | Keep the ericw-tools bridge vs build a native compiler | **Decided (ADR-0018): keep the bridge.** A native compiler returns only on the conditions in [§14.5](#145-map-build-pipeline) | Decided December 2026 |
| 12 | Menu layout | Anchor layout (as the HUD) vs the Clay library | **Anchors first**; Clay only if a menu needs flow layout | Phase 2 |
| 13 | Server list and accounts | Store platform services vs our own master server and back end | **Platform services**; our own only where the game ships without them, in a separate repository | Phase 4 |
| 14 | In-game tuning editor (Spell Workbench) | Build it vs definition reload plus generated reports | **Reload and reports first**; decide at the Phase 2 gate from playtest tuning experience | Phase 2 gate |

---

## Appendix A: Default Cvars

| Cvar | Default | Description |
|---|---|---|
| **Movement** (replicated) | | |
| `sv_gravity` | 800 | Gravity in u/s² |
| `sv_accelerate` / `sv_airaccelerate` | 5.5 / 12 | Ground / air acceleration |
| `sv_air_wishcap` | 30 | Air wish-speed clamp |
| `sv_friction` / `sv_stopspeed` | 5.0 / 80 | Ground friction |
| `sv_bhop_cap` | 1.15 | Jump speed cap (multiple of item speed; 0 = uncapped) |
| `sv_landing_penalty` | 1 | Landing stamina slowdown |
| **Network** | | |
| `sv_tickrate` | 64 | Server simulation rate (64 or 128) |
| `cl_interp_ratio` | 2 | Interpolation delay in snapshots |
| `sv_maxunlag` | 0.2 | Maximum lag compensation (seconds) |
| `rate` | 96000 | Maximum downstream bytes per second |
| `net_fakelag` / `net_fakeloss` / `net_fakejitter` | 0 | Network condition simulation (dev) |
| `sv_pure` | 1 | Enforce pack checksums |
| **Rules** | | |
| `mp_roundtime` | 115 | Round time in seconds |
| `mp_freezetime` / `mp_buytime` | 15 / 20 | Freeze and buy windows (seconds) |
| `mp_rift_timer` | 40 | Seconds from plant to eruption |
| `mp_maxrounds` | 24 | MR12 |
| `mp_startmoney` / `mp_maxmoney` | 800 / 16000 | Economy |
| `mp_friendlyfire` | 1 | 33% direct, 50% area |
| `mp_archetypes` / `mp_archetype_limit` | 1 / 2 | Archetypes on; maximum duplicates per team |
| **Rendering** (client) | | |
| `r_preset` | auto | classic / low / medium / high (auto-detected) |
| `r_texture_filter` / `r_anisotropy` | trilinear / 1 | Texture filtering |
| `r_lightmap_filter` | 1 | 0 = nearest "chunky luxels" |
| `r_dlights_max` | 4 | Dynamic lights per surface |
| `r_msaa` | 0 | 0, 2 or 4 |
| `r_render_scale` | 1.0 | Internal resolution scale (0.5–1.0) |
| `r_aspect_mode` | native | native / 4:3 bars / 4:3 stretched |
| `r_palette_mode` | 0 | 256-color palette pass |
| `fov_desired` / `viewmodel_fov` | 90 / 68 | Horizontal FOV at 4:3 (Hor+), viewmodel FOV |
| `fps_max` | 0 | 0 = uncapped |
| **Input** | | |
| `sensitivity` | 2.0 | Mouse sensitivity |
| `m_yaw` / `m_pitch` | 0.022 / 0.022 | Degrees per mouse count |
| `m_rawinput` | 1 | Raw mouse input |

---

## Appendix B: Glossary

| Term | Meaning |
|---|---|
| **BSP** | Binary Space Partitioning: the tree that organizes brush-built level geometry for fast visibility and collision queries |
| **Brush** | A convex solid authored in the level editor; the world is built from them (CSG) |
| **PVS** | Potentially Visible Set: precomputed, per region, which other regions could possibly be seen |
| **Lightmap / luxel** | A baked texture of lighting applied over surfaces; a luxel is one lightmap texel |
| **Light style** | An animated brightness pattern (such as torch flicker) applied to baked lighting |
| **Light grid** | A 3D grid of baked lighting samples used to light moving models |
| **Hull** | The box used for player collision (standing or crouched) |
| **Pmove** | The shared player-movement code run by both client and server |
| **UserCmd** | One tick of player input (movement keys, buttons, view angles) sent to the server |
| **Snapshot** | The server's view of the game state at one tick, delta-compressed per client |
| **Tick** | One fixed simulation step (15.625 ms at 64 Hz) |
| **Prediction** | The client simulating its own actions immediately instead of waiting for the server |
| **Interpolation** | Rendering remote entities slightly in the past, between two received snapshots |
| **Lag compensation** | The server rewinding hitboxes to the moment the shooter saw them |
| **Fog of war (network)** | Not sending enemy data to a client who cannot plausibly see or hear it |
| **Ward / Hood** | This game's armor: body coverage / head coverage |
| **Focus** | A primary spell item (staff, tome, lance, bow) |
| **Arcane Drift** | This game's recoil: a learnable spread pattern for automatic spells |
| **Rift Seed / Ley Nexus / Seal** | This game's bomb / bomb site / defuse |
| **Archetype / signature** | A player's class: one passive and one free signature spell with a charge per round (the Wizard's Arcane Barrier, the Warlock's Hex Mark); `mp_archetypes 0` is the Classic rule set without them |
| **Marked** | The Hex Mark's status: 4 s of +10% damage taken, visible to the marking team through walls |
| **Minion** | A small server-driven character a spell or utility raises (the Grave Bell's Skeletons) |
| **GDF** | Grimoire Definition Format: text files defining spells, items, materials and rules |
| **FGD** | Entity definition file format read by TrenchBroom |
| **RHI** | Rendering Hardware Interface: the thin wrapper over the graphics API |
| **ADR** | Architecture Decision Record |

---

## Appendix C: Recommended Reading

Public material that the team should read during Phase 0:

- **Networking**
  - Yahn W. Bernier, *Latency Compensating Methods in Client/Server In-game Protocol Design and Optimization* (GDC 2001)
  - Valve Developer Community, *Source Multiplayer Networking* and *Lag Compensation*
  - Fabien Sanglard, *Quake 3 Source Code Review: Network Model*
  - Glenn Fiedler (Gaffer On Games), *Fix Your Timestep!*, *Snapshot Compression*, *State Synchronization*
  - Tim Ford, *Overwatch Gameplay Architecture and Netcode* (GDC 2017)
  - David Aldridge, *I Shot You First: Networking the Gameplay of Halo: Reach* (GDC 2011)
  - Riot Games Technology blog, *Peeking into VALORANT's Netcode* and *Demolishing Wallhacks with VALORANT's Fog of War*
- **Rendering and engines**
  - Michael Abrash, *Graphics Programming Black Book* (the Quake chapters) and *Ramblings in Realtime*
  - Fabien Sanglard, *Quake 2 Source Code Review*
  - The TrenchBroom manual and the ericw-tools documentation (map formats, compile options)
  - Mikko Mononen, Recast & Detour documentation
- **Movement**
  - Adrian Biagioli, *Bunnyhopping from the Programmer's Perspective*
  - Community documentation of GoldSrc and Quake movement behavior (behavior only; see [§22](#22-legal-and-ip-guardrails))
