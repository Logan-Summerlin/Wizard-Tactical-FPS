"""A small offline studio: note helpers, sampled instruments (FluidSynth), synths, drums, effects, mixer.

Audio is float32, shape (2, n), 44.1 kHz. Musical time is in beats; Song turns it into seconds.
"""

import hashlib
import os
import re
import subprocess
import tempfile

import mido
import numpy as np
import pyloudnorm as pyln
import soundfile as sf
from numba import njit
from pedalboard import Compressor, Pedalboard
from scipy.signal import butter, fftconvolve, sosfilt

SR = 44100
CACHE = os.path.join(tempfile.gettempdir(), "spellstrike-demos")  # rendered instrument parts
FLUID = "/usr/share/sounds/sf2/FluidR3_GM.sf2"
os.makedirs(CACHE, exist_ok=True)
PC = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)


def N(s):
    """'F#3' -> 54."""
    m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", s)
    return PC[m[1]] + {"": 0, "#": 1, "b": -1}[m[2]] + 12 * (int(m[3]) + 1)


def hz(m):
    return 440.0 * 2.0 ** ((np.asarray(m, float) - 69) / 12)


def seq(text, start=0.0, vel=90, gate=1.0):
    """'D4:1 F4+A4:.5 r:.5' -> [(beat, beats, midi, vel)]. '!' after a duration accents, '?' softens."""
    out, t = [], start
    for tok in text.split():
        name, d = tok.split(":")
        v = vel + (18 if d[-1] == "!" else -22 if d[-1] == "?" else 0)
        d = float(d.rstrip("!?"))
        if name != "r":
            out += [(t, d * gate, N(x), v) for x in name.split("+")]
        t += d
    return out


def chord(text):
    return [N(x) for x in text.split()]


def shift(ev, beats=0, semis=0, vel=0):
    return [(b + beats, d, m + semis, v + vel) for b, d, m, v in ev]


def lufs(x):
    pad = np.pad(x, ((0, 0), (0, max(0, SR - x.shape[1]))))
    with np.errstate(divide="ignore"):
        return pyln.Meter(SR).integrated_loudness(pad.T.astype(float))


@njit(cache=True, fastmath=True)
def _saw(f, ph):
    out = np.empty(len(f))
    for i in range(len(f)):
        dt = f[i] / 44100.0
        y = 2 * ph - 1
        if ph < dt:
            t = ph / dt
            y -= t + t - t * t - 1
        elif ph > 1 - dt:
            t = (ph - 1) / dt
            y -= t * t + t + t + 1
        out[i] = y
        ph += dt
        if ph >= 1:
            ph -= 1
    return out


@njit(cache=True, fastmath=True)
def _svf(x, fc, q):
    """Zero-delay state variable low-pass, two in series; fc per sample."""
    out = np.empty(len(x))
    a = b = c = d = 0.0
    k = 1 / q
    for i in range(len(x)):
        g = np.tan(np.pi * min(fc[i], 18000.0) / 44100.0)
        h = 1 / (1 + g * (g + k))
        v1 = h * (a + g * (x[i] - b))
        v2 = b + g * v1
        a = 2 * v1 - a
        b = 2 * v2 - b
        h2 = 1 / (1 + g * (g + 1.41))
        w1 = h2 * (c + g * (v2 - d))
        w2 = d + g * w1
        c = 2 * w1 - c
        d = 2 * w2 - d
        out[i] = w2
    return out


@njit(cache=True, fastmath=True)
def _formants(x, F, B, G, hop):
    """Parallel band-pass bank; F, B, G are (frames, 5) at one frame per hop samples."""
    n = len(x)
    out = np.zeros(n)
    for k in range(5):
        x1 = x2 = y1 = y2 = 0.0
        b0 = a1 = a2 = 0.0
        for i in range(n):
            if i % hop == 0:
                j = i // hop
                w = 2 * np.pi * F[j, k] / 44100.0
                al = np.sin(w) * B[j, k] / (2 * F[j, k])
                b0 = al / (1 + al) * G[j, k]
                a1 = -2 * np.cos(w) / (1 + al)
                a2 = (1 - al) / (1 + al)
            y = b0 * (x[i] - x2) - a1 * y1 - a2 * y2
            x2 = x1
            x1 = x[i]
            y2 = y1
            y1 = y
            out[i] += y
    return out


@njit(cache=True, fastmath=True)
def _pluck(n, f, exc, damp, bright):
    """Karplus-Strong string with a tuned all-pass."""
    p = 44100.0 / f - (1 - bright) / bright
    L = int(p)
    frac = p - L
    if frac < 0.1:
        L -= 1
        frac += 1
    C = (1 - frac) / (1 + frac)
    buf = np.zeros(L)
    out = np.zeros(n)
    lp = ap = apx = 0.0
    for i in range(n):
        s = buf[i % L] + (exc[i] if i < len(exc) else 0.0)
        out[i] = s
        lp = bright * s + (1 - bright) * lp
        y = lp * damp
        ap2 = C * y + apx - C * ap
        apx = y
        ap = ap2
        buf[i % L] = ap2
    return out


def lin(n, *pts):
    """Envelope through (seconds, value) points."""
    t, v = zip(*pts)
    return np.interp(np.arange(n) / SR, t, v)


def _unit(x):
    return x / (np.std(x) + 1e-12)


def pan2(x, p):
    a = (p + 1) * np.pi / 4
    return np.stack([x * np.cos(a), x * np.sin(a)]) * 1.2


VOWELS = {
    "bass": dict(
        a=((600, 1040, 2250, 2450, 2750), (0, -7, -9, -9, -20)),
        e=((400, 1620, 2400, 2800, 3100), (0, -12, -9, -12, -18)),
        i=((270, 1750, 2600, 3050, 3340), (0, -22, -16, -22, -28)),
        o=((400, 750, 2400, 2600, 2900), (0, -9, -21, -20, -40)),
        u=((350, 600, 2400, 2675, 2950), (0, -16, -30, -28, -36)),
    ),
    "tenor": dict(
        a=((650, 1080, 2650, 2900, 3250), (0, -6, -9, -10, -22)),
        e=((400, 1700, 2600, 3200, 3580), (0, -14, -13, -15, -20)),
        i=((290, 1870, 2800, 3250, 3540), (0, -15, -18, -20, -30)),
        o=((400, 800, 2600, 2800, 3000), (0, -10, -14, -14, -26)),
        u=((350, 600, 2700, 2900, 3300), (0, -18, -20, -20, -30)),
    ),
    "alto": dict(
        a=((800, 1150, 2800, 3500, 4950), (0, -5, -20, -30, -50)),
        e=((420, 1600, 2700, 3300, 4950), (0, -18, -26, -32, -50)),
        i=((350, 1700, 2700, 3700, 4950), (0, -18, -26, -34, -50)),
        o=((450, 800, 2830, 3500, 4950), (0, -9, -18, -28, -50)),
        u=((360, 700, 2530, 3500, 4950), (0, -12, -30, -38, -54)),
    ),
}
VOWELS["soprano"] = dict(
    a=((800, 1150, 2900, 3900, 4950), (0, -6, -26, -24, -46)),
    e=((450, 2000, 2800, 3600, 4950), (0, -18, -18, -36, -50)),
    i=((400, 2140, 2950, 3900, 4950), (0, -14, -24, -28, -44)),
    o=((480, 850, 2830, 3800, 4950), (0, -10, -22, -26, -48)),
    u=((400, 750, 2700, 3800, 4950), (0, -14, -32, -38, -54)),
)
NASAL = ((260, 1100, 2100, 2900, 3500), (-4, -26, -30, -34, -44))


def choir(song, notes, syllables, part="tenor", singers=8, spread=0.8, vib=1.0, seed=0, breath=0.5):
    """Formant choir. notes: (beat, beats, midi, vel); syllables: 'ky ri e' matched to notes; '-' holds the vowel."""
    n = song.n
    hop = 32
    fr = n // hop + 2
    ft = np.arange(fr) * hop / SR
    syl = syllables.replace("y", "i").split()
    rng = np.random.default_rng(seed + 11)
    out = np.zeros((2, n))
    for k in range(singers):
        f0 = np.zeros(fr)
        amp = np.zeros(fr)
        hiss = np.zeros(fr)
        F = np.zeros((fr, 5))
        G = np.zeros((fr, 5))
        det = rng.normal(0, 0.085)
        size = 1 + rng.normal(0, 0.03)
        late = rng.uniform(0.0, 0.035)
        vr = rng.uniform(4.7, 5.9)
        vp = rng.uniform(0, 6.28)
        vd = rng.uniform(0.08, 0.2) * vib
        vowel = "a"
        prev_end = -9
        for j, (b, d, m, v) in enumerate(sorted(notes)):
            s = syl[j % len(syl)]
            t0 = song.t(b) + late + rng.normal(0, 0.008)
            t1 = song.t(b + d) + late
            on, vow = ("", vowel) if s == "-" else re.fullmatch(r"([a-z]*?)([aeiou])[a-z]*", s).groups()
            coda = "" if s == "-" else re.fullmatch(r".*?[aeiou]([a-z]*)", s)[1]
            legato = t0 - prev_end < 0.05
            i0, i1 = np.searchsorted(ft, (t0, t1 + 0.12))
            i1 = min(i1, fr)
            tt = ft[i0:i1] - t0
            if len(tt) == 0:
                continue
            pitch = m + det - (0.0 if legato else 0.7) * np.exp(-tt / 0.045)
            pitch = pitch + vd * np.minimum(tt / 0.5, 1) ** 2 * np.sin(6.283 * vr * ft[i0:i1] + vp)
            f0[i0:i1] = pitch
            att = 0.05 if on else 0.08
            a = np.interp(
                tt, (0, att, max(att + 0.01, t1 - t0 - 0.05), t1 - t0 + 0.1), (0.25 if legato else 0, 1, 0.85, 0)
            )
            if on and on[-1] in "mnlrg":
                a = a * np.interp(tt, (0, 0.045, 0.09), (0.45, 0.5, 1))
            amp[i0:i1] = np.maximum(a * (v / 100) ** 1.3, amp[i0:i1] * (tt < 0.06))
            ff, gg = VOWELS[part][vow]
            pf, pg = VOWELS[part][vowel]
            if on and on[-1] in "mn":
                pf, pg = NASAL
            mix = np.interp(tt, (0, 0.04 if on else 0.0, 0.11 if on else 0.09), (0, 0, 1))[:, None]
            F[i0:i1] = np.array(pf) * (1 - mix) + np.array(ff) * mix
            G[i0:i1] = np.array(pg) * (1 - mix) + np.array(gg) * mix
            if coda[-1:] in ("n", "m") and t1 - t0 > 0.35:
                mc = np.interp(tt, (0, t1 - t0 - 0.16, t1 - t0 - 0.06, 99), (0, 0, 1, 1))[:, None]
                F[i0:i1] = F[i0:i1] * (1 - mc) + np.array(NASAL[0]) * mc
                G[i0:i1] = G[i0:i1] * (1 - mc) + np.array(NASAL[1]) * mc
            if "s" in on or on[:1] in ("c", "x"):
                hiss[i0:i1] += np.interp(tt, (0, 0.02, 0.06, 0.1), (0, 1, 0.7, 0)) * 0.5
            elif on[:1] in ("k", "t", "p"):
                hiss[i0:i1] += np.interp(tt, (0, 0.004, 0.03), (0, 1, 0)) * 0.5
            vowel = vow
            prev_end = t1
        good = f0 > 0
        if not good.any():
            continue
        f0 = np.interp(np.arange(fr), np.flatnonzero(good), f0[good])
        f0 = np.convolve(np.pad(f0, 20, "edge"), np.hanning(43)[1:-1] / np.hanning(43).sum(), "valid")[:fr]
        F[F[:, 0] == 0] = 500
        F = F * size
        F[:, 0] = np.maximum(F[:, 0], hz(f0) * 1.02)  # singers tune the first formant to the note
        ts = np.arange(n) / hop
        f = hz(np.interp(ts, np.arange(len(f0)), f0)) * (1 + 0.0035 * _unit(lowpass(rng.normal(0, 1, n), 3)))
        glot = np.diff(_saw(f, rng.random()), prepend=0.0)
        noise = rng.normal(0, 1, n)
        exc = glot + breath * 0.012 * noise
        B = np.array([85, 100, 140, 160, 180.0]) * np.ones((fr, 1))
        x = _formants(exc, F, B, 10 ** (G / 20), hop) * np.interp(ts, np.arange(fr), amp)
        x += highpass(noise, 4500) * 0.003 * np.interp(ts, np.arange(fr), hiss)
        out += pan2(x, spread * (2 * (k + 0.5) / singers - 1) * (1 if k % 2 else -1))
    out = lowpass(out, 5000, 1)
    if vib >= 0.6:  # sampled voices underneath the held lines; the short chops stay pure synth
        g = gm(song, notes, 52, swell=0.25, seed=seed)
        out = out + 0.45 * g * np.sqrt((out**2).mean() / (g**2).mean())
    return out / np.sqrt(singers)


def lute(song, notes, damp=0.9965, bright=0.55, course=0.045, pan=0.0, seed=0):
    """Double-strung lute: two slightly mistuned strings a course, finger noise, small body."""
    rng = np.random.default_rng(seed + 5)
    out = np.zeros((2, song.n))
    for b, d, m, v in notes:
        i0 = song.i(b) + int(rng.uniform(0, 0.006) * SR)
        n = min(int((song.sec(d) + 0.9) * SR), song.n - i0)
        if n <= 0:
            continue
        x = np.zeros(n)
        for c in (-course, course):
            f = float(hz(m + c))
            L = int(SR / f)
            e = rng.uniform(-1, 1, L)
            e = lowpass(e, 1500 + 60 * v)
            k = max(2, int(L * 0.17))
            e = e - np.concatenate([np.zeros(k), e[:-k]]) if L > k else e
            x += _pluck(n, f, e, damp ** (f / 220) ** 0.4 if f > 220 else damp, bright)
        x *= lin(n, (0, 1), (song.sec(d) + 0.15, 0.8), (song.sec(d) + 0.85, 0)) * (v / 100) ** 1.5
        out[:, i0 : i0 + n] += pan2(x, pan + rng.uniform(-0.1, 0.1))
    y = out + 0.6 * bandpass(out, 160, 340) + 0.3 * bandpass(out, 480, 800)
    return highpass(y, 90)


def fm_ep(song, notes, tine=1.0, decay=1.3, seed=0, trem=0.25):
    """DX-style electric piano: warm body, bright tine, slow auto-pan."""
    out = np.zeros((2, song.n))
    rng = np.random.default_rng(seed + 3)
    for b, d, m, v in notes:
        i0 = song.i(b)
        n = min(int((song.sec(d) + 0.35) * SR), song.n - i0)
        if n <= 0:
            continue
        t = np.arange(n) / SR
        f = hz(m + rng.normal(0, 0.015))
        w = 2 * np.pi * f * t
        q = v / 100
        env = np.exp(-t / (decay * (330 / f) ** 0.35)) * lin(
            n, (0, 0), (0.002, 1), (song.sec(d), 1), (song.sec(d) + 0.3, 0)
        )
        x = np.sin(w + 1.5 * q * np.exp(-t / 0.5) * np.sin(w)) + 0.35 * np.sin(w * 1.001 + 0.6 * q * np.sin(w))
        x += tine * 0.16 * q * np.exp(-t / 0.12) * np.sin(w * 3 + 0.9 * np.sin(w * 11))
        out[:, i0 : i0 + n] += pan2(x * env * q, float(np.clip((m - 64) / 40, -0.5, 0.5)))
    lfo = trem * np.sin(2 * np.pi * 4.2 * np.arange(song.n) / SR)
    return out * np.stack([1 + lfo, 1 - lfo])


def fm_bell(song, notes, ratio=3.5, index=2.2, decay=1.1, seed=0):
    out = np.zeros((2, song.n))
    rng = np.random.default_rng(seed + 9)
    for b, d, m, v in notes:
        i0 = song.i(b)
        n = min(int(decay * 4.5 * SR), song.n - i0)
        if n <= 0:
            continue
        t = np.arange(n) / SR
        w = 2 * np.pi * hz(m) * t
        q = v / 100
        x = np.sin(w + index * q * np.exp(-t / (decay * 0.35)) * np.sin(ratio * w)) * np.exp(-t / decay)
        x += 0.4 * np.sin(2.001 * w) * np.exp(-t / (decay * 0.5))
        out[:, i0 : i0 + n] += pan2(
            x * lin(n, (0, 0), (0.0015, 1), (decay * 4, 1), (decay * 4.5, 0)) * q, rng.uniform(-0.5, 0.5)
        )
    return out


def pad(song, notes, cut=(600, 1800), rate=0.12, att=0.5, rel=0.8, voices=5, det=0.13, q=0.8, seed=0):
    """Detuned saw pad through a slowly moving low-pass."""
    rng = np.random.default_rng(seed + 21)
    out = np.zeros((2, song.n))
    for b, d, m, v in notes:
        i0 = song.i(b)
        n = min(int((song.sec(d) + rel) * SR), song.n - i0)
        if n <= 0:
            continue
        env = lin(n, (0, 0), (min(att, song.sec(d)), 1), (song.sec(d), 0.9), (song.sec(d) + rel, 0)) ** 1.4 * v / 100
        for k in range(voices):
            f = np.full(n, float(hz(m + det * (2 * k / (voices - 1) - 1) + rng.normal(0, 0.01))))
            out[:, i0 : i0 + n] += pan2(_saw(f, rng.random()) * env, (2 * k / (voices - 1) - 1) * 0.9)
    t = np.arange(song.n) / SR
    fc = cut[0] + (cut[1] - cut[0]) * (0.5 - 0.5 * np.cos(2 * np.pi * rate * t))
    return np.stack([_svf(out[0], fc, q), _svf(out[1], fc * 1.06, q)])


def _bass_track(song, notes, glide):
    f = np.zeros(song.n)
    a = np.zeros(song.n)
    for b, d, m, v in sorted(notes):
        i0, i1 = song.i(b), min(song.i(b + d), song.n)
        if i1 <= i0:
            continue
        f[i0:] = hz(m)
        n = i1 - i0
        a[i0:i1] = lin(n, (0, 0), (0.006, 1), (max(0.007, n / SR - 0.025), 0.88), (n / SR, 0)) * v / 100
    f[f == 0] = f[f > 0][0]
    k = np.exp(-1 / (glide * SR))
    lf = np.log(f)
    from scipy.signal import lfilter

    lf = lfilter([1 - k], [1, -k], lf, zi=[lf[0] * k])[0]
    return np.exp(lf), a


def sub(song, notes, glide=0.012, drive=1.6, second=0.18):
    """Sine sub with a little second harmonic and warmth, so that small speakers hear it too."""
    f, a = _bass_track(song, notes, glide)
    ph = 2 * np.pi * np.cumsum(f) / SR
    x = np.tanh(drive * a * (np.sin(ph) + second * np.sin(2 * ph))) / np.tanh(drive)
    return np.stack([x, x])


def organ_bass(song, notes, glide=0.004):
    """The house 'organ 2' bass: sine stack with a percussive click."""
    f, a = _bass_track(song, notes, glide)
    ph = 2 * np.pi * np.cumsum(f) / SR
    x = np.sin(ph) + 0.55 * np.sin(2 * ph) + 0.28 * np.sin(3 * ph) + 0.12 * np.sin(6 * ph)
    hit = np.zeros(song.n)
    for b, d, m, v in notes:
        i0 = song.i(b)
        n = min(int(0.12 * SR), song.n - i0)
        if n > 0:
            hit[i0 : i0 + n] += np.exp(-np.arange(n) / SR / 0.03)
    x = np.tanh(1.2 * a * (x + hit * np.sin(4 * ph + 2 * np.sin(ph))))
    return np.stack([x, x])


def reese(song, notes, cut=(180, 700), rate=0.35, det=0.14, glide=0.03, drive=2.2):
    """Detuned saws, moving filter, mono sub underneath."""
    f, a = _bass_track(song, notes, glide)
    t = np.arange(song.n) / SR
    fc = cut[0] + (cut[1] - cut[0]) * (0.5 - 0.5 * np.cos(2 * np.pi * rate * t)) ** 1.5
    r = 2 ** (det / 12)
    side = []
    for p, q in ((0.1, 0.6), (0.35, 0.85)):
        x = _saw(f * 2 * r, p) + _saw(f * 2 / r, q) + 0.7 * _saw(f * 2, 0.5)
        side.append(highpass(np.tanh(drive * _svf(x * a * 0.5, fc, 1.1)), 95))
    ph = 2 * np.pi * np.cumsum(f) / SR
    return np.stack(side) * 0.6 + np.tanh(1.5 * a * np.sin(ph)) * 0.75


def gurdy(song, start, beats, notes="D3 A3 D4", buzz="9.6.8.6.9.6.8.66"):
    """Hurdy-gurdy: bowed drone strings; the 'trompette' string buzzes in rhythm."""
    n = song.n
    t = np.arange(n) / SR
    rng = np.random.default_rng(3)
    out = np.zeros((2, n))
    env = np.zeros(n)
    env[song.i(start) : song.i(start + beats)] = 1
    env = lowpass(env, 14)
    wheel = 1 + 0.12 * np.sin(2 * np.pi * 5.6 * t)
    for k, m in enumerate(chord(notes)):
        f = hz(m) * (1 + 0.0012 * np.sin(2 * np.pi * (3 + k) * t))
        x = _saw(f, rng.random()) + 0.5 * _saw(f * 1.0035, rng.random()) + 0.05 * rng.normal(0, 1, n)
        out += pan2(x * wheel, (-0.4, 0.4, 0)[k % 3])
    bz = np.zeros(n)
    for s in range(int(beats * 4)):
        c = buzz[s % len(buzz)]
        if c != ".":
            i = song.i(start + s / 4)
            L = min(int(0.09 * SR), n - i)
            bz[i : i + L] += int(c) / 9 * np.exp(-np.arange(max(L, 0)) / SR / 0.035)
    dry = bandpass(out, 220, 3200) + 0.5 * bandpass(out, 900, 1500)
    rasp = highpass(np.tanh(4 * out), 1200) * bz
    return dry * env + 0.55 * rasp * env


def gm(song, notes, program, font=FLUID, bank=0, swell=0.0, human=0.005, seed=0):
    """Render notes with a General MIDI preset. swell > 0 shapes each held note like a bow or a breath."""
    rng = np.random.default_rng(seed + 1)
    tpb = 480
    mid = mido.MidiFile(ticks_per_beat=tpb)
    tr = mido.MidiTrack()
    mid.tracks.append(tr)
    tick = lambda s: int(round(max(s, 0) * 2 * tpb))  # 120 bpm: one second is two beats
    ev = [
        (0, 0, mido.Message("control_change", control=0, value=bank)),
        (0, 1, mido.Message("program_change", program=program)),
        (0, 2, mido.Message("control_change", control=91, value=0)),
        (0, 2, mido.Message("control_change", control=93, value=0)),
    ]
    for b, d, m, v in notes:
        t0 = song.t(b) + abs(rng.normal(0, human))
        t1 = max(t0 + 0.03, song.t(b + d) - 0.008)
        vel = int(np.clip(v + rng.normal(0, 4), 1, 127))
        ev += [
            (tick(t0), 6, mido.Message("note_on", note=m, velocity=vel)),
            (tick(t1), 4, mido.Message("note_off", note=m)),
        ]
        if swell:
            for u in np.linspace(0, 1, 12):
                e = 1 - swell + swell * np.sin(np.pi * min(1, 0.15 + u * 0.85)) ** 0.7
                ev.append(
                    (tick(t0 + u * (t1 - t0) * 0.98), 5, mido.Message("control_change", control=11, value=int(127 * e)))
                )
    ev.sort(key=lambda e: e[:2])
    last = 0
    for tk, _, msg in ev:
        tr.append(msg.copy(time=tk - last))
        last = tk
    tr.append(mido.MetaMessage("end_of_track", time=tick(3)))
    return fluid(mid, font, song.n)


def fluid(mid, font, n):
    key = hashlib.sha1(repr([[str(m) for m in t] for t in mid.tracks] + [font]).encode()).hexdigest()[:20]
    path = f"{CACHE}/{key}.wav"
    if not os.path.exists(path):
        with tempfile.TemporaryDirectory(dir=CACHE) as d:
            mid.save(d + "/a.mid")
            subprocess.run(
                [
                    "fluidsynth",
                    "-ni",
                    "-q",
                    "-g",
                    "0.6",
                    "-r",
                    str(SR),
                    "-o",
                    "synth.reverb.active=0",
                    "-o",
                    "synth.chorus.active=0",
                    "-o",
                    "synth.dynamic-sample-loading=1",
                    "-o",
                    "synth.cpu-cores=1",
                    "-T",
                    "wav",
                    "-O",
                    "float",
                    "-F",
                    d + "/a.wav",
                    font,
                    d + "/a.mid",
                ],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            os.replace(d + "/a.wav", path)
    x = sf.read(path, dtype="float32")[0].T
    return np.pad(x, ((0, 0), (0, max(0, n - x.shape[1]))))[:, :n].astype(float)


def one_shot(kit, note, vel, font=FLUID):
    mid = mido.MidiFile(ticks_per_beat=480)
    tr = mido.MidiTrack()
    mid.tracks.append(tr)
    tr += [
        mido.Message("program_change", channel=9, program=kit),
        mido.Message("control_change", channel=9, control=91, value=0),
        mido.Message("note_on", channel=9, note=note, velocity=vel),
        mido.Message("note_off", channel=9, note=note, time=1900),
        mido.MetaMessage("end_of_track", time=100),
    ]
    x = fluid(mid, font, 2 * SR)
    lvl = np.abs(x).max()
    s = np.argmax(np.abs(x).max(0) > 0.02 * lvl)
    return x[:, max(0, s - 20) :]


def resample(x, r):
    n = int(x.shape[1] / r)
    p = np.arange(n) * r
    return np.stack([np.interp(p, np.arange(x.shape[1]), c) for c in x])


def body(kind, amount, tune=0.0):
    """Synthesised weight under a sampled drum: a falling sine for kicks, two tones and noise for snares."""
    n = int(0.3 * SR)
    t = np.arange(n) / SR
    r = 2 ** (tune / 12)
    if kind == "k":
        x = np.sin(2 * np.pi * np.cumsum((47 + 120 * np.exp(-t / 0.022)) * r) / SR) * np.exp(-t / 0.1)
    else:
        z = highpass(np.random.default_rng(8).normal(0, 1, n), 1800)
        x = (np.sin(2 * np.pi * 188 * r * t) + 0.5 * np.sin(2 * np.pi * 331 * r * t)) * np.exp(
            -t / 0.05
        ) + 0.5 * z * np.exp(-t / 0.075)
    return np.stack([x, x]) * amount * 0.3 * lin(n, (0, 0), (0.0008, 1), (0.25, 1), (0.3, 0))


def drums(song, pattern, kit, swing=0.0, human=0.004, seed=0, meter=4):
    """pattern: {voice: [bar strings of 16 steps]}, digits are force; kit: {voice: dict(...)}."""
    rng = np.random.default_rng(seed + 77)
    out = np.zeros((2, song.n + SR * 2))
    for name, bars in pattern.items():
        k = kit[name]
        for b, bar in enumerate(bars):
            bar = bar.replace(" ", "").replace("|", "")
            for s, c in enumerate(bar):
                if c == ".":
                    continue
                step = meter / len(bar)
                f = int(c) / 9
                beat = b * meter + s * step + (swing * step if s % 2 else 0)
                song.hits.append((beat, k["note"], int(127 * f)))
                vel = int(np.clip(35 + 92 * f, 1, 127))
                vel = min((45, 70, 95, 112, 127), key=lambda v: abs(v - vel))
                x = one_shot(k.get("kit", 0), k["note"], vel, k.get("font", FLUID))
                x = resample(x, 2 ** ((k.get("tune", 0) + rng.normal(0, 0.12)) / 12))
                if k.get("body"):
                    y = body(name, k["body"], k.get("bt", 0))
                    m = max(x.shape[1], y.shape[1])
                    x = np.pad(x, ((0, 0), (0, m - x.shape[1]))) + np.pad(y, ((0, 0), (0, m - y.shape[1])))
                L = min(x.shape[1], int(k.get("len", 1.5) * SR))
                x = x[:, :L] * lin(L, (0, 1), (L / SR * 0.7, 1), (L / SR, 0))
                i = max(0, song.i(beat) + int((rng.normal(0, human) + k.get("late", 0)) * SR))
                L = min(L, out.shape[1] - i)
                if L > 0:
                    out[:, i : i + L] += pan_st(x[:, :L], k.get("pan", 0)) * k.get("gain", 1) * f**1.5
    return out[:, : song.n]


def pan_st(x, p):
    return x * np.array([[min(1, 1 - p)], [min(1, 1 + p)]])


def chop(song, x, *ops):
    """Edits on a drum bus.

    ('rev', beat, beats), ('roll', beat, beats, division, semitones per repeat), ('copy', to, from, beats)
    """
    y = x.copy()
    for op in ops:
        a = song.i(op[1])
        L = song.i(op[1] + (op[3] if op[0] == "copy" else op[2])) - a
        if op[0] == "rev":
            seg = x[:, a : a + L][:, ::-1]
        elif op[0] == "copy":
            s = song.i(op[2])
            seg = x[:, s : s + L]
        else:
            g = int(song.sec(op[3]) * SR)
            seg = np.zeros((2, L))
            src = x[:, a : a + 2 * g]
            for r in range(int(np.ceil(L / g))):
                p = resample(src, 2 ** (r * op[4] / 12))[:, :g]
                e = min(L - r * g, p.shape[1])
                seg[:, r * g : r * g + e] = p[:, :e] * lin(e, (0, 1), (e / SR - 0.003, 1), (e / SR, 0))
        e = min(L, y.shape[1] - a)
        f = lin(e, (0, 0), (0.002, 1), (e / SR - 0.002, 1), (e / SR, 0))
        y[:, a : a + e] = seg[:, :e] * f
    return y


def _filt(x, fc, kind, order=2):
    return sosfilt(butter(order, fc, kind, fs=SR, output="sos"), x, axis=-1)


def lowpass(x, fc, order=2):
    return _filt(x, fc, "low", order)


def highpass(x, fc, order=2):
    return _filt(x, fc, "high", order)


def bandpass(x, lo, hi, order=1):
    return _filt(x, (lo, hi), "band", order)


def fx(x, *plugins):
    return Pedalboard(list(plugins))(x.astype(np.float32), SR).astype(float)


def impulse(t60=3.5, pre=0.02, bright=0.5, seed=1):
    """A synthetic hall: early echoes, then noise whose high bands die sooner than its low ones."""
    rng = np.random.default_rng(seed)
    n = int(min(t60 * 1.1, 6) * SR)
    t = np.arange(n) / SR
    h = np.zeros((2, n))
    edges = (120, 350, 900, 2200, 5000, 11000)
    scale = (1.05, 1.1, 1.0, 0.5 + 0.5 * bright, 0.25 + 0.5 * bright)
    for lo, hi, s in zip(edges, edges[1:], scale):
        h += (
            bandpass(rng.normal(0, 1, (2, n)), lo, hi, 2) * np.exp(-6.91 * t / (t60 * s)) * (1 if hi < 3000 else bright)
        )
    h *= lin(n, (0, 0), (0.03 + t60 * 0.01, 1))
    for _ in range(14):
        i = int(rng.uniform(0.004, 0.07) * SR)
        h[rng.integers(2), i] += rng.choice((-1, 1)) * rng.uniform(1, 3) * np.exp(-i / SR / 0.05)
    h = np.pad(h, ((0, 0), (int(pre * SR), 0)))
    h = 0.85 * h + 0.4 * h[::-1]  # not fully decorrelated: it must survive mono
    return h / np.sqrt((h**2).sum(1, keepdims=True))


def reverb(x, **kw):
    h = impulse(**kw)
    return np.stack([fftconvolve(x[c], h[c])[: x.shape[1]] for c in (0, 1)])


@njit(cache=True)
def _release(g, k):
    out = np.empty(len(g))
    y = 1.0
    for i in range(len(g)):
        y = min(g[i], 1 - (1 - y) * k)
        out[i] = y
    return out


def limit(x, ceiling=-1.2, look=0.004, rel=0.08):
    """Look-ahead peak limiter without make-up gain."""
    from scipy.ndimage import minimum_filter1d, uniform_filter1d

    c = 10 ** (ceiling / 20)
    g = np.minimum(1, c / np.maximum(np.abs(x).max(0), 1e-9))
    w = int(look * SR) | 1
    g = uniform_filter1d(_release(minimum_filter1d(g, 2 * w + 1), np.exp(-1 / (rel * SR))), w)
    return x * g


def echo(song, x, beats=0.75, fb=0.45, n=6, lo=300, hi=4200):
    """Ping-pong delay in tempo."""
    y = np.zeros_like(x)
    d = int(song.sec(beats) * SR)
    w = bandpass(x, lo, hi)
    for k in range(1, n + 1):
        if k * d >= x.shape[1]:
            break
        s = w if k % 2 else w[::-1]
        g = (1.0, 0.35) if k % 2 else (0.35, 1.0)
        y[:, k * d :] += s[:, : -k * d] * np.array(g)[:, None] * fb ** (k - 1)
    return y


def sweep(song, start, beats, up=True, seed=0):
    """Noise riser (up) or the wash that follows a downbeat."""
    i0, i1 = song.i(start), min(song.i(start + beats), song.n)
    n = i1 - i0
    x = np.zeros((2, song.n))
    u = np.linspace(0, 1, n)
    u = u if up else 1 - u
    r = np.random.default_rng(seed).normal(0, 1, (2, n))
    x[:, i0:i1] = np.stack([_svf(c, 400 + 7000 * u**2, 1.4) for c in r]) * u**2.2
    return highpass(x, 300)


def duck(song, beats, depth=0.5, rel=0.16):
    """Side-chain gain curve: dips at the given beats."""
    g = np.ones(song.n)
    for b in beats:
        i = song.i(b)
        n = min(int(rel * 3 * SR), song.n - i)
        if n > 0:
            g[i : i + n] = np.minimum(g[i : i + n], 1 - depth * np.exp(-np.arange(n) / SR / rel))
    return lowpass(g - 1, 60) + 1


class Song:
    def __init__(self, bpm, seconds=15.0, offset=0.02, meter=4):
        self.bpm, self.n, self.offset = bpm, int(seconds * SR), offset
        self.meter, self.stems, self.midi, self.hits = meter, [], [], []

    def sec(self, beats):
        return beats * 60 / self.bpm

    def t(self, beat):
        return self.offset + self.sec(beat)

    def i(self, beat):
        return int(self.t(beat) * SR)

    def add(self, name, x, level, hall=0.0, echo_=0.0, gain=None, width=1.0, notes=None, program=0):
        "level is the stem's own loudness in LUFS, so a balance is a list of numbers. hall and echo_ are send gains."
        l = lufs(x)
        if not np.isfinite(l):
            raise ValueError(f"{name} is silent")
        x = x * 10 ** ((level - l) / 20)
        if gain is not None:
            x = x * gain
        if width != 1.0:
            m, s = x.mean(0), (x[0] - x[1]) / 2 * width
            x = np.stack([m + s, m - s])
        self.stems.append((name, x, hall, echo_))
        if notes:
            self.midi.append((name, notes, program))

    def mix(self, path, hall=None, echo_beats=0.75, echo_fb=0.42, target=-15.0, tone=(), fade=0.9, glue=2.0):
        hall = hall or dict(t60=2.6, bright=0.5)
        dry = sum(s[1] for s in self.stems)
        snd = sum((s[1] * s[2] for s in self.stems), np.zeros_like(dry))
        ech = sum((s[1] * s[3] for s in self.stems), np.zeros_like(dry))
        e = echo(self, ech, echo_beats, echo_fb)
        x = dry + e + reverb(highpass(snd + e * 0.3, 180), **hall)
        x = highpass(x, 28)
        lo = lowpass(x, 130, 2)
        x = x - lo + lo.mean(0)  # bass in mono
        x = x * 10 ** ((-18 - lufs(x)) / 20)
        x = fx(x, *tone, Compressor(threshold_db=-16, ratio=glue, attack_ms=25, release_ms=140))
        x = np.tanh(x * 1.15) / 1.15
        for _ in range(3):
            y = limit(x * 10 ** ((target - lufs(x)) / 20))
            x = y
        x = x[:, : self.n]
        x *= lin(self.n, (0, 0), (0.006, 1), (self.n / SR - fade, 1), (self.n / SR - 0.01, 0)) ** 1.3
        pk = np.abs(x).max()
        x *= min(1, 10 ** (-1 / 20) / pk)
        sf.write(path + ".wav", x.T, SR, subtype="PCM_16")
        self.write_midi(path + ".mid")

    def write_midi(self, path):
        """The notes, one track an instrument, and the drum patterns on channel 10; no effects."""
        mid = mido.MidiFile(ticks_per_beat=480)
        head = mido.MidiTrack(
            [
                mido.MetaMessage("set_tempo", tempo=mido.bpm2tempo(self.bpm)),
                mido.MetaMessage("time_signature", numerator=self.meter, denominator=4),
            ]
        )
        mid.tracks.append(head)
        parts = [(name, notes, prog, None) for name, notes, prog in self.midi]
        if self.hits:
            parts.append(("drums", [(b, 0.2, n, v) for b, n, v in self.hits], 0, 9))
        for name, notes, prog, ch in parts:
            tr = mido.MidiTrack()
            mid.tracks.append(tr)
            tr.append(mido.MetaMessage("track_name", name=name))
            ch = ch if ch is not None else len(mid.tracks) - 2 + (len(mid.tracks) >= 11)
            tr.append(mido.Message("program_change", program=prog, channel=ch))
            last = 0
            ev = sorted(
                [(int(b * 480), 1, m, v) for b, d, m, v in notes]
                + [(int((b + d) * 480) - 2, 0, m, 0) for b, d, m, v in notes]
            )
            for tk, on, m, v in ev:
                tr.append(
                    mido.Message(
                        "note_on" if on else "note_off",
                        note=int(m),
                        velocity=int(np.clip(v, 0, 127)),
                        channel=ch,
                        time=max(0, tk - last),
                    )
                )
                last = max(last, tk)
        mid.save(path)
