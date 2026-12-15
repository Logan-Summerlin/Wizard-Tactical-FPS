# ADR-0009: miniaudio with a custom mixer and spatialiser

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, audio lead (contract), gameplay engineer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §5.5, §12](../PROJECT_PLAN.md#12-audio); [core.md §2](../design/core.md#2-memory); ADR-0003, ADR-0005, ADR-0011 |

## Context

Sound is gameplay information in a tactical shooter: footsteps, cast sounds
with near and far layers, objective chants that must never be culled. The audio
system must give reliable direction and distance cues, occlusion through walls,
priority so important sounds are never stolen, and low latency, within about
1 ms of CPU on its own thread and 64 MB of memory on the minimum spec. The
dedicated server must not link any audio code. Voice chat (Opus) comes in
Phase 4. The SDL3 build has its audio subsystem disabled (ADR-0003).

## Decision

* **miniaudio** (0.11.26, public domain / MIT-0) provides the **device layer
  only** (`ma_device`: WASAPI, ALSA, PulseAudio, Core Audio) and its resampler
  and format converters. We do not use the high-level `ma_engine`.
* **Our own mixer** runs in the device callback on the audio thread:
  48 voices (32 on minimum spec), **priority classes** from `sounds.gdf`
  (`priority 0..10`, lower stolen first; objective sounds never stolen),
  per-class distance attenuation up to each sound's `audible` radius, stereo
  panning and a front/back low-pass cue. HRTF (Steam Audio) is an option for
  the High preset later.
* **Occlusion:** the main thread runs 1–3 BSP traces per audible sound at
  15 Hz (ADR-0005); occluded sounds get a 1.5 kHz low-pass and −6 dB. Phase 4
  adds portal-path estimation for footsteps.
* The main thread talks to the audio thread through a **lock-free command
  queue**; the callback never allocates or locks.
* **Data:** sound effects are 16-bit mono PCM (IMA-ADPCM optional in packs),
  44.1 kHz or 22.05 kHz, decoded at load into the `audio.sfx` budget (48 MB);
  music and ambience are Ogg Vorbis (stb_vorbis) streamed into `audio.stream`
  (16 MB). Sound definitions are GDF (`content/sounds/sounds.gdf`).
* Server-side, sounds exist only as events with an audible radius, used for
  relevancy (ADR-0007); `game/server` never links `engine/audio`.

## Consequences

### Positive

* Full control of voice stealing, priorities and gameplay cues, which a
  general-purpose engine does not guarantee.
* No allocations or locks on the audio thread; predictable CPU cost.
* One small, permissively licensed dependency on every platform.

### Negative

* We write and maintain the mixer, spatialiser and streaming (estimated
  3–4 engineer-weeks for v1 in Phase 1, more for portal paths in Phase 4).
* Without HRTF, elevation cues are weak; vertical sound direction relies on
  level design and the front/back filter.

## Alternatives considered

| Option | Why not |
|---|---|
| miniaudio's high-level `ma_engine` | Less control over voice stealing and priority classes, and internal allocation patterns we would have to audit. |
| SDL3 audio streams | Device output only, no decoders or resampling helpers beyond basic conversion; we would still write the mixer. Disabled to keep the SDL build small. |
| OpenAL Soft | LGPL complicates static linking and distribution. |
| FMOD or Wwise | Licence cost and terms, a larger runtime, and authoring tools the small audio team does not need. |
| Steam Audio for everything | Heavier CPU; kept as an optional HRTF layer only. |

## Phase 0 evidence and validation

* miniaudio 0.11.26 is pinned (vendored until ADR-0015, now from vcpkg); the
  SDL3 build disables `SDL_AUDIO` (`third_party/vcpkg/ports/sdl3`).
* `content/sounds/sounds.gdf` defines each sound's class, priority and
  audible distance (footsteps 1,100 u, casts 2,400–3,000 u), the data the
  mixer and the server's audibility culling both read.
* Phase 1 gate (audio v1): mixer and 3D sound running on the minimum-spec rigs
  within the ~1 ms audio-thread budget, measured with Tracy.

## Revisit triggers

* Audio thread above 1.5 ms per callback period on the HD 520 rig.
* Playtesters cannot locate footsteps reliably (vertical or around corners)
  after the Phase 4 portal-path work.
* Voice chat needs a capture path that miniaudio cannot provide on a platform.

## References

* PROJECT_PLAN §12 (audio), §3.3 (memory budget), §5.5 (threading).
