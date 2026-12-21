"""Placeholder voice lines: a formant "babble" synthesiser driven by the
voice script content/defs/voices.gdf (PREALPHA_PLAN §5, "Voices").

The script is the single source of truth for the text: this module reads
it, and sounds.py turns every line into a SoundSpec
(content/sounds/voice/<character>/<id>.wav, 22050 Hz). The placeholder
says nothing; it has the length, rhythm, pitch contour and energy the
caption would have, in one recognisable timbre per character, until a
recording replaces the file under the same name.

How a line is made
------------------
1. Text -> plan. The caption is split into words and punctuation, the words
   into syllables (onset consonants + vowel letters + the word's final
   consonants). Each syllable gets a length (the character's syllable rate;
   stressed x1.2, unstressed x0.85, phrase-final x1.4), consonant segments
   (stops: closure + burst; fricatives: shaped noise; nasals and glides:
   voiced with their own formants) and a vowel chosen from its letters
   (single vowels and diphthongs). Commas, full stops and ellipses insert
   pauses. Pitch keyframes: a stress accent per stressed syllable, a
   declination over each phrase, a rise at "?", a fall at "." and "!",
   a continuation rise at ",".
2. Plan -> sound. A band-limited sawtooth (the glottal source) follows the
   pitch track with vibrato, jitter and shimmer; "rough" voices get period
   doubling (a subharmonic), "fry" voices drop and creak at phrase ends.
   Aspiration noise, gated by the glottal phase, adds breathiness. The
   source runs through four moving formant resonances (a cascade, as in
   a Klatt synthesiser) applied frame by frame as minimum-phase filters
   (dsp.ola_filter), plus a spectral tilt for brightness. Fricative and
   burst noise has its own band-shaped filter.
3. The emotion of the line id (EMOTION) shifts pitch, pitch range, speed,
   vocal effort (brighter, higher first formant), breath and the loudness
   target; "!" in the caption adds effort.

`hurt` and `death` have no text: a short pressed grunt and a longer falling
cry with the same timbre.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from functools import partial

import numpy as np

from . import common as C
from . import dsp as D
from . import gdf

VOICE_SR = 22050
SCRIPT = "defs/voices.gdf"

# The sixteen line ids, in script order (documented in voices.gdf's header).
IDS = ("round_start", "kill", "kill_streak", "hurt", "death", "low_health", "plant", "seal", "utility",
       "big_spell", "healed", "ally_down", "last_alive", "spotted", "victory", "defeat")
NONVERBAL = ("hurt", "death")

MIN_SECONDS = 0.3
MAX_SECONDS = 2.0
CAPTION_WORDS = (2, 9)

# Babble runs faster than the speech it stands for (the size budget: the
# 160 lines stay near 6 MB); the timbres' rates are relative to each other.
TEMPO = 1.7

_WIN = 256      # analysis frame (11.6 ms at 22050 Hz)
_NFFT = 1024    # room for 768 samples (35 ms) of formant ringing per frame


# ===========================================================================
# timbres and emotions
# ===========================================================================

@dataclass(frozen=True)
class Timbre:
    f0: float          # base pitch, Hz
    formant: float     # formant frequency scale (1.0 = adult female table below)
    breath: float      # aspiration, 0..1
    rate: float        # syllables per second
    swing: float       # pitch range of accents and contours (1.0 = neutral)
    vib_depth: float   # vibrato depth, semitones
    vib_hz: float      # vibrato rate
    rough: float       # period doubling + jitter, 0..1
    fry: float         # creak and pitch drop at phrase ends, 0..1
    bright: float      # spectral tilt corner scale (1.0 = 2.6 kHz)


TIMBRES = {
    # Covenant
    "cinder_witch":   Timbre(225, 1.03, 0.16, 5.6, 1.30, 0.00, 5.0, 0.04, 0.0, 1.05),  # cocky, quick, wide contours
    "grave_warlock":  Timbre(176, 0.96, 0.34, 4.2, 0.55, 0.00, 5.0, 0.06, 0.7, 0.78),  # drowsy, flat, creaky ends
    "blood_hexer":    Timbre(212, 1.00, 0.10, 4.8, 1.25, 0.22, 5.6, 0.00, 0.0, 1.10),  # haughty, crisp, a little vibrato
    "storm_oni":      Timbre(148, 0.91, 0.22, 5.2, 1.20, 0.00, 5.0, 0.38, 0.1, 0.92),  # low, rough, bouncy
    "thorn_shaman":   Timbre(190, 0.95, 0.30, 4.6, 1.55, 0.45, 4.2, 0.05, 0.0, 0.85),  # sing-song, wide slow vibrato
    # Wardens
    "star_scholar":   Timbre(248, 1.07, 0.16, 5.8, 1.15, 0.00, 5.0, 0.00, 0.0, 1.10),  # light, quick, chirpy
    "frost_oracle":   Timbre(218, 1.08, 0.50, 4.0, 0.40, 0.15, 4.5, 0.00, 0.0, 0.90),  # airy, slow, nearly flat
    "lantern_knight": Timbre(192, 0.99, 0.08, 4.9, 0.95, 0.00, 5.0, 0.03, 0.0, 1.15),  # firm, clear, steady
    "gale_dancer":    Timbre(272, 1.12, 0.20, 6.4, 1.35, 0.00, 5.0, 0.00, 0.0, 1.20),  # high, bright, fastest
    "moon_priestess": Timbre(205, 1.02, 0.30, 4.4, 0.75, 0.30, 5.0, 0.00, 0.0, 0.75),  # soft, veiled (mask), gentle
}


@dataclass(frozen=True)
class Emotion:
    semitones: float   # pitch offset
    swing: float       # pitch-range multiplier
    speed: float       # speech-rate multiplier
    effort: float      # vocal effort 0..1 (brightness, F1, less breath)
    breath: float      # extra aspiration
    target: float      # loudness target (sounds.gdf), LUFS-like


EMOTION = {
    "round_start": Emotion(1.0, 1.10, 1.00, 0.60, 0.00, -16.0),
    "kill":        Emotion(2.0, 1.20, 1.05, 0.70, 0.00, -16.0),
    "kill_streak": Emotion(3.0, 1.40, 1.10, 0.85, 0.00, -15.0),
    "hurt":        Emotion(2.0, 1.00, 1.00, 0.90, 0.10, -15.0),
    "death":       Emotion(2.5, 1.00, 1.00, 0.90, 0.10, -14.0),
    "low_health":  Emotion(-1.5, 0.70, 0.90, 0.30, 0.25, -17.0),
    "plant":       Emotion(1.0, 1.00, 1.12, 0.75, 0.00, -15.0),
    "seal":        Emotion(1.0, 1.00, 1.12, 0.75, 0.00, -15.0),
    "utility":     Emotion(2.0, 1.10, 1.10, 0.80, 0.00, -15.0),
    "big_spell":   Emotion(3.0, 1.30, 1.00, 0.95, 0.00, -14.0),
    "healed":      Emotion(0.0, 0.90, 0.90, 0.30, 0.20, -18.0),
    "ally_down":   Emotion(1.5, 1.10, 1.05, 0.70, 0.00, -16.0),
    "last_alive":  Emotion(-0.5, 0.80, 0.95, 0.50, 0.05, -16.0),
    "spotted":     Emotion(2.0, 1.10, 1.15, 0.80, 0.00, -15.0),
    "victory":     Emotion(3.0, 1.40, 1.00, 0.85, 0.00, -15.0),
    "defeat":      Emotion(-2.0, 0.70, 0.85, 0.35, 0.15, -18.0),
}

# Callouts the client must not lose: one priority step above the other lines.
CALLOUTS = ("plant", "seal", "utility", "spotted", "low_health", "last_alive")


def audible(line_id: str) -> int:
    return 1200 if line_id in NONVERBAL else 1400


def priority(line_id: str) -> int:
    return 7 if line_id in CALLOUTS or line_id in NONVERBAL else 6


# ===========================================================================
# the script
# ===========================================================================

@dataclass(frozen=True)
class Line:
    character: str
    id: str
    sound: str
    text: str


@dataclass(frozen=True)
class Voice:
    character: str
    display_name: str
    side: str
    direction: str
    lines: tuple


class ScriptError(Exception):
    pass


def _first(block, key, default=""):
    v = block.get(key)
    return v[0] if isinstance(v, list) and v else default


def load_script(path=None) -> list[Voice]:
    """Parse voices.gdf (default: the repository's content/defs/voices.gdf,
    a source file, also when generating into another content root). Raises
    ScriptError on a syntax error; the validator checks the content."""
    path = path or (C.CONTENT_DIR / SCRIPT)
    try:
        blocks = gdf.parse(path.read_text(encoding="utf-8"))
    except (OSError, gdf.ParseError) as e:
        raise ScriptError(f"{path}: {e}") from e
    voices = []
    for b in blocks:
        lines = []
        for lb in b.get_all("line"):
            if isinstance(lb, gdf.Block):
                lines.append(Line(b.name, lb.name, str(_first(lb, "sound")), str(_first(lb, "text"))))
        voices.append(Voice(b.name, str(_first(b, "display_name")), str(_first(b, "side")),
                            str(_first(b, "direction")), tuple(lines)))
    return voices


# ===========================================================================
# phonetics (deliberately rough: babble, not speech)
# ===========================================================================

# Adult female formants (Hz), Peterson & Barney style; F4 estimated.
_VOWELS = {
    "IY": (310, 2790, 3310, 4300), "IH": (430, 2480, 3070, 4200), "EH": (610, 2330, 2990, 4100),
    "AE": (860, 2050, 2850, 4100), "AA": (850, 1220, 2810, 3900), "AO": (590, 920, 2710, 3900),
    "UH": (470, 1160, 2680, 3900), "UW": (370, 950, 2670, 3900), "AH": (760, 1400, 2780, 3900),
    "ER": (500, 1640, 1960, 3900),
    # voiced consonants
    "M": (280, 1100, 2600, 3800), "N": (280, 1700, 2600, 3800), "L": (380, 1200, 2800, 3900),
    "R": (450, 1300, 1700, 3700), "W": (320, 750, 2300, 3800), "J": (300, 2300, 3000, 4000),
}
_BANDWIDTHS = np.array([75.0, 95.0, 135.0, 190.0])

_DIPHTHONGS = {"ai": ("EH", "IY"), "ay": ("EH", "IY"), "ei": ("EH", "IY"), "ey": ("EH", "IY"),
               "oi": ("AO", "IY"), "oy": ("AO", "IY"), "ou": ("AA", "UW"), "ow": ("AA", "UW"),
               "ee": ("IY",), "ea": ("IY",), "oo": ("UW",), "ie": ("AA", "IY"), "ue": ("UW",),
               "au": ("AO",), "aw": ("AO",), "you": ("UW",), "ye": ("IY",)}
_SINGLE = {"a": "AE", "e": "EH", "i": "IH", "o": "AO", "u": "AH", "y": "IY"}

# consonant -> (kind, voiced, centre Hz, width in octaves) or (kind, formant key)
_CONSONANTS = {
    "p": ("stop", 0, 900, 1.4), "t": ("stop", 0, 4200, 0.8), "k": ("stop", 0, 2200, 0.7),
    "c": ("stop", 0, 2200, 0.7), "q": ("stop", 0, 2000, 0.7),
    "b": ("stop", 1, 900, 1.4), "d": ("stop", 1, 3600, 0.9), "g": ("stop", 1, 2000, 0.8),
    "s": ("fric", 0, 6500, 0.55), "z": ("fric", 1, 6000, 0.6), "x": ("fric", 0, 6000, 0.6),
    "f": ("fric", 0, 4500, 1.6), "v": ("fric", 1, 3800, 1.6), "j": ("fric", 1, 3200, 0.6),
    "sh": ("fric", 0, 3300, 0.6), "ch": ("fric", 0, 3300, 0.6), "th": ("fric", 0, 5200, 1.8),
    "h": ("asp",), "wh": ("glide", "W"), "ph": ("fric", 0, 4500, 1.6), "ck": ("stop", 0, 2200, 0.7),
    "m": ("nasal", "M"), "n": ("nasal", "N"), "ng": ("nasal", "N"),
    "l": ("glide", "L"), "r": ("glide", "R"), "w": ("glide", "W"),
}
_DIGRAPHS = ("sh", "ch", "th", "wh", "ph", "ck", "ng")
_FUNCTION_WORDS = {"a", "the", "of", "to", "in", "on", "and", "is", "it", "you", "me", "my", "i", "we",
                   "us", "for", "as", "at", "be", "so", "no", "oh", "ah", "an", "are", "was", "this"}


def _consonants(cluster: str) -> list:
    out = []
    i = 0
    while i < len(cluster):
        two = cluster[i:i + 2]
        if two in _DIGRAPHS:
            out.append(_CONSONANTS[two])
            i += 2
            continue
        if two == "gh":          # silent ("light", "fought")
            i += 2
            continue
        c = _CONSONANTS.get(cluster[i])
        if c:
            out.append(c)
        i += 1
    return out


def _vowel(nucleus: str, coda: str) -> tuple:
    for k in sorted(_DIPHTHONGS, key=len, reverse=True):
        if nucleus.startswith(k):
            return _DIPHTHONGS[k]
    if nucleus == "i" and coda.startswith("gh"):
        return ("AA", "IY")
    if nucleus[0] in "aeiou" and coda.startswith("r"):
        return ("ER",) if nucleus[0] in "eiu" else ("AA",)
    return (_SINGLE[nucleus[0]],)


@dataclass
class Syllable:
    onset: list
    vowel: tuple
    coda: list
    stressed: bool


def syllabify(word: str) -> list[Syllable]:
    """Rough English syllables of one word (letters and apostrophes)."""
    w = word.lower().replace("'", "")
    parts = re.findall(r"[^aeiouy]*[aeiouy]+", w)
    if not parts:                                   # "mm", "hm": a hummed syllable
        onset = _consonants("h") if w.startswith("h") else []
        return [Syllable(onset, ("M",), [], True)]
    rest = w[len("".join(parts)):]
    if rest == "" and len(parts) > 1 and parts[-1].endswith("e") and len(parts[-1]) >= 2 \
            and parts[-1][-2] not in "aeiouy" and parts[-1] != "le":   # silent final e ("fire", "made")
        rest = parts[-1][:-1] + rest
        parts = parts[:-1]
    sylls = []
    for k, p in enumerate(parts):
        m = re.match(r"([^aeiouy]*)([aeiouy]+)", p)
        onset, nucleus = m.group(1), m.group(2)
        if onset == "" and nucleus[0] == "y" and len(nucleus) > 1:  # "you", "yawn"
            onset, nucleus = "y", nucleus[1:]
        is_last = k == len(parts) - 1
        coda = rest if is_last else ""
        vowel = _vowel(nucleus, coda if is_last else (parts[k + 1] if k + 1 < len(parts) else ""))
        ons = [("glide", "J")] if onset == "y" else _consonants(onset)
        stressed = (k == 0 and len(parts) > 1) or (len(parts) == 1 and w not in _FUNCTION_WORDS)
        sylls.append(Syllable(ons, vowel, _consonants(coda) if is_last else [], stressed))
    return sylls


def _tokens(text: str) -> list[tuple[str, str]]:
    """[(word, punctuation after it)]"""
    words = []
    for tok in re.findall(r"[A-Za-z']+|\.\.\.|[.,!?;:]", text):
        if tok[0].isalpha() or tok[0] == "'":
            words.append([tok, ""])
        elif words:
            words[-1][1] += tok
    return [(w, p) for w, p in words]


# ===========================================================================
# plan: timed segments and keyframes
# ===========================================================================

@dataclass
class Plan:
    duration: float = 0.0
    voiced: list = None      # (t0, t1, level)
    fric: list = None        # (t0, t1, level, centre, width, decay)
    asp: list = None         # (t0, t1, level)
    formants: list = None    # (t, (F1..F4))
    pitch: list = None       # (t, semitones)
    phrases: list = None     # (t0, t1) for declination and fry

    def __post_init__(self):
        for k in ("voiced", "fric", "asp", "formants", "pitch", "phrases"):
            if getattr(self, k) is None:
                setattr(self, k, [])


def _add_consonant(plan: Plan, c, t, scale, next_vowel, coda=False):
    """Append consonant c at time t; returns its duration."""
    kind = c[0]
    if kind == "stop":
        _, voiced, fc, width = c
        closure, burst = 0.032 * scale, 0.014 * scale
        if voiced:
            plan.voiced.append((t, t + closure, 0.12))
        plan.fric.append((t + closure, t + closure + burst, 0.55 if coda else 0.9, fc, width, 0.006))
        dur = closure + burst
        if not voiced and not coda:
            plan.asp.append((t + dur, t + dur + 0.022 * scale, 0.35))
            dur += 0.022 * scale
        return dur
    if kind == "fric":
        _, voiced, fc, width = c
        dur = (0.075 if not coda else 0.065) * scale
        level = {True: 0.18, False: 0.5}[width > 1.2]
        plan.fric.append((t, t + dur, level * (0.7 if voiced else 1.0), fc, width, 0.0))
        if voiced:
            plan.voiced.append((t, t + dur, 0.3))
        return dur
    if kind == "asp":
        dur = 0.05 * scale
        plan.asp.append((t, t + dur, 0.5))
        plan.formants.append((t + dur * 0.5, _VOWELS[next_vowel]))
        return dur
    # nasal or glide: voiced with its own formants
    dur = (0.055 if kind == "nasal" else 0.045) * scale
    plan.voiced.append((t, t + dur, 0.45 if kind == "nasal" else 0.6))
    plan.formants.append((t + dur * 0.5, _VOWELS[c[1]]))
    return dur


def plan_text(text: str, tim: Timbre, emo: Emotion, rng) -> Plan:
    words = _tokens(text)
    exclaim = "!" in text
    syl_base = 1.0 / (tim.rate * emo.speed * TEMPO)
    swing = tim.swing * emo.swing * (1.25 if exclaim else 1.0)
    plan = Plan()
    t = 0.02
    phrase_t0 = t
    for wi, (word, punct) in enumerate(words):
        sylls = syllabify(word)
        for si, s in enumerate(sylls):
            phrase_final = bool(punct) and si == len(sylls) - 1
            line_final = phrase_final and wi == len(words) - 1
            dur = syl_base * (1.15 if s.stressed else 0.85) * (1.3 if phrase_final else 1.0) * rng.uniform(0.9, 1.1)
            cscale = min(1.0, dur / 0.2) * rng.uniform(0.9, 1.1)
            for c in s.onset:
                t += _add_consonant(plan, c, t, cscale, s.vowel[0])
            vdur = max(0.045, dur - sum(0.06 * cscale for _ in s.onset))
            level = 1.0 if s.stressed else 0.78
            plan.voiced.append((t, t + vdur, level))
            if len(s.vowel) == 1:
                plan.formants += [(t + vdur * 0.25, _VOWELS[s.vowel[0]]), (t + vdur * 0.75, _VOWELS[s.vowel[0]])]
            else:
                plan.formants += [(t + vdur * 0.3, _VOWELS[s.vowel[0]]), (t + vdur * 0.8, _VOWELS[s.vowel[1]])]
            accent = (2.0 if s.stressed else 0.0) * swing + rng.uniform(-0.6, 0.6) * swing
            end = accent - 0.6
            if phrase_final:
                p = punct[-1] if punct else "."
                if "?" in punct:
                    end = accent + 5.0 * max(0.6, swing)
                elif "..." in punct:
                    end = accent - 3.0
                elif p == ",":
                    end = accent + 1.5 * swing
                else:
                    accent += 1.0 if "!" in punct else 0.0
                    end = accent - 3.5 * max(0.5, swing)
            plan.pitch += [(t, accent), (t + vdur * 0.6, (accent + end) * 0.5 if phrase_final else accent),
                           (t + vdur, end)]
            t += vdur
            for c in s.coda:
                t += _add_consonant(plan, c, t, cscale, s.vowel[-1], coda=True)
            if phrase_final and not line_final:
                plan.phrases.append((phrase_t0, t))
        if wi < len(words) - 1:
            if "..." in punct:
                t += 0.20 / emo.speed
            elif any(p in punct for p in ".!?;:"):
                t += 0.12 / emo.speed
            elif "," in punct:
                t += 0.08 / emo.speed
            else:
                t += 0.008
            if punct:
                phrase_t0 = t
    plan.phrases.append((phrase_t0, t))
    plan.duration = t + 0.05
    return plan


def _scale_plan(plan: Plan, k: float) -> Plan:
    """Time-scale a plan (to fit the length limits)."""
    def st(seq, n_times):
        return [tuple(v * k if i < n_times else v for i, v in enumerate(e)) for e in seq]
    return Plan(plan.duration * k, st(plan.voiced, 2), st(plan.fric, 2), st(plan.asp, 2),
                [(t * k, f) for t, f in plan.formants], [(t * k, s) for t, s in plan.pitch],
                st(plan.phrases, 2))


def plan_hurt(tim: Timbre, rng) -> Plan:
    """A short pressed grunt: "hh-uh" with a fast pitch fall."""
    d = rng.uniform(0.30, 0.40) * (1.0 + 0.25 * (5.0 - tim.rate) / 5.0)
    p = Plan(duration=d + 0.07)
    p.asp.append((0.01, 0.045, 0.6))
    p.voiced.append((0.035, d, 1.0))
    p.formants += [(0.04, _VOWELS["AH"]), (d * 0.6, _VOWELS["AH"]), (d, _VOWELS["UH"])]
    p.pitch += [(0.035, 4.0), (0.09, 5.0), (d * 0.7, -1.0), (d, -4.0)]
    p.asp.append((d - 0.06, d + 0.03, 0.25))
    p.phrases.append((0.035, d))
    return p


def plan_death(tim: Timbre, rng) -> Plan:
    """A falling cry: "aah-uh" rising to a peak, then sinking and breathing out."""
    d = rng.uniform(0.85, 1.05) * (1.0 + 0.3 * (5.0 - tim.rate) / 5.0)
    p = Plan(duration=d + 0.1)
    p.asp.append((0.0, 0.05, 0.5))
    p.voiced.append((0.04, d * 0.82, 1.0))
    p.voiced.append((d * 0.82, d, 0.45))
    p.formants += [(0.05, _VOWELS["AA"]), (d * 0.45, _VOWELS["AA"]), (d * 0.75, _VOWELS["AH"]), (d, _VOWELS["UH"])]
    p.pitch += [(0.04, 2.0), (d * 0.22, 7.0 * max(0.7, tim.swing)), (d * 0.5, 4.0), (d * 0.85, -3.0), (d, -7.0)]
    p.asp.append((d * 0.7, d + 0.06, 0.35))
    p.phrases.append((0.04, d))
    return p


# ===========================================================================
# rendering
# ===========================================================================

def _step_track(n, sr, segments, value_index=2):
    out = np.zeros(n)
    for seg in segments:
        i0, i1 = int(seg[0] * sr), int(seg[1] * sr)
        out[i0:i1] = np.maximum(out[i0:i1], seg[value_index])
    return out


def _lowfreq(rng, n, sr, hi):
    x = D.padded_fft_band(rng.standard_normal(n), sr, None, hi)
    return x / (np.abs(x).max() + 1e-9)


def _formant_mags(F, B, f, tilt_hz):
    """Cascade of four two-pole resonances (unit gain at 0 Hz) times a
    first-order spectral tilt. F, B: (frames, 4); f: (bins,)."""
    f2 = f[None, None, :] ** 2
    Fk = F[:, :, None]
    r = Fk ** 2 / np.sqrt((Fk ** 2 - f2) ** 2 + (B[:, :, None] * f[None, None, :]) ** 2)
    tilt = 1.0 / np.sqrt(1.0 + (f[None, :] / tilt_hz[:, None]) ** 2)
    return np.prod(r, axis=1) * tilt


def render_plan(plan: Plan, tim: Timbre, emo: Emotion, rng, sr=VOICE_SR) -> np.ndarray:
    n = int(round(plan.duration * sr))
    t = D.tvec(n, sr)

    # pitch: keyframes, declination per phrase, fry at phrase ends, vibrato, jitter
    pk = sorted(plan.pitch)
    st = np.interp(t, [p[0] for p in pk], [p[1] for p in pk])
    st = D.smooth(st, sr, 0.04)
    fry = np.zeros(n)
    for t0, t1 in plan.phrases:
        m = (t >= t0) & (t < t1 + 0.05)
        frac = np.clip((t - t0) / max(t1 - t0, 1e-3), 0, 1)
        st[m] -= (2.0 * frac)[m]
        fry[m] = np.maximum(fry[m], (tim.fry * np.clip((frac - 0.7) / 0.3, 0, 1))[m])
    st -= fry * 5.0
    vib_env = np.clip((t - 0.15) / 0.25, 0, 1)
    vib = tim.vib_depth * (1.0 + (0.6 if emo.target <= -18 else 0.0)) * np.sin(2 * np.pi * tim.vib_hz * t) * vib_env
    rough = np.clip(tim.rough + fry * 0.6, 0, 1)
    jitter = _lowfreq(rng, n, sr, 25.0) * (0.12 + 0.9 * rough)
    f0 = tim.f0 * 2.0 ** ((st + emo.semitones + vib + jitter) / 12.0)

    # source: sawtooth with period doubling (rough) and glottal-gated breath
    cycles = np.cumsum(f0) / sr
    src = D.saw(f0, sr, n) * (1.0 - rough * 0.55 * (0.5 + 0.5 * np.cos(np.pi * cycles)))
    shimmer = 1.0 + (0.05 + 0.25 * rough) * _lowfreq(rng, n, sr, 40.0)
    av = D.smooth(_step_track(n, sr, plan.voiced), sr, 0.014) * shimmer
    gate = 0.3 + 0.7 * ((cycles % 1.0) < 0.45)
    breath = np.clip(tim.breath + emo.breath - 0.15 * emo.effort, 0.02, 1.0)
    ah = D.smooth(_step_track(n, sr, plan.asp), sr, 0.01)
    noise = rng.standard_normal(n)
    excite = src * av + noise * (ah * 0.6 + breath * 0.35 * av * gate)

    # formants: keyframes per analysis frame, moved and widened per character and effort
    count, centres = D.ola_frame_centres(n, _WIN)
    tc = centres / sr
    fk = sorted(plan.formants, key=lambda e: e[0])
    ft = np.array([e[0] for e in fk])
    fv = np.array([e[1] for e in fk], np.float64)
    F = np.stack([np.interp(tc, ft, fv[:, j]) for j in range(4)], axis=1)
    for j in range(4):
        F[:, j] = D.smooth(F[:, j], 1.0, 4)          # ~23 ms coarticulation (frames)
    F *= tim.formant
    F[:, 0] *= 1.0 + 0.10 * emo.effort
    B = np.broadcast_to(_BANDWIDTHS * (1.0 + 0.8 * breath), F.shape)
    f = np.fft.rfftfreq(_NFFT, 1.0 / sr)
    tilt_hz = np.full(count, 2600.0 * tim.bright * (0.75 + 0.6 * emo.effort))
    y = D.ola_filter(excite, _formant_mags(F, B, f, tilt_hz), _WIN, _NFFT)

    # fricatives and bursts: band-shaped noise
    if plan.fric:
        af = np.zeros(n)
        fc = np.full(n, 4000.0)
        width = np.full(n, 1.0)
        for t0, t1, level, centre, w, decay in plan.fric:
            i0, i1 = int(t0 * sr), int(t1 * sr)
            seg = np.full(i1 - i0, level)
            if decay:
                seg *= np.exp(-np.arange(i1 - i0) / (decay * sr))
            af[i0:i1] = seg
            fc[i0:i1] = centre * (0.95 + 0.1 * tim.formant)
            width[i0:i1] = w
        af = D.smooth(af, sr, 0.004)
        idx = np.clip(centres.astype(int), 0, n - 1)
        lf = np.log2(np.maximum(f, 20.0))
        mags = np.exp(-0.5 * ((lf[None, :] - np.log2(fc[idx])[:, None]) / width[idx][:, None]) ** 2)
        y = y + D.ola_filter(rng.standard_normal(n) * af, mags, _WIN, _NFFT) * _FRIC_GAIN
    return D.fade_edges(y, sr, fade_in=0.002, fade_out=0.03)


# Fricatives relative to voiced output (calibrated: an "s" about 12 dB under a vowel).
_FRIC_GAIN = 1.5


def plan_line(line_id: str, text: str, tim: Timbre, rng) -> Plan:
    emo = EMOTION[line_id]
    if line_id == "hurt":
        return plan_hurt(tim, rng)
    if line_id == "death":
        return plan_death(tim, rng)
    plan = plan_text(text, tim, emo, rng)
    if plan.duration > MAX_SECONDS - 0.05:
        plan = _scale_plan(plan, (MAX_SECONDS - 0.05) / plan.duration)
    if plan.duration < MIN_SECONDS + 0.02:
        plan.duration = MIN_SECONDS + 0.02
    return plan


def line_sound(character: str, line_id: str, text: str, rng, sr, variant):
    """SoundSpec function: the placeholder for one voice line."""
    tim = TIMBRES[character]
    emo = EMOTION[line_id]
    return render_plan(plan_line(line_id, text, tim, rng), tim, emo, rng, sr)


def sound_func(line: Line):
    return partial(line_sound, line.character, line.id, line.text)
