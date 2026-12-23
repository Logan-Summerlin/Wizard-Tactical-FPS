# engine/audio — device, mixer, 3D sound, occlusion, streaming (v1)

`engine/audio` (target `grim_audio`, client only) plays sound effects, music
and ambience. It implements [PROJECT_PLAN §12](../PROJECT_PLAN.md#12-audio)
and [ADR-0009](../adr/ADR-0009-miniaudio-mixer.md): miniaudio provides the
device and the decoders; the mixer, the spatialiser, voice stealing and
streaming are ours. It links `grim_core`, `grim_fs` and, privately,
`tp_miniaudio` (0.11.26 with stb_vorbis). The dedicated server never links it.

| File | Contents |
|---|---|
| `engine/audio/audio.h` | public API: init/update/shutdown, sounds, definitions, playback, streams, stats, cvars |
| `engine/audio/audio_spatial.h` | `SoundClass`, `AudioListener`, distance curve, panning, rear cue, steal keys (header-only, shared by both threads) |
| `engine/audio/spsc_queue.h` | `SpscQueue<T, N>`: bounded lock-free single-producer single-consumer FIFO |
| `engine/audio/audio_internal.h` | commands, stream rings, `Mixer`, main-thread state (module-private; tests may include it) |
| `engine/audio/audio_ma.h` | private bridge to `miniaudio.h` (allocation callbacks); `.cpp` files only |
| `audio.cpp` | init, device, voice allocation and stealing, playback API, `audio_update`, offline mixing, console |
| `audio_mixer.cpp` | the mixer (audio thread) |
| `audio_sound.cpp` | decoding, the sound cache, `sounds.gdf` |
| `audio_stream.cpp` | music/ambience producers |

## 1. Quick start

```cpp
#include "engine/audio/audio.h"

grim::AudioConfig config;                          // 48 kHz stereo, snd_voices voices
config.null_device = grim::cmdline_has("-nosound");
config.null_device_realtime = true;                // headless game: voices still end on time
grim::audio_init(config);                          // never fails hard (falls back to a null device)
grim::sound_defs_load("sounds/sounds.gdf");        // parse + precache every definition
grim::audio_set_occlusion_fn(&trace_occlusion, &world);

// load time
grim::SoundDefId step = grim::sound_def_find("player/footstep_stone1");
// gameplay
grim::PlayParams p = grim::PlayParams::at(player_origin);
p.entity = player_entity; p.channel = 1;           // replaces this entity's previous channel-1 sound
grim::VoiceHandle h = grim::sound_play(step, p);
grim::sound_play(grim::sound_def_find("ui/hitmarker"));         // 2D
grim::music_play("music/menu.ogg", /*loop=*/true);

// every frame, after the camera is final
grim::audio_update(grim::audio_listener_from_angles(view_origin, view_angles));
grim::audio_set_focused(window_has_focus);

grim::audio_shutdown();
```

Every function is **main-thread only**. Handles (`SoundId`, `SoundDefId`,
`VoiceHandle`) are small values; an invalid handle is ignored everywhere.

## 2. Threads and data flow

```text
 main thread                                         audio thread (miniaudio callback)
 ───────────                                         ─────────────────────────────────
 sound_play / stop / set_*  ──► VoiceRecord table     Mixer::render(out, frames)
   (allocates the voice slot,    (main-thread view)     1. pop commands (≤ 2048)
    steals, builds a Command)                           2. per 64-frame block:
            │                                              voices → sfx bus
            ▼                                              tails  → sfx bus
   SpscQueue<Command, 1024>  ─────────────────────────►   music ring → music bus
            ▲                                              ambience ring → sfx bus
 audio_update: listener, bus                               buses × volumes → limiter → out
   volumes, occlusion (15 Hz),                          3. publish: finished generation and
   retries, stream refills   ◄──── atomics ───────────     effective gain per slot, stats
                                                        
 music/ambience decoders ──► StreamRing (stereo f32, 32768 frames) ──► mixer
```

* **Commands** (`Play`, `Stop`, `Params`, `Listener`, `Globals`, `StopAll`,
  `StreamStart/Stop/Volume`, `Fence`) are fixed-size PODs copied into the
  queue. The producer publishes with a release store, the consumer acquires.
* **Published state:** per voice slot an `atomic<u32>` "finished generation"
  and an `atomic<f32>` effective gain; per stream the ring's read position;
  mixer statistics. The main thread never reads mixer internals.
* **The callback never locks, logs or allocates.** Its work is bounded: at
  most 2048 commands, `voices + 16 tails` voices and 2 streams per block.
* **Sync points** (`sound_unload_all`, `snd_restart`, shutdown): unloading
  posts an immediate `StopAll` and a `Fence` and waits (≤ 0.5 s) until the
  mixer acknowledges it, so no voice still points into freed PCM. If the
  device does not answer it is closed and the null device takes over.
  Restart and shutdown close the device first (`ma_device_uninit` joins the
  audio thread), after which the main thread owns the mixer.

### Devices

`audio_init` opens a miniaudio playback device: **f32, stereo, 48 kHz**,
period `snd_period_ms` (10 ms) × `periods` (2), low-latency profile,
`noPreSilencedOutputBuffer` and `noClip` (the mixer writes every frame and
limits itself). miniaudio converts to the hardware format. All enabled
backends are tried in miniaudio's priority order **except its silent `null`
backend**: when no device opens, audio logs one warning and continues on our
own null device (`audio_has_device() == false`). It never fails hard.

| Mode | How | Who advances the mixer |
|---|---|---|
| device | default | the miniaudio callback thread |
| null, realtime | `null_device + null_device_realtime`, or a failed device | `audio_update`: commands applied, voices/streams advanced by wall time **without mixing** (cheap); one-shots end on time |
| null, offline | `null_device` (tests, tools) | only `audio_mix_offline(out, frames)`, synchronously on the calling thread: exactly the device mixer, deterministic |
| null backend | `use_null_backend` (tests only) | miniaudio's null backend thread: exercises the real threaded path without hardware |

A watchdog in `audio_update` restarts a device that miniaudio reports as
stopped and warns if callbacks stop arriving for 2 s.

## 3. Sounds

`sound_load(path)` reads the whole file through the VFS (`fs_read`), decodes
it with `ma_decoder_init_memory` (WAV incl. IMA-ADPCM, FLAC, MP3, Ogg Vorbis)
as f32 at the device rate — miniaudio's linear resampler with a 4th-order
low-pass handles 44.1/22.05 kHz content — keeps mono or stereo (more channels
are downmixed to stereo), converts to **16-bit PCM** and stores it in one
right-sized `MemTag::AudioSfx` block. The f32→s16 step uses the exact inverse
of miniaudio's s16→f32 scale, so 16-bit sources at 48 kHz round-trip
bit-exactly.

* Cached by normalised virtual path (case-insensitive); `sound_try_load`
  returns the error, `sound_load` logs it and returns an invalid id.
* Budget-aware: a load that would push `audio.sfx` over its budget (48 MB) is
  refused with `LimitExceeded` instead of eating the 2 GB machine's headroom.
* Limits: 4096 sounds, 10 minutes per sound, ≤ 32 source channels, sample
  rates 1 kHz–768 kHz; anything else is `Corrupt`/`Unsupported`. Decoder
  internals allocate through the tracked heap (`MemTag::Temp`).
* `sound_load_memory(name, data, size)` decodes a buffer (tests, tools).
* `sound_unload_all()` synchronises with the mixer and frees every PCM block;
  definitions stay and `sound_defs_precache()` reloads them.

### Definitions (`sounds.gdf`)

```text
sound "player/footstep_stone1"  { file "sounds/player/footstep_stone1.wav"  volume 0.90
                                  loop false  audible 1100  class footstep  priority 8 }
```

| Key | Meaning | Default / validation |
|---|---|---|
| name (value of `sound`) | lookup key, case-insensitive, ≤ 63 chars | required |
| `file` | virtual path | required (definition skipped otherwise) |
| `volume` | linear gain | 1, clamped 0..4 |
| `loop` | loops the whole file | false |
| `audible` | audible radius in units; **0 = 2D/local** | 1000, clamped 0..1e6 |
| `class` | `footstep spell world ambient ui voice objective` | world (unknown → warning) |
| `priority` | 0..10, higher = more important | 5 (clamped with a warning) |

`sound_defs_load(path, precache = true)` parses with core's GDF parser,
warns about unknown statements/keys, replaces earlier definitions of the same
name (also across files) and, by default, loads every definition's file now.
**`sound_play` never loads files**: a definition whose sound is missing plays
nothing (warned once).

### Character voice lines (`class voice`)

The ten roster characters speak sixteen lines each (PREALPHA_PLAN §5). The
script — ids, sound names, captions, and when the client plays each line —
is `content/defs/voices.gdf`; its header is the client's specification. The
sounds are `sounds/voice/<character>/<id>.wav` in `sounds.gdf`:

| | Lines | Pain (`hurt`, `death`) |
|---|---|---|
| class | `voice` (steal rank 2: above spells, footsteps and world, below ui and objective) | `voice` |
| audible | 1400 units (the curve's voice class: full level to 64 u, `k` 1.5) | 1200 (as `player/hurt`) |
| priority | 7 for the callouts `plant`, `seal`, `utility`, `spotted`, `low_health`, `last_alive`; 6 otherwise | 7 |
| format | 22050 Hz mono 16-bit, 0.3–2.0 s | same |

The client plays a player's lines on one entity channel, so a new line
replaces her previous one instead of stacking. **The files are synthesised
placeholders** (a formant "babble" voice per character, with the caption's
length, rhythm and intonation; tools/content_gen/README.md "Voices"); a
recording replaces a file under the same name and nothing else changes.

Memory: precaching every definition decodes the whole set at the device
rate. At 48 kHz the 160 voice lines take ≈ 15 MiB of `audio.sfx` and all
308 shipped sounds ≈ 31 MiB of the 48 MB budget; a client that precaches
voice lines only for the characters in the match saves most of the 15.

**How the client plays them** (`game/client/cl_voice.h`,
[client.md](client.md) section 4.5): the speaker's line goes to
`sound_play` with `entity` = her entity number and a fixed voice `channel`,
so the mixer replaces her running line (one line per speaker); positional at
her origin for others, 2D (`PlayParams::ui`) for the own player and, at half
volume, for a team-mate the client does not see. `PlayParams::volume` is
the client's `snd_voicevolume` (0..1, archived), under the sfx bus. The
caption's duration comes from the decoded length (`sound_info(...).frames`
at the device rate). The client precaches no voice set separately: every
roster character can appear in a 5v5, so all ten stay in the precache of
`sounds.gdf` (measured with `tools/ci/mem_check.py` on `ashford_keep`, ten
players: `audio.sfx` 31.0 MB).

## 4. Voices and stealing

The pool has `snd_voices` voices (16..64, default 48; the Low preset sets 32;
applied by `audio_init`/`snd_restart`; `AudioConfig::voices` overrides it).
Slots are allocated **on the main thread**, so a `VoiceHandle`
(`generation << 8 | slot + 1`) is valid immediately and a stale handle never
controls the voice that reused its slot.

`PlayParams` (all optional): `position` + `positional` (`PlayParams::at(pos)`),
`volume` (× definition volume, 0..16), `pitch` (0.05..8), `radius` (< 0:
definition, 0: 2D), `loop` (or the definition's), `priority` (< 0:
definition), `sound_class` (`Count`: definition), `entity` + `channel`.
`sound_set_position` (positional voices only), `sound_set_volume` (same scale
as `PlayParams::volume`; the definition volume keeps applying) and
`sound_set_pitch` change a playing voice; `sound_is_playing` and
`sound_effective_gain` read the mixer's published state.

Allocation order for a new sound:

1. **Entity channel:** with `entity != 0 && channel != 0`, the voice playing
   on the same pair is replaced (Quake semantics; `channel 0` never replaces).
   `sound_stop_entity(entity)` stops all of an entity's voices.
2. A free slot.
3. **Steal**: among voices the new sound may replace, the lowest
   **steal key** (`class rank × 16 + priority`), then the **quietest**
   estimated gain (volume × distance × occlusion, computed on the main thread
   with the same functions the mixer uses), then the **oldest** start.
   Class ranks: `objective (4) > ui (3) > voice (2) > spell = footstep (1) > world/ambient (0)`.
   * Objective voices are **never stolen**.
   * A voice with a higher key than the new sound is never stolen; if the best
     candidate has the same key but is louder than the new sound, the new
     sound is dropped instead.
   * An inaudible one-shot (beyond its radius) never steals.
   Dropped requests return an invalid handle and count in `snd_stats`.

The mixer moves a replaced or stopped voice into one of **16 fade-out tails**
(10 ms ramp), so steals and stops are click-free; if all tails are busy the
most faded one is cut (`tail_overflows`). Voices start with a one-block
(1.3 ms) ramp.

## 5. Mixing and spatialisation

The mixer renders in **64-frame blocks**. Per block and voice it evaluates
targets, then ramps the channel gains linearly across the block (no zipper
noise), so parameter updates from the main thread (60–240 Hz) are smooth.

| Stage | Model |
|---|---|
| resampling / pitch | 32.32 fixed-point cursor, linear interpolation; loops wrap to frame 0 (the interpolation reads across the seam) |
| distance | `g = (1 − x²)² / (1 + k·x)`, `x = (d − min) / (radius − min)`: 1 inside the class's near distance, **exactly 0 at the radius**, monotonic, zero slope at the radius. Per class `(min, k)`: world (64, 2), footstep (64, 2), spell (128, 1), voice (64, 1.5), ui (64, 1), objective (256, 0.5) |
| panning | equal-power: `L = cos θ, R = sin θ, θ = (pan + 1)·π/4`, `pan = dot(dir, listener.right)`; collapses to the centre inside 48 units. Centred mono = 0.707 per channel (2D mono voices use the same gain, so UI and "in front of you" match) |
| front/back cue | `behind = max(0, −dot(dir, forward))` blends a one-pole low-pass toward 4 kHz (cheap head shadow); slewed over 50 ms |
| occlusion | 0..1 from the game's callback: gain → −6.02 dB and two cascaded one-poles closing toward **1.5 kHz** (−3 dB point of the pair); slewed over **100 ms**. The first query runs inside `sound_play`, so a sound that starts behind a wall is muffled from its first sample |
| virtual voices | a voice whose gain is < 1e-5 for a whole block only advances its cursor |
| buses | voices + ambience → sfx bus (`snd_sfxvolume`); music → music bus (`snd_musicvolume`); both → master (`volume`, 0 while unfocused with `snd_mute_unfocused`); 20 ms ramps |
| output | peak limiter (−1 dBFS threshold, 1 ms attack, 200 ms release) + tanh soft clip above the threshold; signals below −1 dBFS pass bit-exactly |

Stereo sources play as-is in 2D and are downmixed to mono when positional.
Velocity in `AudioListener` is reserved (no Doppler in v1); elevation is only
conveyed through distance and the rear filter (HRTF is a later option, ADR-0009).

### Occlusion hook

```cpp
float trace_occlusion(grim::Vec3 listener, grim::Vec3 source, void* user) {
    // 1-3 BSP traces (e.g. direct + two offset rays): fraction blocked, 0..1
}
grim::audio_set_occlusion_fn(&trace_occlusion, &world);
```

`audio_update` queries every active positional voice that is inside its
audible radius at **15 Hz** (`audio_request_occlusion_update()` forces the
next update, e.g. after a teleport); `snd_occlusion 0` disables the queries.
Results are clamped to 0..1 (NaN → 0). The callback runs on the main thread.

## 6. Streams (music, ambience)

One music stream and one ambience stream. `music_play(path, loop)` reads the
compressed file into `MemTag::AudioStream` and opens a decoder on it (stereo
f32 at the device rate). `audio_update` — and `audio_mix_offline` between its
1024-frame chunks — decodes into the stream's **ring buffer** (32768 frames,
kept half full ≈ 0.34 s, covering main-thread hitches); the mixer consumes it.

* **Looping** seeks the decoder to frame 0 and keeps writing, so the seam is
  sample-continuous (tested sample-exact for 48 kHz WAV).
* **Switching** tracks: the new track is written behind the old one's
  buffered data (the free half of the ring); the mixer fades the old track out
  (10 ms), jumps to the new track's start and fades it in (5 ms). No gap, no
  click, no underrun.
* `music_stop(fade)` (default 0.25 s), `music_set_volume` (0..4),
  `music_is_playing` (false once a non-looping track has been played out).
  `ambience_*` is identical on the sfx bus.
* Decoding runs on the main thread (≈ 800 frames per 60 Hz frame; Vorbis
  costs a few µs per frame). Moving it to a job is a later option.

## 7. Console and cvars

| Name | Kind | Meaning |
|---|---|---|
| `play <def \| file>` | command | plays a definition or a file in 2D (tries `x`, `sounds/x`, `+ .wav`) |
| `stopsound` | command | stops every sound effect voice (fade) |
| `music <file> [noloop]`, `music stop` | command | music stream |
| `snd_list` | command | loaded sounds: duration, channels, source rate, bytes; totals vs. the `audio.sfx` budget |
| `snd_stats` | command | active voices (main/mixer/audible), plays, steals, drops, queue-full, tail overflows, stream underruns, mixer CPU time per callback (last/avg/max) |
| `snd_restart` | command | re-opens the device with `snd_voices` / `snd_period_ms`; keeps sounds, definitions and streams; voices stop |
| `volume` | cvar 0..1 | master (ARCHIVE, 0.8) |
| `snd_sfxvolume` | cvar 0..1 | effects + ambience (ARCHIVE, 1) |
| `snd_musicvolume` | cvar 0..1 | music (ARCHIVE, 0.6) |
| `snd_mute_unfocused` | cvar 0/1 | mute while unfocused (ARCHIVE, 1) |
| `snd_voices` | cvar 16..64 | voice pool (ARCHIVE, 48; Low preset 32) |
| `snd_period_ms` | cvar 2..50 | device period (ARCHIVE, 10) |
| `snd_occlusion` | cvar 0/1 | occlusion queries (ARCHIVE, 1) |

## 8. Robustness

* **Queue overflow** (1024 commands): `sound_play` returns an invalid handle
  (counted as dropped); stops, `StopAll`, parameter changes, the listener,
  bus volumes and stream commands are remembered and **retried by the next
  `audio_update`**, so nothing is lost permanently. A warning is logged at
  most every 5 s.
* Non-finite positions, volumes and pitches are refused or sanitised; a
  degenerate listener basis is re-normalised; positions outside the world
  simply attenuate to zero.
* Decoders see untrusted bytes: every size is bounded, corrupt files fail
  with an error (fuzzed in the tests), and nothing reads past a buffer.
* Memory: PCM in `audio.sfx`; mixer, rings, decoders, device and compressed
  stream files in `audio.stream` (≈ 0.65 MB fixed + the files). The
  per-frame API (`sound_play`, `sound_set_*`, `audio_update`, streaming
  refills, mixing) performs **no heap allocation** (tested with
  `mem_frame_alloc_count`).

## 9. Budgets and measurements

| Item | Budget | Measured (dev box, GCC RelWithDebInfo) |
|---|---|---|
| mixer CPU | ~1 ms per callback on the HD 520 rig (ADR-0009) | 48 positional, filtered, occluded voices: 12 ms per second of audio = **0.12 ms per 10 ms period** |
| decoded SFX | 48 MB (`audio.sfx`) | shipped `sounds.gdf` (28 sounds): ≈ 2.5 MiB (16-bit mono at 48 kHz); pre-alpha (308 sounds, 160 of them voice lines): ≈ 31 MiB |
| streams | 16 MB (`audio.stream`) | 0.5 MB rings + compressed files |
| latency | — | 10 ms period × 2 (snd_period_ms) |

The Phase 1 gate measurement on the minimum-spec rigs (Tracy) is still to be
done (hardware lab).

## 10. Tests

`tests/client/audio/` → `grim_client_tests_audio` (links `grim_audio`), all on
the deterministic offline null device unless noted:

* loading through the VFS (case-insensitive cache, bit-exact 16-bit round
  trip), 44.1 / 22.05 kHz → 48 kHz (length, pitch, level), stereo, Ogg
  Vorbis (`data/sine441_stereo.ogg`), definitions (validation, clamping,
  overrides, missing files), the shipped `content/sounds/sounds.gdf`, corrupt
  and fuzzed files;
* 2D playback sample-exact, looping (long and short loops), pitch;
* distance curve monotonic and zero beyond the radius (formula and rendered),
  equal-power panning and listener rotation, rear low-pass (HF energy),
  occlusion −6 dB ± 0.3 dB and its 100 ms smoothing without clicks;
* voice stealing by class, priority, loudness and age; objective voices never
  stolen; click-free stop, steal, start and stop-all (max sample jump);
  entity channels; bus volumes, focus mute, limiter;
* music loop seam sample-exact over 10 loops, non-looping end, Vorbis with
  resampling, click-free switches and stops without underruns, ambience bus;
* threaded `SpscQueue` ordering, queue overflow (drops and deferred stops /
  parameters), console commands, `snd_restart`, synchronised unloading,
  realtime null device, device fallback, config validation;
* the real callback thread on miniaudio's null backend (playback, streaming,
  command churn, fenced unload, restart), zero heap allocations per frame,
  and a 48-voice throughput measurement.

The suite passes with GCC and Clang, under ASan/UBSan and ThreadSanitizer.
