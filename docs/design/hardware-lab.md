# Reference hardware lab

| | |
|---|---|
| **Status** | Phase 0 plan, v1 (2026-12-14). Procurement in sprint 2 (§19.3); measurements from Spike A onward |
| **Owners** | QA lead (lab owner); rendering engineer (performance gates); producer (procurement budget) |
| **Inputs** | [PROJECT_PLAN §3](../PROJECT_PLAN.md#3-target-hardware-and-performance-budgets) (targets, budgets), §18.2–18.3 (lab and process), §19.1 (gates) |
| **Related** | [rendering-look.md §5](rendering-look.md#5-screenshot-checklist) (screenshots), ADR-0004 (graphics API floor), ADR-0011 (memory budgets), ADR-0012 (CI) |

CI proves correctness; this lab proves the performance promise. Every
performance gate (Phase 0's Spike A, Phase 1's "First Light", every later
milestone) is measured here, on physical machines, with one protocol.

## 1. Rigs

| # | Rig | Purpose | Memory | OS | Default backend |
|---|---|---|---|---|---|
| R1 | Intel Core i3-6006U, HD Graphics 520, **2 GB**, 5,400 rpm HDD | **Primary minimum spec**, gate rig | **Physical 2 GB** (one 2 GB DDR4 SO-DIMM) | Windows 10 22H2 | D3D11 (GL 4.6 available) |
| R2 | AMD Ryzen 3 2200U, Radeon Vega 3, **2 GB**, eMMC or HDD | AMD minimum spec, gate rig | **Physical 2 GB** if a fully socketed model is found; otherwise truncated (section 4) | Windows 10 22H2 | D3D11 (GL 4.6 available) |
| R3 | Intel Core i5 (8th gen), UHD 620, 4 GB, SSD | Recommended spec, Linux | Physical 4 GB | Debian 12 (Mesa 22.3, the floor) and Ubuntu 24.04 LTS (current Mesa), dual boot | GL 4.1 core (Mesa exposes 4.6) |
| R4 | Intel Haswell, HD Graphics 4400, **2 GB** | Stretch target (45+ FPS at 1024×768, Classic) | **Physical 2 GB** (one 2 GB DDR3L SO-DIMM) | Windows 10 22H2; Linux live USB for Mesa checks | D3D11 (GL 4.3 on Windows, 4.5 on Mesa) |
| R5 | Steam Deck | Linux handheld | 16 GB (not limited; checks SteamOS and Proton-free native Linux) | SteamOS stable | GL 4.1 core |
| R6 | Mid-range desktop, discrete GPU, 240 Hz 1080p monitor | Competitive high-refresh target, developer reference | 16 GB | Windows 11 and Linux | D3D11 / GL |

At least two rigs physically have 2 GB (§18.2): **R1 and R4 always, R2 when
possible**. A truncated machine with a fast SSD hides paging behaviour, which is
exactly what the 2 GB target must expose.

Graphics API floor ([ADR-0004](../adr/ADR-0004-sokol-gfx-rhi.md)): D3D11
feature level 11_0 on Windows and **OpenGL 4.1 core** elsewhere. Every lab GPU
clears it: HD 520 and Vega 3 expose GL 4.6 on Windows and Mesa, HD 4400 exposes
GL 4.3 on Windows and 4.5 on Mesa, and CI's Mesa llvmpipe exposes 4.5 core.

**Windows 10 note.** Windows 10 left mainstream support in October 2025 and
consumer extended security updates end in October 2026. Windows 11 requires
4 GB of RAM, so the 2 GB population this game targets runs Windows 10 or Linux.
The lab keeps Windows 10 22H2 on R1, R2 and R4 because that is what the target
audience runs; see [open-decisions.md](open-decisions.md) D-16.

## 2. Procurement list

Indicative prices are for refurbished or used units in late 2026, in US
dollars, and must be re-checked at purchase. Model names are examples of
machines that shipped with the right CPU and GPU; always verify the exact CPU,
the GPU, the BIOS memory options and **that all RAM is socketed** (a model with
soldered memory cannot be brought down to a physical 2 GB).

| Rig | Example models | Key checks before buying | Indicative price |
|---|---|---|---:|
| R1 | HP 250 G5, Dell Inspiron 15 3567, Lenovo IdeaPad 310-15ISK in their i3-6006U configurations | i3-6006U (2C/4T 2.0 GHz, no turbo), HD 520, SO-DIMM DDR4 with no soldered RAM, 2.5" SATA bay | 90–150 |
| R2 | Lenovo IdeaPad 330-15ARR, Acer Aspire 3 A315-41, HP 15-db0 series in Ryzen 3 2200U configurations | Ryzen 3 2200U, Vega 3; many units solder 4 GB on the board, so check the service manual; BIOS UMA frame-buffer setting available | 120–200 |
| R3 | Lenovo ThinkPad T480, Dell Latitude 5490, HP EliteBook 840 G5 with i5-8250U or i5-8350U | UHD 620, SO-DIMM, SATA or NVMe SSD | 150–250 |
| R4 | Dell Latitude E5440 or E7440 with i5-4300U | HD 4400, two SO-DIMM slots, no soldered RAM | 60–120 |
| R5 | Steam Deck (LCD 256 GB or OLED 512 GB) | Current SteamOS | 400–550 |
| R6 | Ryzen 5 7600-class CPU, 16 GB DDR5, RTX 4060-class or RX 7600-class GPU, 1080p 240 Hz monitor | 240 Hz panel for high-refresh tests | 1,000–1,300 |
| R6 add-on | Used GeForce GTX 1050 Ti and Radeon RX 570 | The §3.1 competitive-tier floor, swapped into R6 for certification | 50–90 each |

**Parts and infrastructure**

| Item | Quantity | Indicative price |
|---|---:|---:|
| 2 GB DDR4-2133 SO-DIMM (R1, R2) | 3 (one spare) | 5–10 each |
| 2 GB DDR3L-1600 SO-DIMM (R4) | 2 | 5 each |
| 4 GB DDR4-2400 SO-DIMM (R3) | 1 | 10 |
| 500 GB 5,400 rpm 2.5" HDD (R1; R2 if it has a bay) | 2 | 20 each |
| 8-port gigabit switch, cables | 1 | 30 |
| Smart power strip with per-outlet control (remote power-cycling) | 1 | 40 |
| Laptop stands (lid open, airflow) | 4 | 15 each |
| USB 3 drives for offline builds and logs | 4 | 10 each |
| Lab controller (small Linux PC, or R6 doubles as it) | 1 | 0–300 |

Estimated total: **about US$2,200–3,300**, dominated by R6 and R5.

## 3. Operating system and driver setup

Every rig gets a written **rig sheet** (`lab/rigs/R<n>.md` in the lab share)
with its serial number, BIOS version and settings, OS build, driver versions,
memory configuration, storage and any deviation from this section. A rig sheet
change is announced to the performance channel; results before and after are
never compared without noting it.

### Windows rigs (R1, R2, R4, R6)

* Windows 10 22H2 (R1, R2, R4) or Windows 11 (R6), clean install, all updates
  as of the lab's baseline date, then **Windows Update paused** during
  measurement sessions. Defender stays on (users have it on).
* Graphics drivers: install **both** the OEM driver and the newest vendor driver
  that still supports the GPU, and record which one is active. HD 520 is on
  Intel's legacy driver branch for 6th–10th generation graphics; HD 4400's final
  Windows 10 driver is the 15.40 series; Vega 3 (Ryzen 2000 mobile) is on AMD's
  legacy branch. The default lab configuration is the newest vendor driver; the
  OEM driver is re-tested once per milestone.
* Power: on AC, lid open, default power mode ("Balanced" / "Recommended"),
  battery saver off. No manufacturer "turbo" utilities.
* Background: no other applications; Xbox Game Bar background recording off
  (it is off by default on most installs but costs GPU time when on). From
  Phase 4, also measure with the Steam client running, because real users have it.
* R2 BIOS: set the UMA frame buffer to its smallest option (often 256 or 512 MB)
  and record it; on a 2 GB system this reservation comes straight out of system
  memory.

### Linux rigs (R3, R5, R4's live USB)

* R3 dual boots Debian 12 (Mesa 22.3, glibc 2.36: the minimum Linux spec of
  §3.1) and Ubuntu 24.04 LTS (current Mesa). Record `uname -r` and
  `glxinfo -B`.
* X11 session with the compositor disabled for measurements (or a Wayland
  session, recorded as such); CPU governor left at the distribution default.
* R5: SteamOS stable, desktop mode, default TDP. Runs at the native 1280×800
  and at 1280×720 for comparison with the other rigs.

## 4. Memory truncation

Use truncation only for rigs that cannot be fitted with physical 2 GB, and
always label truncated results as such.

**Windows**

```bat
:: Limit Windows to the first 2 GiB of physical address space (value in bytes).
bcdedit /set {current} truncatememory 0x80000000
:: Alternative: remove a fixed amount (in MB) from the total, e.g. 8 GB -> 2 GB.
bcdedit /set {current} removememory 6144
:: Undo
bcdedit /deletevalue {current} truncatememory
bcdedit /deletevalue {current} removememory
```

Reboot, then confirm in Task Manager (Performance → Memory: "Hardware reserved"
and the usable total) and with `systeminfo`. `truncatememory` cuts at a physical
address, so memory-mapped I/O holes make the usable total slightly less than
2 GB; that is acceptable and must be recorded. The msconfig "Maximum memory"
box is the same setting.

**Linux**

```sh
# /etc/default/grub: append mem=2G to the kernel command line, then
sudo update-grub && sudo reboot
free -m             # confirm the total
# Undo: remove mem=2G and run update-grub again.
```

`mem=2G` also limits by physical address. A cgroup limit
(`systemd-run --scope -p MemoryMax=...`) is **not** a substitute: it does not
limit the page cache, the GPU driver or the rest of the system.

On both systems, the integrated GPU's reserved and dynamically allocated memory
comes out of the same 2 GB, which is the point of the exercise.

## 5. Measurement protocol

### 5.1 Inputs

1. **Build:** the CI artifact of the commit under test, Release configuration
   with Tracy off (`GRIM_TRACY=OFF`). Never a local developer build. Record the
   commit SHA.
2. **Content:** built by `tools/build_content.py` from the same commit into a
   `base/` directory (or the CI content artifact). Record the content hash (the
   pack manifest checksum once packs exist).
3. **Demo:** a reference demo recorded once per milestone and stored with its
   hash: Spike A uses a fly-through of the gray-box map; Phase 1 uses a
   bunny-hop run through the lit gray-box map.

### 5.2 Running

```sh
spellstrike -basedir <base> -width 1280 -height 720 +r_preset low \
            +timedemo <demo> -timedemo_out results.json
```

`timedemo` plays the demo back as fast as possible and the client writes
`results.json`:

| Field | Meaning |
|---|---|
| `frames` | Frames rendered |
| `seconds` | Wall-clock time for the playback |
| `avg_fps` | `frames / seconds` |
| `median_ms` | Median frame time |
| `p1_low_fps` | The "1% low": frame rate equivalent of the slowest 1% of frames (exact definition from the client's timedemo implementation, recorded with the results) |
| `peak_mem_mb` | Peak of the engine's tracked memory (all tags, including estimated GPU memory) |
| `rss_peak_mb` | Peak process memory reported by the OS (Windows peak working set, Linux `VmHWM`) |
| `renderer` | Backend and GPU/driver string |

Procedure for every rig and demo:

1. Reboot; log in; wait 5 minutes idle so post-boot tasks settle.
2. Check the rig is on AC, cool (CPU under 60 °C at idle) and has nothing else open.
3. Run once and **discard** the result (driver shader caches, file cache).
4. Run **three times**, 60 s apart, writing `results_1.json` … `results_3.json`.
5. Take the **median of each metric** across the three runs.
6. If any metric differs by more than 5% between runs, find out why (thermal
   throttling, background task), fix it and redo all three.
7. On Windows, also record the process's GPU shared memory (Performance
   Monitor counter `GPU Process Memory(*)\Shared Usage`) at the end of a run;
   integrated GPUs allocate from system RAM that `rss_peak_mb` may not show.
8. Store the three JSON files, the median summary, the rig sheet revision and
   `r_speeds` / `mem_report` output of one run in the results archive under
   `<milestone>/<rig>/<date>/`.

From Phase 1 the lab controller runs this protocol nightly on the latest green
CI build (§18.3): a regression over 5% in the median `avg_fps` or `p1_low_fps`,
or any memory category over budget, fails the nightly run and alerts the owning
team.

## 6. Gate criteria and how each is measured

| Gate | Criterion (§19.1) | Measurement | Pass condition |
|---|---|---|---|
| Phase 0 | Spike A at ≥ 200 FPS on the HD 520 rig | Spike A demo on **R1**, protocol 5.2, default backend (D3D11) | Median `avg_fps` ≥ 200 |
| Phase 0 | … with < 250 MB RAM | Same runs | Median `peak_mem_mb` < 250 **and** median `rss_peak_mb` < 250; GPU shared usage recorded |
| Phase 0 | Movement feel panel approves Spike B | Blind A/B sessions: at least 5 experienced GoldSrc/Quake players compare Spike B with the reference feel ([movement-metrics.md](movement-metrics.md)); 1–5 rating per question (ground feel, air control, jump, crouch-jump, stops) | Average ≥ 4 and no question averaging below 3 |
| Phase 0 | Spike C stable at 100 ms / 2% loss | 10 headless clients plus a server, `net_fakelag 50` on both ends (100 ms round trip), `net_fakeloss 2`, 30 minutes | No crash, no disconnect, no stuck client; server tick average ≤ 2 ms; prediction errors logged and reviewed |
| Phase 0 | All ADRs signed | [ADR index](../adr/README.md) | Every ADR "Accepted" with its deciders listed |
| Phase 1 | Bunny-hop through a lit gray-box map at ≥ 100 FPS at 720p on the minimum-spec rigs | Bunny-hop demo on **R1 and R2**, protocol 5.2 | Median `avg_fps` ≥ 100 on both (`p1_low_fps` reported; ≥ 60 expected) |
| Phase 1 | … < 300 MB RAM | Same runs | Median `peak_mem_mb` and `rss_peak_mb` < 300 on both |
| Phase 1 | Golden tests green on all compilers | CI matrix (Windows MSVC, Linux GCC 13, Linux Clang 18, sanitizers) | All green on the gate commit |
| Phase 3 (preview) | Min spec 60 FPS, 1% lows ≥ 45, < 480 MB | Sunder demo with 10 players on R1, R2 | Median `avg_fps` ≥ 60, `p1_low_fps` ≥ 45, memory < 480 |

R3–R6 are measured at every gate for information (and R4 against the stretch
target), but only R1 and R2 decide the minimum-spec gates.

### 6.1 Memory in CI: informational and gate

`tools/ci/mem_check.py` (PREALPHA_PLAN §7) runs the client's benchmark with a
full match (ten players: the client and nine bots, every roster model loaded)
on every shipped map under Xvfb and Mesa llvmpipe in the nightly CI job and in
`dev.py benchmark`. Unlike frame times, memory does not depend on the machine's
speed, so this check **gates** off the lab: peak RSS ≤ 640 MB (the §3.3 hard
ceiling), tracked memory ≤ 480 MB (the typical match target) and each §3.3
category within its budget. Two differences from a lab rig remain, so the lab's
numbers still decide the Phase 3 gate above:

* llvmpipe's frame buffers, depth buffer and texture copies are ordinary
  process memory, so CI's peak RSS is higher than a rig's working set
  (184-189 MB on the dev VM for `ashford_keep`, of which about 70 MB tracked);
* an integrated GPU's shared memory (step 7 of §5.2) has no CI equivalent; the
  engine's estimate of GPU memory (the `render.*` tags) is what CI checks.

| §3.3 category | Budget | Engine memory tags |
|---|---:|---|
| Engine core | 32 MB | `core`, `console` |
| Map data | 64 MB | `map` (a listen server and its client each hold the map) |
| World textures (the sky included) | 64 MB | `render.textures` |
| Lightmaps | 32 MB | `render.lightmaps` |
| Characters, viewmodels, props | 64 MB | `models` |
| Effects | 24 MB | `effects` |
| Audio | 64 MB | `audio.sfx`, `audio.stream` |
| UI and fonts | 16 MB | `ui` |
| Network, demo | 8 MB | `network`, `demo` |
| Render buffers (from "driver and miscellaneous") | 32 MB | `render.buffers` |
| Game definitions and state (from the headroom) | 16 MB | `game` |
| not checked | | `temp` (load buffers, drained), `tools` |

The table lives once in the tool (`CATEGORIES`); a tag it does not know is a
warning.

## 7. Results templates

### Phase 0 gate: Spike A

| Rig | Date | Build SHA | Content hash | Renderer and driver | Run 1 avg FPS | Run 2 | Run 3 | **Median avg FPS** | Median ms | Median 1% low | Median peak_mem MB | Median RSS MB | GPU shared MB | Pass? |
|---|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| R1 (gate) | | | | | | | | | | | | | | |
| R1, GL backend | | | | | | | | | | | | | | info |
| R2 | | | | | | | | | | | | | | info |
| R3 (Debian 12) | | | | | | | | | | | | | | info |
| R4 | | | | | | | | | | | | | | info |
| R6 | | | | | | | | | | | | | | info |

### Phase 0 gate: Spike C

| Date | Build SHA | Clients | Lag / loss / jitter | Duration | Crashes | Disconnects | Server tick avg / max (ms) | Prediction errors per client-minute | Bandwidth per client (KB/s) | Pass? |
|---|---|---:|---|---|---:|---:|---|---:|---:|---|
| | | 10 | 50+50 ms / 2% / 0 | 30 min | | | | | | |

### Phase 1 gate: First Light

| Rig | Date | Build SHA | Content hash | Renderer and driver | Run 1 avg FPS | Run 2 | Run 3 | **Median avg FPS** | Median ms | Median 1% low | Median peak_mem MB | Median RSS MB | GPU shared MB | Pass? |
|---|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| R1 (gate) | | | | | | | | | | | | | | |
| R2 (gate) | | | | | | | | | | | | | | |
| R3 Debian 12 / Ubuntu 24.04 | | | | | | | | | | | | | | info |
| R4 (Classic, 1024×768) | | | | | | | | | | | | | | info |
| R5 | | | | | | | | | | | | | | info |
| R6 (High, 1920×1080) | | | | | | | | | | | | | | info |

### Environment record (one per rig per session)

```json
{
  "rig": "R1",
  "rig_sheet_revision": "",
  "os": "", "os_build": "",
  "gpu_driver": "", "bios": "",
  "memory": "2 GB physical, single channel", "uma_reserved_mb": 0,
  "storage": "5400 rpm HDD",
  "power_mode": "Balanced, AC",
  "ambient_c": 0,
  "build_sha": "", "content_hash": "", "demo": "", "demo_hash": ""
}
```

## 8. Lab rules

* The lab rigs are never used for development, browsing or anything else.
* Nothing is installed on a rig without updating its rig sheet.
* A rig that crashes or misbehaves is re-imaged from its baseline, not patched.
* Results are compared only between runs with the same rig sheet revision,
  driver and demo, unless the comparison is the point of the experiment.
