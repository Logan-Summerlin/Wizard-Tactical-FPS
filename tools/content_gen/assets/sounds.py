"""Synthesised placeholder sound effects (content/sounds/**/*.wav) and
content/sounds/sounds.gdf.

All files are 16-bit PCM mono at 44100 Hz, except a few deliberately at
22050 Hz for period crunch (PROJECT_PLAN 12.3). Every file is peak-normalised
to -1 dBFS; perceived level is matched per sound with gentle saturation and
the 'volume' field in sounds.gdf (see dsp.master).

Loops are synthesised with circular operations only (FFT-shaped noise,
integer-cycle modulation, wrapped event placement), so the whole file loops
seamlessly: loop start = first sample, loop end = last sample.

School identities (PROJECT_PLAN 12.2): fire roars and whooshes, storm cracks
and zaps; casts carry near and far layers.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

import numpy as np

from . import common as C
from . import dsp as D

SR = 44100
SR_LO = 22050


@dataclass(frozen=True)
class SoundSpec:
    path: str            # relative to content/sounds, no extension
    sr: int
    loop: bool
    audible: int         # units; 0 = 2D / local only (UI)
    klass: str           # footstep | spell | world | ui | voice
    priority: int        # 0..10, higher = more important (stolen last)
    target: float        # perceived loudness target (LUFS-like, max momentary)
    func: Callable
    variant: int = 0


# ===========================================================================
# helpers
# ===========================================================================

def _n(sr, seconds):
    return int(round(sr * seconds))


def _click(rng, sr, n, t0, fc, q, tau, amp=1.0):
    """Short filtered noise click at t0."""
    m = _n(sr, max(0.004, tau * 6))
    burst = rng.standard_normal(m) * np.exp(-D.tvec(m, sr) / tau)
    burst = D.biquad(burst, "bandpass", fc, sr, q)
    out = np.zeros(n)
    return D.place(out, burst * amp, _n(sr, t0))


def _thump(sr, n, t0, f0, f1, tau, amp=1.0):
    m = n - _n(sr, t0)
    if m <= 0:
        return np.zeros(n)
    t = D.tvec(m, sr)
    f = f1 + (f0 - f1) * np.exp(-t / (tau * 0.6))
    body = np.sin(2 * np.pi * np.cumsum(f) / sr) * np.exp(-t / tau)
    body *= np.clip(t / 0.002, 0, 1)
    out = np.zeros(n)
    out[n - m:] = body * amp
    return out


def _crackles(rng, sr, n, rate, t0, t1, lo, hi, tau=0.004, amp=1.0, circular=False):
    out = np.zeros(n)
    m = _n(sr, tau * 8)
    for idx, a in D.impulse_train(rng, n, sr, rate, t0, t1, circular):
        pop = rng.standard_normal(m) * np.exp(-D.tvec(m, sr) / (tau * rng.uniform(0.5, 1.5)))
        D.place(out, pop * a, idx, circular)
    if circular:
        return D.fft_band(out, sr, lo, hi) * amp
    return D.padded_fft_band(out, sr, lo, hi) * amp


def _periodic_mod(rng, n, cycles, depth):
    """Smooth periodic modulation with integer cycle counts (loop-safe)."""
    t = np.arange(n) / n
    m = np.zeros(n)
    for c in cycles:
        m += np.sin(2 * np.pi * c * t + rng.uniform(0, 2 * np.pi)) / len(cycles)
    return 1.0 + depth * m


def _circular_lowfreq_noise(rng, n, sr, hi_hz):
    x = D.shaped_noise(rng, n, sr, lambda f: np.where((f > 0) & (f <= hi_hz), 1.0, 0.0))
    return x / (np.max(np.abs(x)) + 1e-9)


# ===========================================================================
# player
# ===========================================================================

def footstep_stone(rng, sr, variant):
    n = _n(sr, 0.24)
    heel_fc = 1800 + 350 * variant + rng.uniform(-150, 150)
    toe_t = rng.uniform(0.030, 0.055)
    x = _click(rng, sr, n, 0.0, heel_fc, 1.1, 0.010, 1.0)
    x += _click(rng, sr, n, toe_t, heel_fc * rng.uniform(1.3, 1.7), 1.4, 0.007, rng.uniform(0.45, 0.7))
    x += _thump(sr, n, 0.0, rng.uniform(120, 150), 80, 0.022, 0.7)
    x += _crackles(rng, sr, n, 700, 0.0, 0.09, 2500, 9000, 0.0015, 0.35)
    grit = rng.standard_normal(n) * D.exp_env(sr, n, 0.004, 0.035, t0=toe_t * 0.5)
    x += D.padded_fft_band(grit, sr, 1500, 7000) * 0.25
    return D.fade_edges(x, sr)


def footstep_wood(rng, sr, variant):
    n = _n(sr, 0.30)
    f0 = 150 + 30 * variant + rng.uniform(-10, 10)
    x = np.zeros(n)
    for ratio, tau, amp in ((1.0, 0.07, 1.0), (2.31, 0.045, 0.6), (3.93, 0.03, 0.35), (5.62, 0.018, 0.25)):
        x += D.damped_sine(f0 * ratio, tau, sr, n, 0.0, phase=rng.uniform(0, 6.28)) * amp
    x *= np.clip(D.tvec(n, sr) / 0.0015, 0, 1)
    x += _click(rng, sr, n, 0.0, 2600, 0.9, 0.004, 0.8)
    x += _click(rng, sr, n, rng.uniform(0.03, 0.05), 3200, 1.2, 0.004, 0.4)
    hollow = rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.03)
    x += D.biquad(hollow, "bandpass", 480 + 40 * variant, sr, 3.0) * 0.8
    return D.fade_edges(x, sr)


def jump(rng, sr, variant):
    n = _n(sr, 0.40)
    x = _click(rng, sr, n, 0.0, 2200, 1.0, 0.008, 0.6)
    x += _thump(sr, n, 0.0, 110, 70, 0.03, 0.5)
    whoosh = rng.standard_normal(n) * D.env_points([(0, 0), (0.06, 1.0), (0.4, 0.0)], sr, n, 1.6)
    fc = 700 + 2200 * D.env_points([(0, 0), (0.08, 1.0), (0.4, 0.3)], sr, n)
    x += D.svf(whoosh, fc, sr, 1.2, "band") * 0.9
    rustle = _crackles(rng, sr, n, 260, 0.02, 0.3, 1800, 6000, 0.003, 0.3)
    return D.fade_edges(x + rustle, sr)


def land(rng, sr, variant):
    n = _n(sr, 0.45)
    x = _thump(sr, n, 0.0, 75, 45, 0.07, 1.0)
    burst = rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.05)
    x += D.padded_fft_band(burst, sr, 60, 700) * 0.6
    x += _click(rng, sr, n, 0.0, 2000, 1.0, 0.008, 0.5)
    x += _click(rng, sr, n, 0.018, 2300, 1.0, 0.008, 0.4)
    cloth = rng.standard_normal(n) * D.env_points([(0, 0), (0.02, 0.5), (0.25, 0.0)], sr, n)
    x += D.padded_fft_band(cloth, sr, 900, 4000) * 0.3
    return D.fade_edges(x, sr)


def land_hard(rng, sr, variant):
    n = _n(sr, 0.65)
    x = _thump(sr, n, 0.0, 62, 34, 0.11, 1.0)
    burst = rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.08)
    x += D.padded_fft_band(burst, sr, 40, 900) * 0.8
    x += _crackles(rng, sr, n, 900, 0.0, 0.12, 1200, 6000, 0.002, 0.6)
    for _ in range(5):
        t0 = rng.uniform(0.01, 0.18)
        x += D.damped_sine(rng.uniform(2200, 5200), rng.uniform(0.02, 0.05), sr, n, t0) * rng.uniform(0.1, 0.25)
    x += _click(rng, sr, n, 0.0, 1800, 0.8, 0.01, 0.6)
    return D.fade_edges(D.soft_clip(x, 1.6), sr)


def hurt(rng, sr, variant):
    """Damage-taken grunt: falling glottal pulse train through vowel formants."""
    n = _n(sr, 0.5)
    t = D.tvec(n, sr)
    f0 = 158 - 48 * np.clip(t / 0.35, 0, 1) + 3 * np.sin(2 * np.pi * 31 * t)
    f0 *= 1.0 + 0.012 * D.padded_fft_band(rng.standard_normal(n), sr, None, 40)
    src = D.saw(f0, sr, n)
    src = D.biquad(src, "lowpass", 3000, sr)
    env = D.env_points([(0, 0), (0.025, 1.0), (0.12, 0.85), (0.3, 0.45), (0.5, 0.0)], sr, n)
    breath = rng.standard_normal(n) * 0.35
    excite = (src + breath) * env
    voice = np.zeros(n)
    for fc, q, g in ((680, 5.0, 1.0), (1120, 6.0, 0.7), (2550, 8.0, 0.35), (3400, 9.0, 0.15)):
        voice += D.biquad(excite, "bandpass", fc, sr, q) * g
    hit = _thump(sr, n, 0.0, 140, 90, 0.025, 0.5)
    return D.fade_edges(voice * 2.2 + hit, sr)


# ===========================================================================
# spells
# ===========================================================================

def fireball_cast(rng, sr, variant):
    n = _n(sr, 0.85)
    t = D.tvec(n, sr)
    noise = rng.standard_normal(n)
    fc = 300 + 2600 * D.env_points([(0, 0), (0.22, 1.0), (0.85, 0.15)], sr, n, 1.3)
    whoosh = D.svf(noise, fc, sr, 1.4, "band") * D.env_points([(0, 0), (0.05, 0.6), (0.16, 1.0), (0.85, 0.0)], sr, n, 1.5)
    roar = D.padded_fft_band(rng.standard_normal(n), sr, 50, 420)
    roar *= (1.0 + 0.5 * np.sin(2 * np.pi * 27 * t + rng.uniform(0, 6))) * D.env_points([(0, 0), (0.04, 1.0), (0.3, 0.7), (0.85, 0.0)], sr, n)
    fwump = _thump(sr, n, 0.0, 150, 55, 0.08, 0.8)
    crack = _crackles(rng, sr, n, 45, 0.08, 0.6, 1800, 7000, 0.003, 0.5)
    x = whoosh * 1.1 + roar * 0.8 + fwump + crack
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.05)


def fireball_loop(rng, sr, variant):
    n = _n(sr, 2.0)
    roar = D.pink(rng, n, sr, 60, 900)
    roar *= _periodic_mod(rng, n, (7, 13, 29), 0.35)
    body = D.fft_band(D.white(rng, n), sr, 300, 2200) * 0.35 * _periodic_mod(rng, n, (5, 11), 0.4)
    hiss = D.fft_band(D.white(rng, n), sr, 3000, 9000) * 0.12
    crack = _crackles(rng, sr, n, 9, 0.0, 2.0, 1500, 8000, 0.003, 1.2, circular=True)
    return roar + body + hiss + crack


def fireball_explode(rng, sr, variant):
    n = _n(sr, 1.9)
    t = D.tvec(n, sr)
    boom = _thump(sr, n, 0.0, 80, 30, 0.32, 1.0)
    boom += _thump(sr, n, 0.0, 45, 24, 0.45, 0.6)
    noise = rng.standard_normal(n)
    cutoff = 200 + 6500 * np.exp(-t / 0.18)
    blast = D.svf(noise, cutoff, sr, 0.8, "low") * D.exp_env(sr, n, 0.003, 0.30)
    crack = _click(rng, sr, n, 0.0, 3500, 0.5, 0.004, 1.2)
    tail = D.padded_fft_band(rng.standard_normal(n), sr, 150, 1500) * D.env_points(
        [(0, 0), (0.08, 0.6), (0.5, 0.35), (1.9, 0.0)], sr, n)
    tail *= 1.0 + 0.4 * np.sin(2 * np.pi * 9 * t)
    crackle = _crackles(rng, sr, n, 40, 0.05, 1.5, 1500, 8000, 0.003, 0.6) * np.exp(-t / 0.6)
    x = boom * 1.1 + blast * 1.2 + crack + tail * 0.5 + crackle
    return D.fade_edges(D.soft_clip(x, 2.0), sr, fade_out=0.1)


def storm_cast(rng, sr, variant):
    n = _n(sr, 0.65)
    t = D.tvec(n, sr)
    crack = rng.standard_normal(n) * D.exp_env(sr, n, 0.0003, 0.006)
    crack = D.biquad(crack, "highpass", 1200, sr) * 1.6
    snap = _click(rng, sr, n, 0.0, 5000, 0.6, 0.002, 1.0)
    # FM zap: carrier ~110 Hz falling, harmonic-rich, index sweeping down
    fc = 165 * (1.0 + 0.6 * np.exp(-t / 0.05))
    index = 1.0 + 9.0 * np.exp(-t / 0.12)
    mod = np.sin(2 * np.pi * np.cumsum(fc * 3.5) / sr)
    zap = np.sin(2 * np.pi * np.cumsum(fc) / sr + index * mod)
    zap = D.biquad(zap, "highpass", 180, sr) * D.env_points([(0, 0), (0.004, 1.0), (0.15, 0.6), (0.45, 0.0)], sr, n)
    gate = D.sample_hold(rng, n, sr, 60, 240)
    sizzle = D.biquad(rng.standard_normal(n), "highpass", 3500, sr) * gate * D.exp_env(sr, n, 0.005, 0.12)
    buzz = np.sign(np.sin(2 * np.pi * 60 * t)) * rng.standard_normal(n) * 0.3 * D.exp_env(sr, n, 0.01, 0.1)
    x = crack + snap + zap * 0.8 + sizzle * 0.7 + D.biquad(buzz, "bandpass", 1600, sr, 0.8) * 0.6
    return D.fade_edges(D.soft_clip(x, 1.5), sr, fade_out=0.05)


def storm_cast_far(rng, sr, variant):
    n = _n(sr, 1.8)
    x = np.zeros(n)
    noise = D.brown(rng, n + _n(sr, 0.5), sr, 25, 500)[:n]
    env = D.env_points([(0, 0), (0.02, 0.9), (0.12, 0.5), (1.8, 0.0)], sr, n)
    for _ in range(5):
        t0 = rng.uniform(0.05, 0.9)
        env += D.exp_env(sr, n, rng.uniform(0.04, 0.12), rng.uniform(0.1, 0.35), t0) * rng.uniform(0.3, 0.7)
    x += noise * env
    first = rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.03)
    x += D.padded_fft_band(first, sr, 80, 900) * 0.6
    x = D.padded_fft_band(x, sr, 30, 700)
    return D.fade_edges(D.soft_clip(x, 1.4), sr, fade_out=0.2)


def bolt_impact(rng, sr, variant):
    n = _n(sr, 0.42)
    t = D.tvec(n, sr)
    crack = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0003, 0.008), "highpass", 1500, sr)
    gate = D.sample_hold(rng, n, sr, 80, 300)
    sizzle = D.biquad(rng.standard_normal(n), "highpass", 2800, sr) * gate * D.exp_env(sr, n, 0.002, 0.09)
    fc = 240 * (1.0 + 1.5 * np.exp(-t / 0.03))
    zap = np.sin(2 * np.pi * np.cumsum(fc) / sr + 5 * np.exp(-t / 0.05) * np.sin(2 * np.pi * np.cumsum(fc * 2.7) / sr))
    zap *= D.exp_env(sr, n, 0.002, 0.06)
    thud = _thump(sr, n, 0.0, 120, 70, 0.04, 0.5)
    x = crack * 1.3 + sizzle + zap * 0.6 + thud
    return D.fade_edges(D.soft_clip(x, 1.4), sr, fade_out=0.04)


def dryfire(rng, sr, variant):
    n = _n(sr, 0.2)
    t = D.tvec(n, sr)
    click = _click(rng, sr, n, 0.0, 1500, 1.2, 0.004, 1.0)
    puff = D.padded_fft_band(rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.03), sr, 200, 2000) * 0.5
    blip = np.sin(2 * np.pi * np.cumsum(900 - 500 * np.clip(t / 0.12, 0, 1)) / sr) * D.exp_env(sr, n, 0.003, 0.05)
    return D.fade_edges(click + puff + blip * 0.35, sr, fade_out=0.03)


# ===========================================================================
# world
# ===========================================================================

def door_move(rng, sr, variant):
    n = _n(sr, 2.0)
    rumble = D.brown(rng, n, sr, 30, 380) * _periodic_mod(rng, n, (3, 5), 0.25)
    grind = D.fft_band(D.white(rng, n), sr, 280, 1300) * _periodic_mod(rng, n, (4, 9, 17), 0.6) * 0.5
    scrape_env = np.clip(_periodic_mod(rng, n, (2, 6), 1.0) - 1.0, 0, None)
    scrape = D.fft_band(D.white(rng, n), sr, 1500, 4500) * scrape_env * 0.35
    grit = _crackles(rng, sr, n, 25, 0.0, 2.0, 800, 5000, 0.002, 0.5, circular=True)
    return rumble + grind + scrape + grit


def door_stop(rng, sr, variant):
    n = _n(sr, 0.75)
    x = _thump(sr, n, 0.0, 72, 48, 0.13, 1.0)
    for ratio, tau, amp in ((1.0, 0.09, 0.6), (2.4, 0.05, 0.35), (4.1, 0.03, 0.2)):
        x += D.damped_sine(110 * ratio, tau, sr, n, 0.0) * amp
    for f, tau in ((910, 0.08), (1433, 0.06), (2207, 0.05), (3120, 0.03)):
        x += D.damped_sine(f, tau, sr, n, 0.03) * 0.18
    x += _click(rng, sr, n, 0.0, 1200, 0.7, 0.01, 0.7)
    x += D.padded_fft_band(rng.standard_normal(n) * D.exp_env(sr, n, 0.002, 0.06), sr, 60, 1200) * 0.5
    return D.fade_edges(D.soft_clip(x, 1.5), sr, fade_out=0.05)


def plat_move(rng, sr, variant):
    dur = 1.5
    n = _n(sr, dur)
    t = np.arange(n) / sr
    hum = np.zeros(n)
    for k, amp in ((83, 1.0), (166, 0.5), (249, 0.25), (332, 0.12)):   # integer cycles per loop
        hum += np.sin(2 * np.pi * k * t / dur) * amp
    hum *= _periodic_mod(rng, n, (3,), 0.15)
    clicks = np.zeros(n)
    for i in range(12):
        idx = int(i * n / 12)
        snip_n = _n(sr, 0.05)
        st = D.tvec(snip_n, sr)
        snip = (np.sin(2 * np.pi * 2300 * st) * 0.6 + rng.standard_normal(snip_n) * 0.5) * np.exp(-st / 0.008)
        D.place(clicks, snip * rng.uniform(0.7, 1.0), idx, circular=True)
    chain = D.fft_band(D.white(rng, n), sr, 2000, 5500) * (0.5 + 0.5 * _circular_lowfreq_noise(rng, n, sr, 12.0)) * 0.25
    grind = D.brown(rng, n, sr, 40, 600) * 0.6
    return hum * 0.5 + D.fft_band(clicks, sr, 400, None) * 0.8 + chain + grind


def torch_loop(rng, sr, variant):
    n = _n(sr, 3.0)
    hiss = D.pink(rng, n, sr, 300, 4500) * 0.3 * _periodic_mod(rng, n, (2, 5, 11), 0.35)
    flutter = D.brown(rng, n, sr, 60, 260) * 0.5 * _periodic_mod(rng, n, (7, 19), 0.5)
    pops = _crackles(rng, sr, n, 14, 0.0, 3.0, 900, 7000, 0.0025, 1.6, circular=True)
    snaps = _crackles(rng, sr, n, 2.5, 0.0, 3.0, 600, 4000, 0.006, 1.4, circular=True)
    return hiss + flutter + pops + snaps


def wind_loop(rng, sr, variant):
    n = _n(sr, 6.0)
    low = D.fft_band(D.white(rng, n), sr, 60, 500) * _periodic_mod(rng, n, (1, 2, 3), 0.7)
    mid = D.fft_band(D.white(rng, n), sr, 300, 1400) * 0.6 * _periodic_mod(rng, n, (1, 3, 4), 0.85)
    whistle_a = D.fft_filter(D.white(rng, n), sr, lambda f: np.exp(-((f - 720) / 30.0) ** 2)) * 0.6
    whistle_b = D.fft_filter(D.white(rng, n), sr, lambda f: np.exp(-((f - 940) / 36.0) ** 2)) * 0.5
    ga = np.clip(_periodic_mod(rng, n, (1, 2), 1.0) - 0.9, 0, None)
    gb = np.clip(_periodic_mod(rng, n, (2, 3), 1.0) - 1.0, 0, None)
    return low + mid + whistle_a * ga + whistle_b * gb


def water_splash(rng, sr, variant):
    n = _n(sr, 0.95)
    t = D.tvec(n, sr)
    splash = D.svf(rng.standard_normal(n), 900 + 5000 * np.exp(-t / 0.08), sr, 0.9, "low")
    splash = D.biquad(splash, "highpass", 300, sr) * D.exp_env(sr, n, 0.004, 0.14)
    bubbles = np.zeros(n)
    for _ in range(28):
        t0 = min(0.85, rng.exponential(0.18))
        f = rng.uniform(450, 1800) * (1.0 if t0 < 0.3 else 1.5)
        bubbles += D.damped_sine(f, rng.uniform(0.015, 0.05), sr, n, t0, chirp=rng.uniform(4, 9)) * rng.uniform(0.1, 0.45)
    drops = _crackles(rng, sr, n, 30, 0.2, 0.8, 2000, 7000, 0.002, 0.25)
    thump = _thump(sr, n, 0.0, 110, 60, 0.05, 0.5)
    return D.fade_edges(splash * 1.2 + bubbles + drops + thump, sr, fade_out=0.05)


# ===========================================================================
# UI
# ===========================================================================

def ui_click(rng, sr, variant):
    n = _n(sr, 0.07)
    x = _click(rng, sr, n, 0.0, 4000, 0.8, 0.0015, 0.8)
    x += D.damped_sine(3000, 0.012, sr, n) * 0.5
    x += D.damped_sine(1250, 0.015, sr, n) * 0.4
    return D.fade_edges(x, sr, fade_out=0.01)


def ui_hitmarker(rng, sr, variant):
    n = _n(sr, 0.15)
    x = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0002, 0.003), "highpass", 3000, sr)
    x += D.damped_sine(2800, 0.03, sr, n) * 0.6
    x += D.damped_sine(4120, 0.022, sr, n) * 0.4
    return D.fade_edges(x, sr, fade_out=0.02)


def ui_headshot(rng, sr, variant):
    n = _n(sr, 0.4)
    crack = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0002, 0.005), "highpass", 1800, sr) * 1.4
    ring = np.zeros(n)
    for f, tau, amp in ((1910, 0.14, 0.5), (3310, 0.11, 0.4), (5120, 0.08, 0.3), (7230, 0.05, 0.2)):
        ring += D.damped_sine(f, tau, sr, n, 0.002) * amp
    thunk = _thump(sr, n, 0.0, 220, 150, 0.03, 0.6)
    return D.fade_edges(crack + ring + thunk, sr, fade_out=0.03)


def _fm_bell(sr, n, f, t0, tau, amp=1.0):
    m = n - _n(sr, t0)
    t = D.tvec(m, sr)
    index = 2.5 * np.exp(-t / (tau * 0.5))
    y = np.sin(2 * np.pi * f * t + index * np.sin(2 * np.pi * f * 1.4 * t)) * np.exp(-t / tau)
    y *= np.clip(t / 0.002, 0, 1)
    out = np.zeros(n)
    out[n - m:] = y * amp
    return out


def ui_kill_confirm(rng, sr, variant):
    n = _n(sr, 0.65)
    x = _fm_bell(sr, n, 880.0, 0.0, 0.18, 0.8)
    x += _fm_bell(sr, n, 1318.5, 0.11, 0.3, 1.0)
    x += _fm_bell(sr, n, 2637.0, 0.11, 0.12, 0.15)
    return D.fade_edges(x, sr, fade_out=0.05)


def ui_ward_break(rng, sr, variant):
    n = _n(sr, 0.85)
    x = np.zeros(n)
    for t0, f in ((0.0, 2093.0), (0.06, 1568.0), (0.13, 1175.0)):
        for ratio, tau, amp in ((1.0, 0.22, 0.6), (2.76, 0.12, 0.3), (5.40, 0.07, 0.2)):
            x += D.damped_sine(f * ratio, tau, sr, n, t0, phase=rng.uniform(0, 6.28)) * amp
    shatter = _crackles(rng, sr, n, 700, 0.0, 0.3, 4000, 12000, 0.0015, 0.9) * D.exp_env(sr, n, 0.001, 0.15)
    whump = _thump(sr, n, 0.0, 160, 90, 0.06, 0.7)
    return D.fade_edges(x + shatter + whump, sr, fade_out=0.05)


# ===========================================================================
# Sunder: objectives and round flow (MVP M3, temporary art)
# ===========================================================================

def ui_buy(rng, sr, variant):
    n = _n(sr, 0.3)
    x = _click(rng, sr, n, 0.0, 5000, 0.6, 0.001, 0.6)
    x += _fm_bell(sr, n, 1568.0, 0.0, 0.08, 0.5)
    x += _fm_bell(sr, n, 2093.0, 0.05, 0.1, 0.6)
    return D.fade_edges(x, sr, fade_out=0.03)


def ui_round_start(rng, sr, variant):
    n = _n(sr, 0.9)
    x = _fm_bell(sr, n, 523.25, 0.0, 0.25, 0.7)
    x += _fm_bell(sr, n, 783.99, 0.18, 0.35, 0.8)
    return D.fade_edges(x, sr, fade_out=0.08)


def ui_round_win(rng, sr, variant):
    n = _n(sr, 1.3)
    x = np.zeros(n)
    for t0, f in ((0.0, 523.25), (0.14, 659.25), (0.28, 783.99), (0.42, 1046.5)):
        x += _fm_bell(sr, n, f, t0, 0.4, 0.6)
    return D.fade_edges(x, sr, fade_out=0.1)


def ui_round_lose(rng, sr, variant):
    n = _n(sr, 1.3)
    x = np.zeros(n)
    for t0, f in ((0.0, 659.25), (0.18, 523.25), (0.36, 392.0)):
        x += _fm_bell(sr, n, f, t0, 0.45, 0.6)
    x += _thump(sr, n, 0.36, 90, 50, 0.25, 0.4)
    return D.fade_edges(x, sr, fade_out=0.1)


def objective_planted(rng, sr, variant):
    n = _n(sr, 1.6)
    x = _thump(sr, n, 0.0, 120, 40, 0.4, 1.0)
    for ratio, tau, amp in ((1.0, 0.8, 0.5), (1.5, 0.6, 0.35), (2.02, 0.4, 0.25)):
        x += D.damped_sine(220.0 * ratio, tau, sr, n, 0.02, chirp=-2.0) * amp
    x += _crackles(rng, sr, n, 200, 0.0, 0.6, 1500, 6000, 0.003, 0.4)
    return D.fade_edges(x, sr, fade_out=0.1)


def objective_rift_pulse(rng, sr, variant):
    n = _n(sr, 0.35)
    x = D.damped_sine(330.0, 0.12, sr, n, 0.0, chirp=-3.0) * 0.8
    x += D.damped_sine(990.0, 0.05, sr, n, 0.0) * 0.3
    x += _thump(sr, n, 0.0, 80, 50, 0.08, 0.5)
    return D.fade_edges(x, sr, fade_out=0.03)


def objective_sealed(rng, sr, variant):
    n = _n(sr, 1.4)
    x = np.zeros(n)
    for t0, f in ((0.0, 880.0), (0.1, 1174.66), (0.2, 1760.0)):
        x += _fm_bell(sr, n, f, t0, 0.5, 0.5)
    hiss = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.05, 0.5), "lowpass", 2500, sr) * 0.3
    return D.fade_edges(x + hiss, sr, fade_out=0.1)


def objective_erupt(rng, sr, variant):
    n = _n(sr, 2.5)
    boom = _thump(sr, n, 0.0, 70, 28, 0.9, 1.2)
    rumble = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.01, 1.2), "lowpass", 400, sr) * 1.2
    debris = _crackles(rng, sr, n, 900, 0.05, 1.8, 800, 6000, 0.004, 0.6)
    return D.fade_edges(boom + rumble + debris, sr, fade_out=0.2)


def objective_seed_pickup(rng, sr, variant):
    n = _n(sr, 0.5)
    x = _fm_bell(sr, n, 659.25, 0.0, 0.15, 0.6)
    x += _fm_bell(sr, n, 987.77, 0.07, 0.25, 0.7)
    return D.fade_edges(x, sr, fade_out=0.04)


def world_item_pickup(rng, sr, variant):
    n = _n(sr, 0.25)
    x = _click(rng, sr, n, 0.0, 2500, 0.8, 0.002, 0.7)
    x += _thump(sr, n, 0.0, 260, 180, 0.04, 0.5)
    x += D.damped_sine(1700, 0.03, sr, n, 0.03) * 0.3
    return D.fade_edges(x, sr, fade_out=0.02)


# ===========================================================================
# arsenal (MVP M2; temporary sounds until Phase 3)
# ===========================================================================

def player_spawn(rng, sr, variant):
    n = _n(sr, 0.9)
    t = D.tvec(n, sr)
    shimmer = D.fft_band(rng.standard_normal(n), sr, 2500, 9000)
    shimmer *= D.env_points([(0, 0), (0.08, 1.0), (0.9, 0.0)], sr, n, 1.6) * 0.4
    rise = np.sin(2 * np.pi * np.cumsum(330 + 330 * np.clip(t / 0.4, 0, 1)) / sr)
    rise *= D.env_points([(0, 0), (0.05, 0.7), (0.5, 0.4), (0.9, 0.0)], sr, n)
    x = shimmer + rise * 0.5 + _fm_bell(sr, n, 880.0, 0.35, 0.3, 0.4)
    return D.fade_edges(x, sr, fade_out=0.05)


def _arcane_zap(rng, sr, n, f0, f1, tau, index):
    t = D.tvec(n, sr)
    f = f1 + (f0 - f1) * np.exp(-t / tau)
    mod = np.sin(2 * np.pi * np.cumsum(f * 2.01) / sr)
    return np.sin(2 * np.pi * np.cumsum(f) / sr + index * np.exp(-t / (tau * 2)) * mod)


def hex_cast(rng, sr, variant):
    n = _n(sr, 0.4)
    zap = _arcane_zap(rng, sr, n, 1400, 380, 0.04, 4.0) * D.exp_env(sr, n, 0.002, 0.08)
    hiss = D.biquad(rng.standard_normal(n), "bandpass", 3200, sr, 1.2) * D.exp_env(sr, n, 0.001, 0.05)
    x = zap * 0.8 + hiss * 0.6 + _click(rng, sr, n, 0.0, 2200, 0.9, 0.002, 0.7)
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.04)


def warden_cast(rng, sr, variant):
    n = _n(sr, 0.5)
    zap = _arcane_zap(rng, sr, n, 900, 260, 0.05, 3.0) * D.exp_env(sr, n, 0.002, 0.1)
    x = zap * 0.8 + _thump(sr, n, 0.0, 180, 90, 0.06, 0.6)
    x += _fm_bell(sr, n, 620.0, 0.0, 0.12, 0.25)
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.05)


def darts_cast(rng, sr, variant):
    n = _n(sr, 0.3)
    x = np.zeros(n)
    for k in range(3):
        t0 = 0.015 * k
        x += _click(rng, sr, n, t0, 4200 - 600 * k, 1.5, 0.003, 0.7)
        m = n - _n(sr, t0)
        zip_ = D.biquad(rng.standard_normal(m), "bandpass", 2600 + 500 * k, sr, 3.0)
        D.place(x, zip_ * D.exp_env(sr, m, 0.001, 0.04) * 0.5, _n(sr, t0))
    return D.fade_edges(D.soft_clip(x, 1.2), sr, fade_out=0.03)


def crossbow_cast(rng, sr, variant):
    n = _n(sr, 0.35)
    thunk = _thump(sr, n, 0.0, 240, 120, 0.03, 0.8)
    string = D.damped_sine(180, 0.06, sr, n) * 0.4
    x = thunk + string + _click(rng, sr, n, 0.0, 1800, 0.8, 0.002, 0.9)
    return D.fade_edges(x, sr, fade_out=0.03)


def frost_cast(rng, sr, variant):
    n = _n(sr, 0.45)
    t = D.tvec(n, sr)
    crackle = _crackles(rng, sr, n, 140, 0.0, 0.25, 3000, 11000, 0.0015, 0.7)
    breath = D.svf(rng.standard_normal(n), 2000 + 3000 * np.exp(-t / 0.1), sr, 1.0, "band")
    breath *= D.exp_env(sr, n, 0.005, 0.12)
    x = crackle + breath * 0.7 + _fm_bell(sr, n, 1760.0, 0.0, 0.08, 0.2)
    return D.fade_edges(D.soft_clip(x, 1.2), sr, fade_out=0.04)


def censer_cast(rng, sr, variant):
    n = _n(sr, 0.7)
    t = D.tvec(n, sr)
    chain = _crackles(rng, sr, n, 40, 0.0, 0.2, 2500, 8000, 0.002, 0.5)
    swing = D.svf(rng.standard_normal(n), 300 + 900 * np.sin(np.pi * np.clip(t / 0.5, 0, 1)), sr, 1.2, "band")
    swing *= D.env_points([(0, 0), (0.15, 1.0), (0.6, 0.0)], sr, n)
    x = chain + swing + _thump(sr, n, 0.05, 140, 60, 0.1, 0.6)
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.05)


def gale_cast(rng, sr, variant):
    n = _n(sr, 0.6)
    t = D.tvec(n, sr)
    fc = 500 + 2500 * D.env_points([(0, 0), (0.1, 1.0), (0.6, 0.2)], sr, n)
    gust = D.svf(rng.standard_normal(n), fc, sr, 0.9, "band")
    gust *= D.env_points([(0, 0), (0.03, 1.0), (0.2, 0.6), (0.6, 0.0)], sr, n, 1.4)
    rumble = D.padded_fft_band(rng.standard_normal(n), sr, 40, 260) * D.exp_env(sr, n, 0.01, 0.15)
    x = gust * 1.2 + rumble * 0.6
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.05)


def bow_release(rng, sr, variant):
    n = _n(sr, 0.4)
    twang = D.damped_sine(110, 0.09, sr, n, chirp=-0.2) + D.damped_sine(220, 0.05, sr, n) * 0.4
    swish = D.biquad(rng.standard_normal(n), "bandpass", 1800, sr, 1.5) * D.exp_env(sr, n, 0.004, 0.05)
    x = twang * 0.8 + swish * 0.5 + _click(rng, sr, n, 0.0, 1200, 0.9, 0.002, 0.5)
    return D.fade_edges(x, sr, fade_out=0.04)


def lancet_cast(rng, sr, variant):
    n = _n(sr, 0.5)
    t = D.tvec(n, sr)
    crack = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0002, 0.004), "highpass", 2500, sr) * 1.5
    beam = _arcane_zap(rng, sr, n, 2600, 700, 0.02, 6.0) * D.exp_env(sr, n, 0.001, 0.07)
    ring = np.sin(2 * np.pi * 2100 * t) * D.exp_env(sr, n, 0.001, 0.15) * 0.2
    x = crack + beam * 0.7 + ring
    return D.fade_edges(D.soft_clip(x, 1.4), sr, fade_out=0.05)


def lancet_cast_far(rng, sr, variant):
    n = _n(sr, 1.2)
    x = D.brown(rng, n, sr, 40, 900) * D.env_points([(0, 0), (0.01, 1.0), (0.1, 0.4), (1.2, 0.0)], sr, n)
    x += D.padded_fft_band(rng.standard_normal(n) * D.exp_env(sr, n, 0.001, 0.02), sr, 200, 2000) * 0.5
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.15)


def chain_loop(rng, sr, variant):
    n = _n(sr, 1.0)
    sizzle = D.fft_band(D.white(rng, n), sr, 2500, 9000) * _periodic_mod(rng, n, (7, 13, 31), 0.6)
    t = np.arange(n) / sr
    hum = np.sign(np.sin(2 * np.pi * 120 * t)) * 0.25 + np.sin(2 * np.pi * 240 * t) * 0.2
    hum = D.fft_band(hum, sr, 100, 3000)
    crack = _crackles(rng, sr, n, 25, 0.0, 1.0, 1500, 9000, 0.002, 0.8, circular=True)
    return sizzle * 0.6 + hum + crack


def void_cast(rng, sr, variant):
    n = _n(sr, 0.9)
    t = D.tvec(n, sr)
    boom = _thump(sr, n, 0.0, 120, 35, 0.2, 1.0)
    suck = D.svf(rng.standard_normal(n), 3000 * np.exp(-t / 0.15) + 150, sr, 1.5, "band")
    suck *= D.env_points([(0, 1.0), (0.4, 0.3), (0.9, 0.0)], sr, n)
    tone = _arcane_zap(rng, sr, n, 300, 55, 0.12, 5.0) * D.exp_env(sr, n, 0.002, 0.25)
    x = boom + suck * 0.6 + tone * 0.7
    return D.fade_edges(D.soft_clip(x, 1.5), sr, fade_out=0.08)


def void_cast_far(rng, sr, variant):
    n = _n(sr, 1.8)
    x = D.brown(rng, n, sr, 25, 400) * D.env_points([(0, 0), (0.02, 1.0), (0.2, 0.5), (1.8, 0.0)], sr, n)
    x += _thump(sr, n, 0.0, 70, 30, 0.4, 0.7)
    return D.fade_edges(D.soft_clip(x, 1.4), sr, fade_out=0.2)


# ===========================================================================
# Ashford Keep temporary audio (MVP M7): far cast layers, the dagger, the
# utilities, the plant and Seal chants
# ===========================================================================

def _far_layer(rng, sr, lo, hi, dur, boom=0.0):
    """The distant layer of a cast: the near sound's band, dulled and smeared
    by distance, with an optional low thump (heard beyond the near layer)."""
    n = _n(sr, dur)
    x = D.brown(rng, n, sr, lo, hi) * D.env_points([(0, 0), (0.015, 1.0), (dur * 0.2, 0.45), (dur, 0.0)], sr, n)
    if boom:
        x += _thump(sr, n, 0.0, 110, 45, dur * 0.2, boom)
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=dur * 0.12)


def hex_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 200, 1600, 0.8)


def warden_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 120, 1100, 0.8, boom=0.3)


def frost_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 400, 2400, 0.8)


def censer_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 60, 900, 1.0, boom=0.4)


def gale_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 60, 700, 1.0)


def bow_release_far(rng, sr, variant):
    return _far_layer(rng, sr, 150, 1200, 0.6)


def fireball_cast_far(rng, sr, variant):
    return _far_layer(rng, sr, 40, 700, 1.2, boom=0.6)


def dagger_swing(rng, sr, variant):
    n = _n(sr, 0.3)
    t = D.tvec(n, sr)
    whoosh = D.svf(rng.standard_normal(n), 900 + 2600 * np.sin(np.pi * np.clip(t / 0.18, 0, 1)), sr, 1.4, "band")
    whoosh *= D.env_points([(0, 0), (0.06, 1.0), (0.2, 0.0)], sr, n, 1.3)
    ring = D.damped_sine(3400, 0.04, sr, n, 0.02) * 0.15
    return D.fade_edges(whoosh + ring, sr, fade_out=0.03)


def rune_throw(rng, sr, variant):
    n = _n(sr, 0.35)
    t = D.tvec(n, sr)
    swish = D.svf(rng.standard_normal(n), 600 + 1800 * np.exp(-t / 0.12), sr, 1.1, "band")
    swish *= D.env_points([(0, 0), (0.04, 1.0), (0.3, 0.0)], sr, n)
    flap = _crackles(rng, sr, n, 60, 0.0, 0.15, 800, 4000, 0.003, 0.4)
    return D.fade_edges(swish + flap, sr, fade_out=0.03)


def fog_burst(rng, sr, variant):
    n = _n(sr, 1.4)
    t = D.tvec(n, sr)
    hiss = D.svf(rng.standard_normal(n), 3500 * np.exp(-t / 0.4) + 400, sr, 0.8, "band")
    hiss *= D.env_points([(0, 0), (0.05, 1.0), (0.4, 0.5), (1.4, 0.0)], sr, n)
    whump = _thump(sr, n, 0.0, 140, 60, 0.12, 0.6)
    return D.fade_edges(hiss + whump, sr, fade_out=0.15)


def sunburst_flash(rng, sr, variant):
    n = _n(sr, 1.0)
    crack = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0002, 0.006), "highpass", 2000, sr) * 1.3
    x = crack
    for f, tau, amp in ((1568.0, 0.5, 0.5), (2349.3, 0.4, 0.4), (3136.0, 0.3, 0.3)):
        x += _fm_bell(sr, n, f, 0.0, tau, amp)
    return D.fade_edges(D.soft_clip(x, 1.2), sr, fade_out=0.08)


def flask_shatter(rng, sr, variant):
    n = _n(sr, 1.2)
    glass = _crackles(rng, sr, n, 900, 0.0, 0.12, 3500, 12000, 0.0015, 1.0) * D.exp_env(sr, n, 0.0005, 0.1)
    t = D.tvec(n, sr)
    roar = D.svf(rng.standard_normal(n), 300 + 1200 * np.exp(-t / 0.3), sr, 0.9, "band")
    roar *= D.env_points([(0, 0), (0.06, 1.0), (0.5, 0.4), (1.2, 0.0)], sr, n)
    x = glass + roar + _thump(sr, n, 0.02, 160, 60, 0.15, 0.7)
    return D.fade_edges(D.soft_clip(x, 1.3), sr, fade_out=0.12)


def thunder_blast(rng, sr, variant):
    n = _n(sr, 1.8)
    crack = D.biquad(rng.standard_normal(n) * D.exp_env(sr, n, 0.0002, 0.01), "highpass", 1200, sr) * 1.4
    boom = _thump(sr, n, 0.0, 90, 30, 0.5, 1.2)
    rumble = D.brown(rng, n, sr, 25, 500) * D.env_points([(0, 0), (0.03, 1.0), (0.6, 0.4), (1.8, 0.0)], sr, n)
    zap = _arcane_zap(rng, sr, n, 2400, 300, 0.03, 5.0) * D.exp_env(sr, n, 0.001, 0.08) * 0.5
    return D.fade_edges(D.soft_clip(crack + boom + rumble + zap, 1.5), sr, fade_out=0.2)


def _chant(rng, sr, root, dur, cycles, bright):
    """A sustained choir-like chant loop: detuned voices on a root and fifth,
    a slow vowel sweep, all with integer cycle counts so the loop is seamless."""
    n = _n(sr, dur)
    t = np.arange(n) / sr
    x = np.zeros(n)
    for ratio, amp in ((1.0, 0.6), (1.5, 0.35), (2.0, 0.25), (3.0, 0.1 * bright)):
        for det in (-1, 1):
            f = round(root * ratio * dur + det * 2) / dur      # whole cycles per loop
            x += np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * amp
    breath = D.fft_band(D.white(rng, n), sr, 600, 4000) * 0.08
    vowel = _periodic_mod(rng, n, cycles, 0.35)
    return (x * vowel + breath) * 0.5


def plant_chant(rng, sr, variant):
    return _chant(rng, sr, 110.0, 4.0, (1, 2, 3), 1.0)


def seal_chant(rng, sr, variant):
    return _chant(rng, sr, 164.81, 4.0, (2, 3, 5), 2.0)


# ===========================================================================
# Archetypes, signatures and minions (MVP M8; temporary sounds)
# ===========================================================================

def barrier_rise(rng, sr, variant):
    n = _n(sr, 0.9)
    t = D.tvec(n, sr)
    shimmer = D.fft_band(rng.standard_normal(n), sr, 2000, 8000) * D.env_points([(0, 0), (0.7, 1.0), (0.9, 0.0)], sr, n)
    rise = np.sin(2 * np.pi * np.cumsum(220 + 440 * np.clip(t / 0.75, 0, 1)) / sr)
    rise *= D.env_points([(0, 0), (0.1, 0.6), (0.75, 1.0), (0.9, 0.0)], sr, n)
    x = shimmer * 0.4 + rise * 0.6 + _fm_bell(sr, n, 660.0, 0.7, 0.2, 0.4)
    return D.fade_edges(x, sr, fade_out=0.05)


def barrier_break(rng, sr, variant):
    n = _n(sr, 1.1)
    glass = _crackles(rng, sr, n, 1200, 0.0, 0.25, 2500, 11000, 0.002, 1.0) * D.exp_env(sr, n, 0.0005, 0.2)
    x = glass
    for f, tau in ((880.0, 0.4), (1318.5, 0.3), (1975.5, 0.2)):
        x += D.damped_sine(f, tau, sr, n, 0.0, chirp=-0.6) * 0.3
    return D.fade_edges(D.soft_clip(x + _thump(sr, n, 0.0, 180, 80, 0.08, 0.5), 1.2), sr, fade_out=0.1)


def hex_mark_cast(rng, sr, variant):
    n = _n(sr, 0.6)
    t = D.tvec(n, sr)
    whisper = D.svf(rng.standard_normal(n), 1800 + 900 * np.sin(2 * np.pi * 9 * t), sr, 3.0, "band")
    whisper *= D.env_points([(0, 0), (0.05, 1.0), (0.45, 0.0)], sr, n)
    zap = _arcane_zap(rng, sr, n, 700, 140, 0.08, 5.0) * D.exp_env(sr, n, 0.002, 0.15)
    return D.fade_edges(D.soft_clip(whisper * 0.7 + zap * 0.7, 1.3), sr, fade_out=0.05)


def hex_mark_hit(rng, sr, variant):
    n = _n(sr, 0.7)
    hiss = D.biquad(rng.standard_normal(n), "highpass", 3000, sr) * D.exp_env(sr, n, 0.002, 0.2)
    sizzle = _crackles(rng, sr, n, 400, 0.0, 0.4, 2000, 9000, 0.002, 0.5)
    tone = D.damped_sine(233.0, 0.3, sr, n, 0.0, chirp=-0.5) * 0.4
    return D.fade_edges(hiss * 0.6 + sizzle + tone, sr, fade_out=0.06)


def _bone_rattle(rng, sr, n, t0, t1, rate, amp):
    return _crackles(rng, sr, n, rate, t0, t1, 900, 5000, 0.004, amp)


def skeleton_rise(rng, sr, variant):
    n = _n(sr, 1.2)
    t = D.tvec(n, sr)
    rattle = _bone_rattle(rng, sr, n, 0.0, 0.9, 90, 0.9)
    groan = D.svf(D.saw(70 + 15 * np.sin(2 * np.pi * 1.5 * t), sr, n), 400 + 300 * np.sin(np.pi * np.clip(t / 1.2, 0, 1)),
                  sr, 2.0, "band")
    groan *= D.env_points([(0, 0), (0.2, 0.8), (0.9, 0.6), (1.2, 0.0)], sr, n)
    earth = D.brown(rng, n, sr, 30, 300) * D.exp_env(sr, n, 0.01, 0.3) * 0.6
    return D.fade_edges(D.soft_clip(rattle + groan + earth, 1.3), sr, fade_out=0.1)


def skeleton_swing(rng, sr, variant):
    n = _n(sr, 0.6)
    t = D.tvec(n, sr)
    creak = D.svf(D.saw(110 + 60 * np.clip(t / 0.4, 0, 1), sr, n), 900, sr, 4.0, "band")
    creak *= D.env_points([(0, 0), (0.05, 0.5), (0.38, 0.7), (0.42, 0.0)], sr, n)
    whoosh = D.svf(rng.standard_normal(n), 500 + 2500 * np.exp(-np.abs(t - 0.45) / 0.05), sr, 1.2, "band")
    whoosh *= D.env_points([(0, 0), (0.38, 0.1), (0.45, 1.0), (0.6, 0.0)], sr, n)
    return D.fade_edges(creak * 0.6 + whoosh, sr, fade_out=0.04)


def skeleton_collapse(rng, sr, variant):
    n = _n(sr, 1.0)
    clatter = _bone_rattle(rng, sr, n, 0.0, 0.6, 160, 1.0) * D.exp_env(sr, n, 0.001, 0.35)
    thud = _thump(sr, n, 0.05, 150, 70, 0.08, 0.6) + _thump(sr, n, 0.22, 120, 60, 0.06, 0.4)
    return D.fade_edges(D.soft_clip(clatter + thud, 1.2), sr, fade_out=0.08)


def grave_bell_toll(rng, sr, variant):
    n = _n(sr, 2.5)
    x = np.zeros(n)
    for ratio, tau, amp in ((0.5, 2.0, 0.6), (1.0, 1.6, 0.8), (1.19, 1.2, 0.4), (1.5, 1.0, 0.35), (2.0, 0.8, 0.3),
                            (2.66, 0.5, 0.2)):
        x += D.damped_sine(196.0 * ratio, tau, sr, n, 0.0, phase=rng.uniform(0, 6.28)) * amp
    x += _click(rng, sr, n, 0.0, 1200, 0.8, 0.004, 0.6)
    return D.fade_edges(D.soft_clip(x, 1.2), sr, fade_out=0.3)


# ===========================================================================
# music (content/music/*.wav; streamed by the client, not in sounds.gdf)
# ===========================================================================

def _music_note(sr, n, f, t0, dur, amp, rng):
    """A plucked-and-bowed note: FM bell attack plus a soft sustained pad."""
    out = _fm_bell(sr, n, f, t0, dur * 0.5, amp * 0.6)
    m = _n(sr, dur)
    i0 = _n(sr, t0)
    tt = D.tvec(m, sr)
    pad = (np.sin(2 * np.pi * f * tt) + 0.3 * np.sin(2 * np.pi * f * 2.001 * tt)) * amp * 0.25
    pad *= np.sin(np.pi * np.clip(tt / dur, 0, 1)) ** 2
    return D.place(out, pad, i0, circular=True)


def menu_theme(rng, sr):
    """A slow minor-key theme over a drone, 24 s; the last second's tails
    crossfade into the start, so it loops seamlessly."""
    dur = 25.0
    n = _n(sr, dur)
    t = np.arange(n) / sr
    drone = (np.sin(2 * np.pi * 55.0 * t) * 0.5 + np.sin(2 * np.pi * 82.5 * t) * 0.3) * _periodic_mod(rng, n, (1, 2), 0.2)
    melody = [(220.0, 0), (261.63, 2), (246.94, 4), (196.0, 6), (220.0, 8), (293.66, 10), (261.63, 12),
              (246.94, 14), (220.0, 16), (196.0, 18), (174.61, 20), (220.0, 22)]
    x = drone * 0.4
    for f, t0 in melody:
        x = x + _music_note(sr, n, f, float(t0), 2.4, 0.5, rng)
        x = x + _music_note(sr, n, f * 0.5, float(t0), 2.4, 0.25, rng)
    return D.crossfade_loop(x, _n(sr, 1.0))


def last_ten_bed(rng, sr):
    """The last ten seconds: a pulsing low drone at 120 bpm, 4 s loop."""
    dur = 4.0
    n = _n(sr, dur)
    t = np.arange(n) / sr
    drone = np.sin(2 * np.pi * 55.0 * t) * 0.5 + np.sin(2 * np.pi * 58.25 * t) * 0.25
    pulse = np.zeros(n)
    for k in range(8):
        pulse += _thump(sr, n, k * 0.5, 90, 45, 0.12, 0.8)
    tick = np.zeros(n)
    for k in range(8):
        D.place(tick, D.damped_sine(1760, 0.03, sr, _n(sr, 0.1)) * 0.25, _n(sr, k * 0.5 + 0.25), circular=True)
    return drone * 0.5 + pulse + tick


MUSIC = [("menu_theme", SR_LO, -20.0, menu_theme), ("last_ten", SR_LO, -18.0, last_ten_bed)]


def generate_music() -> list[str]:
    written = []
    for name, sr, target, func in MUSIC:
        rng = C.rng_for(f"music/{name}")
        x, _ = D.master(func(rng, sr), sr, target, loop=True)
        path = C.out_path("music", name + ".wav")
        D.write_wav(path, x, sr)
        written.append(C.rel_content(path))
    return written


# ===========================================================================
# registry
# ===========================================================================

S = SoundSpec
SOUNDS = [
    S("player/footstep_stone1", SR, False, 1100, "footstep", 8, -20.0, footstep_stone, 0),
    S("player/footstep_stone2", SR, False, 1100, "footstep", 8, -20.0, footstep_stone, 1),
    S("player/footstep_stone3", SR, False, 1100, "footstep", 8, -20.0, footstep_stone, 2),
    S("player/footstep_stone4", SR, False, 1100, "footstep", 8, -20.0, footstep_stone, 3),
    S("player/footstep_wood1", SR, False, 1100, "footstep", 8, -20.0, footstep_wood, 0),
    S("player/footstep_wood2", SR, False, 1100, "footstep", 8, -20.0, footstep_wood, 1),
    S("player/jump", SR, False, 800, "footstep", 7, -20.0, jump),
    S("player/land", SR, False, 1100, "footstep", 8, -18.0, land),
    S("player/land_hard", SR, False, 1400, "footstep", 8, -14.0, land_hard),
    S("player/hurt", SR, False, 1200, "voice", 7, -15.0, hurt),
    S("spells/fireball_cast", SR, False, 2400, "spell", 9, -10.0, fireball_cast),
    S("spells/fireball_loop", SR, True, 900, "spell", 6, -18.0, fireball_loop),
    S("spells/fireball_explode", SR, False, 3000, "spell", 9, -9.0, fireball_explode),
    S("spells/storm_cast", SR, False, 2600, "spell", 9, -10.0, storm_cast),
    S("spells/storm_cast_far", SR, False, 3000, "spell", 8, -14.0, storm_cast_far),
    S("spells/bolt_impact", SR, False, 1500, "spell", 7, -12.0, bolt_impact),
    S("spells/dryfire", SR_LO, False, 400, "spell", 5, -20.0, dryfire),
    S("world/door_move", SR, True, 1500, "world", 4, -20.0, door_move),
    S("world/door_stop", SR_LO, False, 1500, "world", 4, -15.0, door_stop),
    S("world/plat_move", SR, True, 1500, "world", 4, -20.0, plat_move),
    S("world/torch_loop", SR_LO, True, 400, "world", 2, -26.0, torch_loop),
    S("world/wind_loop", SR_LO, True, 2048, "world", 1, -28.0, wind_loop),
    S("world/water_splash", SR, False, 1000, "world", 6, -16.0, water_splash),
    S("ui/click", SR, False, 0, "ui", 10, -20.0, ui_click),
    S("ui/hitmarker", SR, False, 0, "ui", 10, -17.0, ui_hitmarker),
    S("ui/headshot", SR, False, 0, "ui", 10, -13.0, ui_headshot),
    S("ui/kill_confirm", SR, False, 0, "ui", 10, -13.0, ui_kill_confirm),
    S("ui/ward_break", SR, False, 0, "ui", 10, -13.0, ui_ward_break),
    S("ui/buy", SR, False, 0, "ui", 10, -18.0, ui_buy),
    S("ui/round_start", SR, False, 0, "ui", 10, -15.0, ui_round_start),
    S("ui/round_win", SR, False, 0, "ui", 10, -14.0, ui_round_win),
    S("ui/round_lose", SR, False, 0, "ui", 10, -14.0, ui_round_lose),
    S("objective/planted", SR, False, 0, "ui", 10, -11.0, objective_planted),
    S("objective/rift_pulse", SR, False, 4000, "world", 10, -16.0, objective_rift_pulse),  # map-wide (MVP §4.6)
    S("objective/sealed", SR, False, 0, "ui", 10, -12.0, objective_sealed),
    S("objective/erupt", SR, False, 4000, "world", 10, -8.0, objective_erupt),
    S("objective/seed_pickup", SR, False, 0, "ui", 10, -16.0, objective_seed_pickup),
    S("world/item_pickup", SR, False, 800, "world", 6, -18.0, world_item_pickup),
    S("player/spawn", SR, False, 900, "world", 6, -18.0, player_spawn),
    S("spells/hex_cast", SR, False, 2000, "spell", 9, -12.0, hex_cast),
    S("spells/warden_cast", SR, False, 1800, "spell", 9, -12.0, warden_cast),
    S("spells/darts_cast", SR, False, 2000, "spell", 9, -12.0, darts_cast),
    S("spells/crossbow_cast", SR, False, 400, "spell", 8, -14.0, crossbow_cast),
    S("spells/frost_cast", SR, False, 2200, "spell", 9, -12.0, frost_cast),
    S("spells/censer_cast", SR, False, 2400, "spell", 9, -12.0, censer_cast),
    S("spells/gale_cast", SR, False, 2400, "spell", 9, -11.0, gale_cast),
    S("spells/bow_release", SR, False, 1800, "spell", 9, -13.0, bow_release),
    S("spells/lancet_cast", SR, False, 2000, "spell", 9, -11.0, lancet_cast),
    S("spells/lancet_cast_far", SR, False, 4000, "spell", 8, -15.0, lancet_cast_far),
    S("spells/chain_loop", SR, True, 1500, "spell", 7, -18.0, chain_loop),
    S("spells/void_cast", SR, False, 3000, "spell", 9, -10.0, void_cast),
    S("spells/void_cast_far", SR, False, 5000, "spell", 8, -14.0, void_cast_far),
    # MVP M7: far layers, the dagger, the utilities, the chants (objective sounds are never culled:
    # the chants are 2D loops at priority 10).
    S("spells/hex_cast_far", SR_LO, False, 4000, "spell", 8, -16.0, hex_cast_far),
    S("spells/warden_cast_far", SR_LO, False, 4000, "spell", 8, -16.0, warden_cast_far),
    S("spells/frost_cast_far", SR_LO, False, 4000, "spell", 8, -16.0, frost_cast_far),
    S("spells/censer_cast_far", SR_LO, False, 4000, "spell", 8, -16.0, censer_cast_far),
    S("spells/gale_cast_far", SR_LO, False, 4000, "spell", 8, -16.0, gale_cast_far),
    S("spells/bow_release_far", SR_LO, False, 3500, "spell", 8, -17.0, bow_release_far),
    S("spells/fireball_cast_far", SR_LO, False, 4500, "spell", 8, -15.0, fireball_cast_far),
    S("spells/dagger_swing", SR, False, 600, "spell", 7, -18.0, dagger_swing),
    S("spells/rune_throw", SR, False, 800, "spell", 7, -18.0, rune_throw),
    S("spells/fog_burst", SR, False, 1500, "spell", 8, -14.0, fog_burst),
    S("spells/sunburst_flash", SR, False, 2048, "spell", 9, -12.0, sunburst_flash),
    S("spells/flask_shatter", SR, False, 1800, "spell", 9, -12.0, flask_shatter),
    S("spells/thunder_blast", SR, False, 3000, "spell", 9, -9.0, thunder_blast),
    S("objective/plant_chant", SR_LO, True, 0, "ui", 10, -20.0, plant_chant),
    S("objective/seal_chant", SR_LO, True, 0, "ui", 10, -20.0, seal_chant),
    # MVP M8: the Arcane Barrier, the Hex Mark, the Grave Bell and its Skeletons.
    S("spells/barrier_rise", SR, False, 2000, "spell", 9, -13.0, barrier_rise),
    S("spells/barrier_break", SR, False, 2000, "spell", 9, -12.0, barrier_break),
    S("spells/hex_mark_cast", SR, False, 2500, "spell", 9, -12.0, hex_mark_cast),
    S("spells/hex_mark_hit", SR, False, 1500, "spell", 8, -13.0, hex_mark_hit),
    S("minions/skeleton_rise", SR, False, 2500, "world", 9, -12.0, skeleton_rise),
    S("minions/skeleton_swing", SR, False, 1200, "world", 8, -14.0, skeleton_swing),
    S("minions/skeleton_collapse", SR, False, 1500, "world", 8, -14.0, skeleton_collapse),
    S("spells/grave_bell_toll", SR_LO, False, 3000, "spell", 9, -11.0, grave_bell_toll),
]


def write_gdf(path, results):
    lines = [
        "// sounds.gdf -- generated by tools/content_gen/generate_assets.py. Do not edit by hand.",
        "//",
        "// sound \"<path>\" { file \"sounds/<path>.wav\"  volume <0..1>  loop true|false  audible <units>",
        "//                   class footstep|spell|world|ui|voice  priority <0..10> }",
        "//",
        "// file      16-bit PCM mono WAV, 44100 Hz (22050 Hz where noted), peak -1 dBFS",
        "// volume    linear gain that brings the file to its perceived-level target",
        "// loop      true: the whole file loops seamlessly (loop start = first sample, end = last sample)",
        "// audible   max audible distance in units; 0 = 2D/local sound (UI)",
        "// priority  higher = more important; voices with lower priority are stolen first",
        "",
    ]
    width = max(len(s.path) for s in SOUNDS) + 2
    for spec in SOUNDS:
        vol, lufs, n, sr = results[spec.path]
        name = f"\"{spec.path}\""
        rate_note = f"  // {sr} Hz" if sr != SR else ""
        lines.append(
            f"sound {name:<{width}} {{ file \"sounds/{spec.path}.wav\"  volume {vol:.2f}  "
            f"loop {'true' if spec.loop else 'false'}  audible {spec.audible}  class {spec.klass}  "
            f"priority {spec.priority} }}{rate_note}")
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def render(spec: SoundSpec):
    rng = C.rng_for(f"sound/{spec.path}")
    x = spec.func(rng, spec.sr, spec.variant)
    x, lufs = D.master(x, spec.sr, spec.target, loop=spec.loop)
    if not spec.loop:
        # make sure one-shots end in silence after saturation
        x = D.fade_edges(x, spec.sr, fade_in=0.0005, fade_out=0.005)
        x = D.peak_normalise(x)
    vol = float(min(1.0, 10 ** ((spec.target - lufs) / 20.0)))
    return x, lufs, vol


def generate() -> list[str]:
    results = {}
    written = []
    for spec in SOUNDS:
        x, lufs, vol = render(spec)
        path = C.out_path("sounds", spec.path + ".wav")
        D.write_wav(path, x, spec.sr)
        results[spec.path] = (round(vol, 2), lufs, len(x), spec.sr)
        written.append(C.rel_content(path))
    gdf = C.out_path("sounds", "sounds.gdf")
    write_gdf(gdf, results)
    written.append(C.rel_content(gdf))
    return written + generate_music()
