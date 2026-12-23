"""Synthesised sound effects (content/sounds/**/*.wav, 16-bit mono at 44100 or 22050 Hz) and sounds.gdf. Every file
is peak-normalised to -1 dBFS and levelled by the `volume` field. Loops use circular operations only (FFT-shaped
noise, integer-cycle modulation, wrapped placement), so the whole file loops without a seam."""

from dataclasses import dataclass
from functools import partial
from typing import Callable

import numpy as np

from . import common as C, dsp as D, voice as V

SR = 44100
SR_LO = 22050


@dataclass(frozen=True)
class SoundSpec:
    path: str  # relative to content/sounds, no extension
    seconds: float
    audible: int         # units; 0 = 2D / local only (UI)
    klass: str           # footstep | spell | world | ui | voice
    priority: int        # 0..10, higher = more important (stolen last)
    target: float        # perceived loudness target (LUFS-like, max momentary)
    func: Callable       # Synth -> samples
    sr: int = SR
    loop: bool = False
    clip: float = 0.0    # soft-clip drive of a one-shot (0: none)
    fade: float | None = 0.01    # fade-out of a one-shot in seconds (None: the function fades its own ends)
    variant: int = 0


SOUNDS: list[SoundSpec] = []


def sound(path, seconds, audible, klass, priority, target, variants=0, **options):
    """Registers the decorated function as a sound (<path>1 .. <path>N with `variants`); sounds.gdf keeps the order."""
    def register(func):
        for k in range(max(1, variants)):
            SOUNDS.append(SoundSpec(path + (str(k + 1) if variants else ""), seconds, audible, klass, priority, target,
                                    func, variant=k, **options))
        return func
    return register


class Synth:
    """One sound in the making: its random stream, sample rate and length, and the building blocks."""

    def __init__(self, rng, sr: int, seconds: float, variant: int = 0):
        self.rng, self.sr, self.seconds, self.variant = rng, sr, seconds, variant
        self.n = self.count(seconds)

    @property
    def t(self):
        return D.tvec(self.n, self.sr)

    def count(self, seconds):
        return int(round(self.sr * seconds))

    def noise(self):
        return self.rng.standard_normal(self.n)

    def brown(self, lo, hi):
        return D.brown(self.rng, self.n, self.sr, lo, hi)

    def pink(self, lo, hi):
        return D.pink(self.rng, self.n, self.sr, lo, hi)

    def low_noise(self, hi_hz):
        """Noise below hi_hz, -1..1."""
        x = D.shaped_noise(self.rng, self.n, self.sr, lambda f: np.where((f > 0) & (f <= hi_hz), 1.0, 0.0))
        return x / (np.max(np.abs(x)) + 1e-9)

    def env(self, points, curve=1.0):
        return D.env_points(points, self.sr, self.n, curve)

    def decay(self, attack, tau, t0=0.0):
        return D.exp_env(self.sr, self.n, attack, tau, t0)

    def ring(self, freq, tau, t0=0.0, chirp=0.0, phase=0.0):
        return D.damped_sine(freq, tau, self.sr, self.n, t0, chirp, phase)

    def partials(self, base, parts, t0=0.0, scatter=False):
        """Rings at (ratio to base, tau, amplitude) each; `scatter` gives them random phases."""
        return sum(self.ring(base * ratio, tau, t0, phase=self.rng.uniform(0, 6.28) if scatter else 0.0) * amp
                   for ratio, tau, amp in parts)

    def tone(self, freq):
        return np.sin(2 * np.pi * freq * self.t)

    def ramp(self, seconds):
        """0 to 1 over the first `seconds`."""
        return np.clip(self.t / seconds, 0, 1)

    def sweep(self, freq, phase=0.0):
        """A sine whose frequency is given per sample."""
        return np.sin(2 * np.pi * np.cumsum(freq) / self.sr + phase)

    def saw(self, freq):
        return D.saw(freq, self.sr, self.n)

    def band(self, x, lo, hi):
        return D.padded_fft_band(x, self.sr, lo, hi)

    def loop_band(self, x, lo, hi):
        return D.fft_band(x, self.sr, lo, hi)

    def loop_filter(self, x, mag_fn):
        return D.fft_filter(x, self.sr, mag_fn)

    def svf(self, x, fc, q, mode):
        return D.svf(x, fc, self.sr, q, mode)

    def biquad(self, x, kind, fc, q=0.7071):
        return D.biquad(x, kind, fc, self.sr, q)

    def gate(self, lo, hi):
        return D.sample_hold(self.rng, self.n, self.sr, lo, hi)

    def click(self, t0, fc, q, tau, amp=1.0):
        """Short filtered noise click at t0."""
        m = self.count(max(0.004, tau * 6))
        burst = self.rng.standard_normal(m) * np.exp(-D.tvec(m, self.sr) / tau)
        return D.place(np.zeros(self.n), self.biquad(burst, "bandpass", fc, q) * amp, self.count(t0))

    def thump(self, t0, f0, f1, tau, amp=1.0):
        """A low body sweeping from f0 to f1."""
        out = np.zeros(self.n)
        m = self.n - self.count(t0)
        if m > 0:
            t = D.tvec(m, self.sr)
            body = self.sweep(f1 + (f0 - f1) * np.exp(-t / (tau * 0.6))) * np.exp(-t / tau)
            body *= np.clip(t / 0.002, 0, 1)
            out[self.n - m:] = body * amp
        return out

    def crackles(self, rate, t0, t1, lo, hi, tau=0.004, amp=1.0, circular=False):
        """`rate` short pops a second between t0 and t1."""
        out = np.zeros(self.n)
        m = self.count(tau * 8)
        for idx, a in D.impulse_train(self.rng, self.n, self.sr, rate, t0, t1, circular):
            pop = self.rng.standard_normal(m) * np.exp(-D.tvec(m, self.sr) / (tau * self.rng.uniform(0.5, 1.5)))
            D.place(out, pop * a, idx, circular)
        return (self.loop_band if circular else self.band)(out, lo, hi) * amp

    def burst(self, t0, attack, tau, lo, hi, amp=1.0):
        """Band-limited noise with an exponential envelope."""
        return self.band(self.noise() * self.decay(attack, tau, t0), lo, hi) * amp

    def bell(self, f, t0, tau, amp=1.0):
        """An FM bell struck at t0."""
        m = self.n - self.count(t0)
        t = D.tvec(m, self.sr)
        index = 2.5 * np.exp(-t / (tau * 0.5))
        y = np.sin(2 * np.pi * f * t + index * np.sin(2 * np.pi * f * 1.4 * t)) * np.exp(-t / tau)
        y *= np.clip(t / 0.002, 0, 1)
        out = np.zeros(self.n)
        out[self.n - m:] = y * amp
        return out

    def zap(self, f0, f1, tau, index):
        """An FM tone falling from f0 to f1."""
        t = self.t
        f = f1 + (f0 - f1) * np.exp(-t / tau)
        return self.sweep(f, index * np.exp(-t / (tau * 2)) * self.sweep(f * 2.01))

    def wobble(self, cycles, depth):
        """Smooth periodic modulation round 1 with whole cycle counts."""
        t = np.arange(self.n) / self.n
        m = np.zeros(self.n)
        for c in cycles:
            m += np.sin(2 * np.pi * c * t + self.rng.uniform(0, 2 * np.pi)) / len(cycles)
        return 1.0 + depth * m

    def loop_gate(self, rate, smooth_hz):
        """Random sample-and-hold gate, smoothed circularly."""
        count = max(2, int(rate * self.n / self.sr))
        edges = np.sort(self.rng.choice(self.n, count, replace=False))
        vals = self.rng.uniform(0, 1, count) ** 1.5
        g = np.empty(self.n)
        g[:edges[0]] = vals[-1]
        for k in range(count):
            g[edges[k]:edges[k + 1] if k + 1 < count else self.n] = vals[k]
        return np.clip(self.loop_band(g, None, smooth_hz), 0, None)

    def events(self, times, make):
        """Places make(k) at the given times, wrapping round the loop."""
        out = np.zeros(self.n)
        for k, t0 in enumerate(times):
            D.place(out, make(k), int(t0 * self.sr) % self.n, circular=True)
        return out


@sound("player/footstep_stone", 0.24, 1100, "footstep", 8, -20.0, variants=4)
def footstep_stone(s):
    heel_fc = 1800 + 350 * s.variant + s.rng.uniform(-150, 150)
    toe_t = s.rng.uniform(0.030, 0.055)
    x = s.click(0.0, heel_fc, 1.1, 0.010, 1.0)
    x += s.click(toe_t, heel_fc * s.rng.uniform(1.3, 1.7), 1.4, 0.007, s.rng.uniform(0.45, 0.7))
    x += s.thump(0.0, s.rng.uniform(120, 150), 80, 0.022, 0.7)
    x += s.crackles(700, 0.0, 0.09, 2500, 9000, 0.0015, 0.35)
    x += s.burst(toe_t * 0.5, 0.004, 0.035, 1500, 7000, 0.25)
    return x


@sound("player/footstep_wood", 0.3, 1100, "footstep", 8, -20.0, variants=2)
def footstep_wood(s):
    f0 = 150 + 30 * s.variant + s.rng.uniform(-10, 10)
    x = s.partials(f0, ((1.0, 0.07, 1.0), (2.31, 0.045, 0.6), (3.93, 0.03, 0.35), (5.62, 0.018, 0.25)), scatter=True)
    x *= s.ramp(0.0015)
    x += s.click(0.0, 2600, 0.9, 0.004, 0.8)
    x += s.click(s.rng.uniform(0.03, 0.05), 3200, 1.2, 0.004, 0.4)
    hollow = s.noise() * s.decay(0.002, 0.03)
    x += s.biquad(hollow, "bandpass", 480 + 40 * s.variant, 3.0) * 0.8
    return x


@sound("player/jump", 0.4, 800, "footstep", 7, -20.0)
def jump(s):
    x = s.click(0.0, 2200, 1.0, 0.008, 0.6) + s.thump(0.0, 110, 70, 0.03, 0.5)
    whoosh = s.noise() * s.env([(0, 0), (0.06, 1.0), (0.4, 0.0)], 1.6)
    fc = 700 + 2200 * s.env([(0, 0), (0.08, 1.0), (0.4, 0.3)])
    x += s.svf(whoosh, fc, 1.2, "band") * 0.9
    return x + s.crackles(260, 0.02, 0.3, 1800, 6000, 0.003, 0.3)


@sound("player/land", 0.45, 1100, "footstep", 8, -18.0)
def land(s):
    x = s.thump(0.0, 75, 45, 0.07, 1.0) + s.burst(0.0, 0.002, 0.05, 60, 700, 0.6)
    x += s.click(0.0, 2000, 1.0, 0.008, 0.5)
    x += s.click(0.018, 2300, 1.0, 0.008, 0.4)
    cloth = s.noise() * s.env([(0, 0), (0.02, 0.5), (0.25, 0.0)])
    x += s.band(cloth, 900, 4000) * 0.3
    return x


@sound("player/land_hard", 0.65, 1400, "footstep", 8, -14.0, clip=1.6)
def land_hard(s):
    x = s.thump(0.0, 62, 34, 0.11, 1.0) + s.burst(0.0, 0.002, 0.08, 40, 900, 0.8)
    x += s.crackles(900, 0.0, 0.12, 1200, 6000, 0.002, 0.6)
    for _ in range(5):
        t0 = s.rng.uniform(0.01, 0.18)
        x += s.ring(s.rng.uniform(2200, 5200), s.rng.uniform(0.02, 0.05), t0) * s.rng.uniform(0.1, 0.25)
    x += s.click(0.0, 1800, 0.8, 0.01, 0.6)
    return x


@sound("player/hurt", 0.5, 1200, "voice", 7, -15.0)
def hurt(s):
    """Damage-taken grunt: falling glottal pulse train through vowel formants."""
    f0 = 158 - 48 * s.ramp(0.35) + 3 * s.tone(31)
    f0 *= 1.0 + 0.012 * s.band(s.noise(), None, 40)
    src = s.saw(f0)
    src = s.biquad(src, "lowpass", 3000)
    env = s.env([(0, 0), (0.025, 1.0), (0.12, 0.85), (0.3, 0.45), (0.5, 0.0)])
    breath = s.noise() * 0.35
    excite = (src + breath) * env
    voice = sum(s.biquad(excite, "bandpass", fc, q) * g
                for fc, q, g in ((680, 5.0, 1.0), (1120, 6.0, 0.7), (2550, 8.0, 0.35), (3400, 9.0, 0.15)))
    return voice * 2.2 + s.thump(0.0, 140, 90, 0.025, 0.5)


@sound("spells/fireball_cast", 0.85, 2400, "spell", 9, -10.0, clip=1.3, fade=0.05)
def fireball_cast(s):
    noise = s.noise()
    fc = 300 + 2600 * s.env([(0, 0), (0.22, 1.0), (0.85, 0.15)], 1.3)
    whoosh = s.svf(noise, fc, 1.4, "band") * s.env([(0, 0), (0.05, 0.6), (0.16, 1.0), (0.85, 0.0)], 1.5)
    roar = s.band(s.noise(), 50, 420)
    flicker = 1.0 + 0.5 * np.sin(2 * np.pi * 27 * s.t + s.rng.uniform(0, 6))
    roar *= flicker * s.env([(0, 0), (0.04, 1.0), (0.3, 0.7), (0.85, 0.0)])
    fwump = s.thump(0.0, 150, 55, 0.08, 0.8)
    return whoosh * 1.1 + roar * 0.8 + fwump + s.crackles(45, 0.08, 0.6, 1800, 7000, 0.003, 0.5)


@sound("spells/fireball_loop", 2.0, 900, "spell", 6, -18.0, loop=True)
def fireball_loop(s):
    roar = s.pink(60, 900)
    roar *= s.wobble((7, 13, 29), 0.35)
    body = s.loop_band(s.noise(), 300, 2200) * 0.35 * s.wobble((5, 11), 0.4)
    hiss = s.loop_band(s.noise(), 3000, 9000) * 0.12
    return roar + body + hiss + s.crackles(9, 0.0, 2.0, 1500, 8000, 0.003, 1.2, circular=True)


@sound("spells/fireball_explode", 1.9, 3000, "spell", 9, -9.0, clip=2.0, fade=0.1)
def fireball_explode(s):
    boom = s.thump(0.0, 80, 30, 0.32, 1.0) + s.thump(0.0, 45, 24, 0.45, 0.6)
    noise = s.noise()
    cutoff = 200 + 6500 * np.exp(-s.t / 0.18)
    blast = s.svf(noise, cutoff, 0.8, "low") * s.decay(0.003, 0.30)
    crack = s.click(0.0, 3500, 0.5, 0.004, 1.2)
    tail = s.band(s.noise(), 150, 1500) * s.env([(0, 0), (0.08, 0.6), (0.5, 0.35), (1.9, 0.0)])
    tail *= 1.0 + 0.4 * s.tone(9)
    crackle = s.crackles(40, 0.05, 1.5, 1500, 8000, 0.003, 0.6) * np.exp(-s.t / 0.6)
    return boom * 1.1 + blast * 1.2 + crack + tail * 0.5 + crackle


@sound("spells/storm_cast", 0.65, 2600, "spell", 9, -10.0, clip=1.5, fade=0.05)
def storm_cast(s):
    crack = s.noise() * s.decay(0.0003, 0.006)
    crack = s.biquad(crack, "highpass", 1200) * 1.6
    snap = s.click(0.0, 5000, 0.6, 0.002, 1.0)
    # FM zap: carrier ~110 Hz falling, harmonic-rich, index sweeping down
    fc = 165 * (1.0 + 0.6 * np.exp(-s.t / 0.05))
    index = 1.0 + 9.0 * np.exp(-s.t / 0.12)
    mod = s.sweep(fc * 3.5)
    zap = s.sweep(fc, index * mod)
    zap = s.biquad(zap, "highpass", 180) * s.env([(0, 0), (0.004, 1.0), (0.15, 0.6), (0.45, 0.0)])
    gate = s.gate(60, 240)
    sizzle = s.biquad(s.noise(), "highpass", 3500) * gate * s.decay(0.005, 0.12)
    buzz = np.sign(s.tone(60)) * s.noise() * 0.3 * s.decay(0.01, 0.1)
    return crack + snap + zap * 0.8 + sizzle * 0.7 + s.biquad(buzz, "bandpass", 1600, 0.8) * 0.6


@sound("spells/storm_cast_far", 1.8, 3000, "spell", 8, -14.0, clip=1.4, fade=0.2)
def storm_cast_far(s):
    x = np.zeros(s.n)
    noise = D.brown(s.rng, s.n + s.count(0.5), s.sr, 25, 500)[:s.n]
    env = s.env([(0, 0), (0.02, 0.9), (0.12, 0.5), (1.8, 0.0)])
    for _ in range(5):
        t0 = s.rng.uniform(0.05, 0.9)
        env += s.decay(s.rng.uniform(0.04, 0.12), s.rng.uniform(0.1, 0.35), t0) * s.rng.uniform(0.3, 0.7)
    x += noise * env
    x += s.burst(0.0, 0.002, 0.03, 80, 900, 0.6)
    return s.band(x, 30, 700)


@sound("spells/bolt_impact", 0.42, 1500, "spell", 7, -12.0, clip=1.4, fade=0.04)
def bolt_impact(s):
    crack = s.biquad(s.noise() * s.decay(0.0003, 0.008), "highpass", 1500)
    gate = s.gate(80, 300)
    sizzle = s.biquad(s.noise(), "highpass", 2800) * gate * s.decay(0.002, 0.09)
    fc = 240 * (1.0 + 1.5 * np.exp(-s.t / 0.03))
    zap = s.sweep(fc, 5 * np.exp(-s.t / 0.05) * s.sweep(fc * 2.7))
    zap *= s.decay(0.002, 0.06)
    return crack * 1.3 + sizzle + zap * 0.6 + s.thump(0.0, 120, 70, 0.04, 0.5)


@sound("spells/dryfire", 0.2, 400, "spell", 5, -20.0, sr=SR_LO, fade=0.03)
def dryfire(s):
    click = s.click(0.0, 1500, 1.2, 0.004, 1.0)
    puff = s.band(s.noise() * s.decay(0.002, 0.03), 200, 2000) * 0.5
    return click + puff + s.sweep(900 - 500 * s.ramp(0.12)) * s.decay(0.003, 0.05) * 0.35


@sound("world/door_move", 2.0, 1500, "world", 4, -20.0, loop=True)
def door_move(s):
    rumble = s.brown(30, 380) * s.wobble((3, 5), 0.25)
    grind = s.loop_band(s.noise(), 280, 1300) * s.wobble((4, 9, 17), 0.6) * 0.5
    scrape_env = np.clip(s.wobble((2, 6), 1.0) - 1.0, 0, None)
    scrape = s.loop_band(s.noise(), 1500, 4500) * scrape_env * 0.35
    return rumble + grind + scrape + s.crackles(25, 0.0, 2.0, 800, 5000, 0.002, 0.5, circular=True)


@sound("world/door_stop", 0.75, 1500, "world", 4, -15.0, sr=SR_LO, clip=1.5, fade=0.05)
def door_stop(s):
    x = s.thump(0.0, 72, 48, 0.13, 1.0)
    for ratio, tau, amp in ((1.0, 0.09, 0.6), (2.4, 0.05, 0.35), (4.1, 0.03, 0.2)):
        x += s.ring(110 * ratio, tau, 0.0) * amp
    for f, tau in ((910, 0.08), (1433, 0.06), (2207, 0.05), (3120, 0.03)):
        x += s.ring(f, tau, 0.03) * 0.18
    x += s.click(0.0, 1200, 0.7, 0.01, 0.7)
    x += s.band(s.noise() * s.decay(0.002, 0.06), 60, 1200) * 0.5
    return x


@sound("world/plat_move", 1.5, 1500, "world", 4, -20.0, loop=True)
def plat_move(s):
    hum = np.zeros(s.n)
    for k, amp in ((83, 1.0), (166, 0.5), (249, 0.25), (332, 0.12)):   # integer cycles per loop
        hum += np.sin(2 * np.pi * k * s.t / s.seconds) * amp
    hum *= s.wobble((3,), 0.15)
    clicks = np.zeros(s.n)
    for i in range(12):
        idx = int(i * s.n / 12)
        snip_n = s.count(0.05)
        st = D.tvec(snip_n, s.sr)
        snip = (np.sin(2 * np.pi * 2300 * st) * 0.6 + s.rng.standard_normal(snip_n) * 0.5) * np.exp(-st / 0.008)
        D.place(clicks, snip * s.rng.uniform(0.7, 1.0), idx, circular=True)
    chain = s.loop_band(s.noise(), 2000, 5500) * (0.5 + 0.5 * s.low_noise(12.0)) * 0.25
    grind = s.brown(40, 600) * 0.6
    return hum * 0.5 + s.loop_band(clicks, 400, None) * 0.8 + chain + grind


@sound("world/torch_loop", 3.0, 400, "world", 2, -26.0, sr=SR_LO, loop=True)
def torch_loop(s):
    hiss = s.pink(300, 4500) * 0.3 * s.wobble((2, 5, 11), 0.35)
    flutter = s.brown(60, 260) * 0.5 * s.wobble((7, 19), 0.5)
    pops = s.crackles(14, 0.0, 3.0, 900, 7000, 0.0025, 1.6, circular=True)
    return hiss + flutter + pops + s.crackles(2.5, 0.0, 3.0, 600, 4000, 0.006, 1.4, circular=True)


@sound("world/wind_loop", 6.0, 2048, "world", 1, -28.0, sr=SR_LO, loop=True)
def wind_loop(s):
    low = s.loop_band(s.noise(), 60, 500) * s.wobble((1, 2, 3), 0.7)
    mid = s.loop_band(s.noise(), 300, 1400) * 0.6 * s.wobble((1, 3, 4), 0.85)
    whistle_a = s.loop_filter(s.noise(), lambda f: np.exp(-((f - 720) / 30.0) ** 2)) * 0.6
    whistle_b = s.loop_filter(s.noise(), lambda f: np.exp(-((f - 940) / 36.0) ** 2)) * 0.5
    ga = np.clip(s.wobble((1, 2), 1.0) - 0.9, 0, None)
    return low + mid + whistle_a * ga + whistle_b * np.clip(s.wobble((2, 3), 1.0) - 1.0, 0, None)


@sound("world/water_splash", 0.95, 1000, "world", 6, -16.0, fade=0.05)
def water_splash(s):
    splash = s.svf(s.noise(), 900 + 5000 * np.exp(-s.t / 0.08), 0.9, "low")
    splash = s.biquad(splash, "highpass", 300) * s.decay(0.004, 0.14)
    bubbles = np.zeros(s.n)
    for _ in range(28):
        t0 = min(0.85, s.rng.exponential(0.18))
        f = s.rng.uniform(450, 1800) * (1.0 if t0 < 0.3 else 1.5)
        bubbles += s.ring(f, s.rng.uniform(0.015, 0.05), t0, chirp=s.rng.uniform(4, 9)) * s.rng.uniform(0.1, 0.45)
    drops = s.crackles(30, 0.2, 0.8, 2000, 7000, 0.002, 0.25)
    thump = s.thump(0.0, 110, 60, 0.05, 0.5)
    return splash * 1.2 + bubbles + drops + thump


@sound("ui/click", 0.07, 0, "ui", 10, -20.0, fade=0.01)
def ui_click(s):
    return s.click(0.0, 4000, 0.8, 0.0015, 0.8) + s.ring(3000, 0.012) * 0.5 + s.ring(1250, 0.015) * 0.4


@sound("ui/hitmarker", 0.15, 0, "ui", 10, -17.0, fade=0.02)
def ui_hitmarker(s):
    return (s.biquad(s.noise() * s.decay(0.0002, 0.003), "highpass", 3000) + s.ring(2800, 0.03) * 0.6
            + s.ring(4120, 0.022) * 0.4)


@sound("ui/headshot", 0.4, 0, "ui", 10, -13.0, fade=0.03)
def ui_headshot(s):
    crack = s.biquad(s.noise() * s.decay(0.0002, 0.005), "highpass", 1800) * 1.4
    ring = sum(s.ring(f, tau, 0.002) * amp
               for f, tau, amp in ((1910, 0.14, 0.5), (3310, 0.11, 0.4), (5120, 0.08, 0.3), (7230, 0.05, 0.2)))
    return crack + ring + s.thump(0.0, 220, 150, 0.03, 0.6)


@sound("ui/kill_confirm", 0.65, 0, "ui", 10, -13.0, fade=0.05)
def ui_kill_confirm(s):
    return s.bell(880.0, 0.0, 0.18, 0.8) + s.bell(1318.5, 0.11, 0.3, 1.0) + s.bell(2637.0, 0.11, 0.12, 0.15)


@sound("ui/ward_break", 0.85, 0, "ui", 10, -13.0, fade=0.05)
def ui_ward_break(s):
    x = sum(s.ring(f * ratio, tau, t0, phase=s.rng.uniform(0, 6.28)) * amp
            for t0, f in ((0.0, 2093.0), (0.06, 1568.0), (0.13, 1175.0))
            for ratio, tau, amp in ((1.0, 0.22, 0.6), (2.76, 0.12, 0.3), (5.40, 0.07, 0.2)))
    shatter = s.crackles(700, 0.0, 0.3, 4000, 12000, 0.0015, 0.9) * s.decay(0.001, 0.15)
    return x + shatter + s.thump(0.0, 160, 90, 0.06, 0.7)


@sound("ui/buy", 0.3, 0, "ui", 10, -18.0, fade=0.03)
def ui_buy(s):
    return s.click(0.0, 5000, 0.6, 0.001, 0.6) + s.bell(1568.0, 0.0, 0.08, 0.5) + s.bell(2093.0, 0.05, 0.1, 0.6)


@sound("ui/round_start", 0.9, 0, "ui", 10, -15.0, fade=0.08)
def ui_round_start(s):
    return s.bell(523.25, 0.0, 0.25, 0.7) + s.bell(783.99, 0.18, 0.35, 0.8)


@sound("ui/round_win", 1.3, 0, "ui", 10, -14.0, fade=0.1)
def ui_round_win(s):
    return sum(s.bell(f, t0, 0.4, 0.6) for t0, f in ((0.0, 523.25), (0.14, 659.25), (0.28, 783.99), (0.42, 1046.5)))


@sound("ui/round_lose", 1.3, 0, "ui", 10, -14.0, fade=0.1)
def ui_round_lose(s):
    return (sum(s.bell(f, t0, 0.45, 0.6) for t0, f in ((0.0, 659.25), (0.18, 523.25), (0.36, 392.0)))
            + s.thump(0.36, 90, 50, 0.25, 0.4))


@sound("objective/planted", 1.6, 0, "ui", 10, -11.0, fade=0.1)
def objective_planted(s):
    x = s.thump(0.0, 120, 40, 0.4, 1.0)
    for ratio, tau, amp in ((1.0, 0.8, 0.5), (1.5, 0.6, 0.35), (2.02, 0.4, 0.25)):
        x += s.ring(220.0 * ratio, tau, 0.02, chirp=-2.0) * amp
    x += s.crackles(200, 0.0, 0.6, 1500, 6000, 0.003, 0.4)
    return x


@sound("objective/rift_pulse", 0.35, 4000, "world", 10, -16.0, fade=0.03)
def objective_rift_pulse(s):
    return s.ring(330.0, 0.12, 0.0, chirp=-3.0) * 0.8 + s.ring(990.0, 0.05, 0.0) * 0.3 + s.thump(0.0, 80, 50, 0.08, 0.5)


@sound("objective/sealed", 1.4, 0, "ui", 10, -12.0, fade=0.1)
def objective_sealed(s):
    x = sum(s.bell(f, t0, 0.5, 0.5) for t0, f in ((0.0, 880.0), (0.1, 1174.66), (0.2, 1760.0)))
    return x + s.biquad(s.noise() * s.decay(0.05, 0.5), "lowpass", 2500) * 0.3


@sound("objective/erupt", 2.5, 4000, "world", 10, -8.0, fade=0.2)
def objective_erupt(s):
    boom = s.thump(0.0, 70, 28, 0.9, 1.2)
    rumble = s.biquad(s.noise() * s.decay(0.01, 1.2), "lowpass", 400) * 1.2
    return boom + rumble + s.crackles(900, 0.05, 1.8, 800, 6000, 0.004, 0.6)


@sound("objective/seed_pickup", 0.5, 0, "ui", 10, -16.0, fade=0.04)
def objective_seed_pickup(s):
    return s.bell(659.25, 0.0, 0.15, 0.6) + s.bell(987.77, 0.07, 0.25, 0.7)


@sound("world/item_pickup", 0.25, 800, "world", 6, -18.0, fade=0.02)
def world_item_pickup(s):
    return s.click(0.0, 2500, 0.8, 0.002, 0.7) + s.thump(0.0, 260, 180, 0.04, 0.5) + s.ring(1700, 0.03, 0.03) * 0.3


@sound("player/spawn", 0.9, 900, "world", 6, -18.0, fade=0.05)
def player_spawn(s):
    shimmer = s.loop_band(s.noise(), 2500, 9000)
    shimmer *= s.env([(0, 0), (0.08, 1.0), (0.9, 0.0)], 1.6) * 0.4
    rise = s.sweep(330 + 330 * s.ramp(0.4))
    rise *= s.env([(0, 0), (0.05, 0.7), (0.5, 0.4), (0.9, 0.0)])
    return shimmer + rise * 0.5 + s.bell(880.0, 0.35, 0.3, 0.4)


@sound("spells/hex_cast", 0.4, 2000, "spell", 9, -12.0, clip=1.3, fade=0.04)
def hex_cast(s):
    zap = s.zap(1400, 380, 0.04, 4.0) * s.decay(0.002, 0.08)
    hiss = s.biquad(s.noise(), "bandpass", 3200, 1.2) * s.decay(0.001, 0.05)
    return zap * 0.8 + hiss * 0.6 + s.click(0.0, 2200, 0.9, 0.002, 0.7)


@sound("spells/warden_cast", 0.5, 1800, "spell", 9, -12.0, clip=1.3, fade=0.05)
def warden_cast(s):
    zap = s.zap(900, 260, 0.05, 3.0) * s.decay(0.002, 0.1)
    return zap * 0.8 + s.thump(0.0, 180, 90, 0.06, 0.6) + s.bell(620.0, 0.0, 0.12, 0.25)


@sound("spells/darts_cast", 0.3, 2000, "spell", 9, -12.0, clip=1.2, fade=0.03)
def darts_cast(s):
    x = np.zeros(s.n)
    for k in range(3):
        t0 = 0.015 * k
        x += s.click(t0, 4200 - 600 * k, 1.5, 0.003, 0.7)
        m = s.n - s.count(t0)
        zip_ = s.biquad(s.rng.standard_normal(m), "bandpass", 2600 + 500 * k, 3.0)
        D.place(x, zip_ * D.exp_env(s.sr, m, 0.001, 0.04) * 0.5, s.count(t0))
    return x


@sound("spells/crossbow_cast", 0.35, 400, "spell", 8, -14.0, fade=0.03)
def crossbow_cast(s):
    return s.thump(0.0, 240, 120, 0.03, 0.8) + s.ring(180, 0.06) * 0.4 + s.click(0.0, 1800, 0.8, 0.002, 0.9)


@sound("spells/frost_cast", 0.45, 2200, "spell", 9, -12.0, clip=1.2, fade=0.04)
def frost_cast(s):
    crackle = s.crackles(140, 0.0, 0.25, 3000, 11000, 0.0015, 0.7)
    breath = s.svf(s.noise(), 2000 + 3000 * np.exp(-s.t / 0.1), 1.0, "band")
    breath *= s.decay(0.005, 0.12)
    return crackle + breath * 0.7 + s.bell(1760.0, 0.0, 0.08, 0.2)


@sound("spells/censer_cast", 0.7, 2400, "spell", 9, -12.0, clip=1.3, fade=0.05)
def censer_cast(s):
    chain = s.crackles(40, 0.0, 0.2, 2500, 8000, 0.002, 0.5)
    swing = s.svf(s.noise(), 300 + 900 * np.sin(np.pi * s.ramp(0.5)), 1.2, "band")
    swing *= s.env([(0, 0), (0.15, 1.0), (0.6, 0.0)])
    return chain + swing + s.thump(0.05, 140, 60, 0.1, 0.6)


@sound("spells/gale_cast", 0.6, 2400, "spell", 9, -11.0, clip=1.3, fade=0.05)
def gale_cast(s):
    fc = 500 + 2500 * s.env([(0, 0), (0.1, 1.0), (0.6, 0.2)])
    gust = s.svf(s.noise(), fc, 0.9, "band")
    gust *= s.env([(0, 0), (0.03, 1.0), (0.2, 0.6), (0.6, 0.0)], 1.4)
    return gust * 1.2 + s.band(s.noise(), 40, 260) * s.decay(0.01, 0.15) * 0.6


@sound("spells/bow_release", 0.4, 1800, "spell", 9, -13.0, fade=0.04)
def bow_release(s):
    twang = s.ring(110, 0.09, chirp=-0.2) + s.ring(220, 0.05) * 0.4
    swish = s.biquad(s.noise(), "bandpass", 1800, 1.5) * s.decay(0.004, 0.05)
    return twang * 0.8 + swish * 0.5 + s.click(0.0, 1200, 0.9, 0.002, 0.5)


@sound("spells/lancet_cast", 0.5, 2000, "spell", 9, -11.0, clip=1.4, fade=0.05)
def lancet_cast(s):
    crack = s.biquad(s.noise() * s.decay(0.0002, 0.004), "highpass", 2500) * 1.5
    beam = s.zap(2600, 700, 0.02, 6.0) * s.decay(0.001, 0.07)
    return crack + beam * 0.7 + s.tone(2100) * s.decay(0.001, 0.15) * 0.2


@sound("spells/lancet_cast_far", 1.2, 4000, "spell", 8, -15.0, clip=1.3, fade=0.15)
def lancet_cast_far(s):
    return (s.brown(40, 900) * s.env([(0, 0), (0.01, 1.0), (0.1, 0.4), (1.2, 0.0)])
            + s.band(s.noise() * s.decay(0.001, 0.02), 200, 2000) * 0.5)


@sound("spells/chain_loop", 1.0, 1500, "spell", 7, -18.0, loop=True)
def chain_loop(s):
    sizzle = s.loop_band(s.noise(), 2500, 9000) * s.wobble((7, 13, 31), 0.6)
    hum = np.sign(s.tone(120)) * 0.25 + s.tone(240) * 0.2
    hum = s.loop_band(hum, 100, 3000)
    return sizzle * 0.6 + hum + s.crackles(25, 0.0, 1.0, 1500, 9000, 0.002, 0.8, circular=True)


@sound("spells/void_cast", 0.9, 3000, "spell", 9, -10.0, clip=1.5, fade=0.08)
def void_cast(s):
    boom = s.thump(0.0, 120, 35, 0.2, 1.0)
    suck = s.svf(s.noise(), 3000 * np.exp(-s.t / 0.15) + 150, 1.5, "band")
    suck *= s.env([(0, 1.0), (0.4, 0.3), (0.9, 0.0)])
    return boom + suck * 0.6 + s.zap(300, 55, 0.12, 5.0) * s.decay(0.002, 0.25) * 0.7


@sound("spells/void_cast_far", 1.8, 5000, "spell", 8, -14.0, clip=1.4, fade=0.2)
def void_cast_far(s):
    return s.brown(25, 400) * s.env([(0, 0), (0.02, 1.0), (0.2, 0.5), (1.8, 0.0)]) + s.thump(0.0, 70, 30, 0.4, 0.7)


def far(path, lo, hi, seconds, audible, target, boom=0.0):
    """The distant layer of a cast: the near sound's band, dulled and smeared, with an optional low thump."""
    def layer(s):
        x = s.brown(lo, hi) * s.env([(0, 0), (0.015, 1.0), (seconds * 0.2, 0.45), (seconds, 0.0)])
        return x + s.thump(0.0, 110, 45, seconds * 0.2, boom) if boom else x
    sound(path, seconds, audible, "spell", 8, target, sr=SR_LO, clip=1.3, fade=seconds * 0.12)(layer)


far("spells/hex_cast_far", 200, 1600, 0.8, 4000, -16.0)
far("spells/warden_cast_far", 120, 1100, 0.8, 4000, -16.0, boom=0.3)
far("spells/frost_cast_far", 400, 2400, 0.8, 4000, -16.0)
far("spells/censer_cast_far", 60, 900, 1.0, 4000, -16.0, boom=0.4)
far("spells/gale_cast_far", 60, 700, 1.0, 4000, -16.0)
far("spells/bow_release_far", 150, 1200, 0.6, 3500, -17.0)
far("spells/fireball_cast_far", 40, 700, 1.2, 4500, -15.0, boom=0.6)


@sound("spells/dagger_swing", 0.3, 600, "spell", 7, -18.0, fade=0.03)
def dagger_swing(s):
    whoosh = s.svf(s.noise(), 900 + 2600 * np.sin(np.pi * s.ramp(0.18)), 1.4, "band")
    whoosh *= s.env([(0, 0), (0.06, 1.0), (0.2, 0.0)], 1.3)
    ring = s.ring(3400, 0.04, 0.02) * 0.15
    return whoosh + ring


@sound("spells/rune_throw", 0.35, 800, "spell", 7, -18.0, fade=0.03)
def rune_throw(s):
    swish = s.svf(s.noise(), 600 + 1800 * np.exp(-s.t / 0.12), 1.1, "band")
    swish *= s.env([(0, 0), (0.04, 1.0), (0.3, 0.0)])
    return swish + s.crackles(60, 0.0, 0.15, 800, 4000, 0.003, 0.4)


@sound("spells/fog_burst", 1.4, 1500, "spell", 8, -14.0, fade=0.15)
def fog_burst(s):
    hiss = s.svf(s.noise(), 3500 * np.exp(-s.t / 0.4) + 400, 0.8, "band")
    hiss *= s.env([(0, 0), (0.05, 1.0), (0.4, 0.5), (1.4, 0.0)])
    return hiss + s.thump(0.0, 140, 60, 0.12, 0.6)


@sound("spells/sunburst_flash", 1.0, 2048, "spell", 9, -12.0, clip=1.2, fade=0.08)
def sunburst_flash(s):
    crack = s.biquad(s.noise() * s.decay(0.0002, 0.006), "highpass", 2000) * 1.3
    x = crack
    for f, tau, amp in ((1568.0, 0.5, 0.5), (2349.3, 0.4, 0.4), (3136.0, 0.3, 0.3)):
        x += s.bell(f, 0.0, tau, amp)
    return x


@sound("spells/flask_shatter", 1.2, 1800, "spell", 9, -12.0, clip=1.3, fade=0.12)
def flask_shatter(s):
    glass = s.crackles(900, 0.0, 0.12, 3500, 12000, 0.0015, 1.0) * s.decay(0.0005, 0.1)
    roar = s.svf(s.noise(), 300 + 1200 * np.exp(-s.t / 0.3), 0.9, "band")
    roar *= s.env([(0, 0), (0.06, 1.0), (0.5, 0.4), (1.2, 0.0)])
    return glass + roar + s.thump(0.02, 160, 60, 0.15, 0.7)


@sound("spells/thunder_blast", 1.8, 3000, "spell", 9, -9.0, clip=1.5, fade=0.2)
def thunder_blast(s):
    crack = s.biquad(s.noise() * s.decay(0.0002, 0.01), "highpass", 1200) * 1.4
    boom = s.thump(0.0, 90, 30, 0.5, 1.2)
    rumble = s.brown(25, 500) * s.env([(0, 0), (0.03, 1.0), (0.6, 0.4), (1.8, 0.0)])
    zap = s.zap(2400, 300, 0.03, 5.0) * s.decay(0.001, 0.08) * 0.5
    return crack + boom + rumble + zap


def _chant(s, root, cycles, bright):
    """A sustained choir-like chant: detuned voices on a root and fifth, a slow vowel sweep."""
    x = np.zeros(s.n)
    for ratio, amp in ((1.0, 0.6), (1.5, 0.35), (2.0, 0.25), (3.0, 0.1 * bright)):
        for det in (-1, 1):
            f = round(root * ratio * s.seconds + det * 2) / s.seconds  # whole cycles per loop
            x += np.sin(2 * np.pi * f * s.t + s.rng.uniform(0, 6.28)) * amp
    breath = s.loop_band(s.noise(), 600, 4000) * 0.08
    vowel = s.wobble(cycles, 0.35)
    return (x * vowel + breath) * 0.5


sound("objective/plant_chant", 4.0, 0, "ui", 10, -20.0, sr=SR_LO, loop=True)(
    partial(_chant, root=110.0, cycles=(1, 2, 3), bright=1.0))
sound("objective/seal_chant", 4.0, 0, "ui", 10, -20.0, sr=SR_LO, loop=True)(
    partial(_chant, root=164.81, cycles=(2, 3, 5), bright=2.0))


@sound("spells/barrier_rise", 0.9, 2000, "spell", 9, -13.0, fade=0.05)
def barrier_rise(s):
    shimmer = s.loop_band(s.noise(), 2000, 8000) * s.env([(0, 0), (0.7, 1.0), (0.9, 0.0)])
    rise = s.sweep(220 + 440 * s.ramp(0.75))
    rise *= s.env([(0, 0), (0.1, 0.6), (0.75, 1.0), (0.9, 0.0)])
    return shimmer * 0.4 + rise * 0.6 + s.bell(660.0, 0.7, 0.2, 0.4)


@sound("spells/barrier_break", 1.1, 2000, "spell", 9, -12.0, clip=1.2, fade=0.1)
def barrier_break(s):
    glass = s.crackles(1200, 0.0, 0.25, 2500, 11000, 0.002, 1.0) * s.decay(0.0005, 0.2)
    x = glass
    for f, tau in ((880.0, 0.4), (1318.5, 0.3), (1975.5, 0.2)):
        x += s.ring(f, tau, 0.0, chirp=-0.6) * 0.3
    return x + s.thump(0.0, 180, 80, 0.08, 0.5)


@sound("spells/hex_mark_cast", 0.6, 2500, "spell", 9, -12.0, clip=1.3, fade=0.05)
def hex_mark_cast(s):
    whisper = s.svf(s.noise(), 1800 + 900 * s.tone(9), 3.0, "band")
    whisper *= s.env([(0, 0), (0.05, 1.0), (0.45, 0.0)])
    zap = s.zap(700, 140, 0.08, 5.0) * s.decay(0.002, 0.15)
    return whisper * 0.7 + zap * 0.7


@sound("spells/hex_mark_hit", 0.7, 1500, "spell", 8, -13.0, fade=0.06)
def hex_mark_hit(s):
    hiss = s.biquad(s.noise(), "highpass", 3000) * s.decay(0.002, 0.2)
    return hiss * 0.6 + s.crackles(400, 0.0, 0.4, 2000, 9000, 0.002, 0.5) + s.ring(233.0, 0.3, 0.0, chirp=-0.5) * 0.4


@sound("minions/skeleton_rise", 1.2, 2500, "world", 9, -12.0, clip=1.3, fade=0.1)
def skeleton_rise(s):
    rattle = s.crackles(90, 0.0, 0.9, 900, 5000, 0.004, 0.9)
    groan = s.svf(s.saw(70 + 15 * s.tone(1.5)), 400 + 300 * np.sin(np.pi * s.ramp(1.2)), 2.0, "band")
    groan *= s.env([(0, 0), (0.2, 0.8), (0.9, 0.6), (1.2, 0.0)])
    return rattle + groan + s.brown(30, 300) * s.decay(0.01, 0.3) * 0.6


@sound("minions/skeleton_swing", 0.6, 1200, "world", 8, -14.0, fade=0.04)
def skeleton_swing(s):
    creak = s.svf(s.saw(110 + 60 * s.ramp(0.4)), 900, 4.0, "band")
    creak *= s.env([(0, 0), (0.05, 0.5), (0.38, 0.7), (0.42, 0.0)])
    whoosh = s.svf(s.noise(), 500 + 2500 * np.exp(-np.abs(s.t - 0.45) / 0.05), 1.2, "band")
    whoosh *= s.env([(0, 0), (0.38, 0.1), (0.45, 1.0), (0.6, 0.0)])
    return creak * 0.6 + whoosh


@sound("minions/skeleton_collapse", 1.0, 1500, "world", 8, -14.0, clip=1.2, fade=0.08)
def skeleton_collapse(s):
    clatter = s.crackles(160, 0.0, 0.6, 900, 5000, 0.004, 1.0) * s.decay(0.001, 0.35)
    return clatter + (s.thump(0.05, 150, 70, 0.08, 0.6) + s.thump(0.22, 120, 60, 0.06, 0.4))


@sound("spells/grave_bell_toll", 2.5, 3000, "spell", 9, -11.0, sr=SR_LO, clip=1.2, fade=0.3)
def grave_bell_toll(s):
    x = s.partials(196.0,
                   ((0.5, 2.0, 0.6), (1.0, 1.6, 0.8), (1.19, 1.2, 0.4), (1.5, 1.0, 0.35), (2.0, 0.8, 0.3),
                    (2.66, 0.5, 0.2)), scatter=True)
    x += s.click(0.0, 1200, 0.8, 0.004, 0.6)
    return x


@sound("player/footstep_dirt", 0.26, 1100, "footstep", 8, -21.0, variants=4)
def footstep_dirt(s):
    """Packed earth: a soft low thud and a short gritty crunch."""
    x = s.thump(0.0, s.rng.uniform(100, 125), 65, 0.028, 0.9) + s.burst(0.0, 0.003, 0.03, 120, 1400, 0.7)
    x += s.crackles(900, 0.005, 0.09 + 0.01 * s.variant, 900, 5000, 0.0018, 0.45)
    x += s.crackles(300, s.rng.uniform(0.03, 0.05), 0.12, 1500, 6000, 0.0012, 0.25)
    return x


@sound("player/footstep_grass", 0.3, 1100, "footstep", 8, -22.0, fade=0.03, variants=4)
def footstep_grass(s):
    """Grass: a muffled thud under a swishing rustle of blades."""
    x = s.thump(0.0, s.rng.uniform(85, 105), 60, 0.03, 0.6)
    swish = s.noise() * s.env([(0, 0), (0.015, 1.0), (0.06, 0.6), (0.26, 0.0)], 1.5)
    x += s.band(swish, 1800 + 200 * s.variant, 7500) * 0.7
    x += s.crackles(350, 0.0, 0.18, 2500, 9000, 0.0012, 0.35)
    return x


@sound("player/footstep_metal", 0.34, 1100, "footstep", 8, -19.0, clip=1.2, fade=0.04, variants=4)
def footstep_metal(s):
    """A metal grate or plate: heel clank with inharmonic ringing and a hollow body under it."""
    base = 410 + 37 * s.variant + s.rng.uniform(-15, 15)
    x = s.click(0.0, 3200, 0.9, 0.003, 0.9)
    for ratio, tau, amp in ((1.0, 0.09, 0.5), (2.76, 0.07, 0.35), (5.40, 0.05, 0.25), (8.93, 0.03, 0.18)):
        x += s.ring(base * ratio, tau, 0.0, phase=s.rng.uniform(0, 6.28)) * amp
    toe = s.rng.uniform(0.035, 0.055)
    x += s.click(toe, 4200, 1.2, 0.002, 0.5)
    for ratio, tau in ((1.13, 0.05), (3.1, 0.04)):
        x += s.ring(base * ratio, tau, toe) * 0.2
    x += s.thump(0.0, 190, 140, 0.04, 0.45)
    return x


@sound("player/footstep_water", 0.5, 1100, "footstep", 8, -19.0, fade=0.04, variants=4)
def footstep_water(s):
    """Wading: a slosh sweeping down, bubbles and drips."""
    slosh = s.svf(s.noise(), 600 + 2600 * np.exp(-s.t / 0.09), 0.8, "low")
    slosh = s.biquad(slosh, "highpass", 250) * s.env([(0, 0), (0.03, 1.0), (0.12, 0.6), (0.45, 0.0)])
    bubbles = np.zeros(s.n)
    for _ in range(10 + 2 * s.variant):
        t0 = min(0.4, 0.02 + s.rng.exponential(0.1))
        bubbles += s.ring(s.rng.uniform(500, 1500), s.rng.uniform(0.01, 0.03), t0,
                          chirp=s.rng.uniform(4, 9)) * s.rng.uniform(0.08, 0.3)
    drips = s.crackles(25, 0.15, 0.45, 2500, 7000, 0.002, 0.2)
    return slosh + bubbles + drips + s.thump(0.0, 95, 60, 0.04, 0.35)


@sound("player/footstep_snow", 0.3, 1100, "footstep", 8, -21.0, fade=0.03, variants=4)
def footstep_snow(s):
    """Snow: a compressed crunch (dense crackle swelling and fading) and a faint cold squeak."""
    crunch = s.crackles(2200, 0.005, 0.15 + 0.01 * s.variant, 1200, 7000, 0.0012, 1.0)
    crunch *= np.sin(np.pi * np.clip(s.t / (0.16 + 0.01 * s.variant), 0, 1)) ** 0.7
    pack = s.burst(0.0, 0.01, 0.06, 150, 1200, 0.45)
    squeak = s.sweep(1250 + 300 * s.ramp(0.1))
    squeak *= s.decay(0.01, 0.04, 0.04) * 0.08
    return crunch * 0.8 + pack + squeak + s.thump(0.0, 90, 60, 0.03, 0.4)


@sound("player/footstep_carpet", 0.22, 1100, "footstep", 8, -24.0, fade=0.03, variants=2)
def footstep_carpet(s):
    """Carpet or rug: a muffled pad with almost no highs."""
    return (s.thump(0.0, s.rng.uniform(90, 110), 60, 0.025, 0.9) + s.burst(0.0, 0.004, 0.03, 80, 700, 0.6)
            + s.burst(s.rng.uniform(0.03, 0.05), 0.006, 0.03, 900, 3000, 0.12))


@sound("player/footstep_mud", 0.4, 1100, "footstep", 8, -20.0, fade=0.04, variants=2)
def footstep_mud(s):
    """Mud: a wet slap and the suck of the foot pulling free."""
    x = s.thump(0.0, 85, 55, 0.04, 0.7) + s.burst(0.0, 0.004, 0.04, 150, 1800, 0.6)
    pull = s.rng.uniform(0.13, 0.18)
    m = s.n - s.count(pull)
    tt = D.tvec(m, s.sr)
    suck = s.sweep(140 + 380 * np.clip(tt / 0.06, 0, 1)) * np.exp(-tt / 0.035)
    suck *= np.clip(tt / 0.01, 0, 1)
    x = D.place(x, suck * 0.5, s.count(pull))
    for _ in range(4):
        x += s.ring(s.rng.uniform(250, 700), s.rng.uniform(0.015, 0.03), pull + s.rng.uniform(0.0, 0.1),
                    chirp=s.rng.uniform(3, 6)) * s.rng.uniform(0.1, 0.25)
    return x


@sound("player/footstep_ice", 0.24 / 1.26, 1100, "footstep", 8, -20.0, fade=0.02, variants=2)
def footstep_ice(s):
    """Ice: the stone step pitched up a third, with a skidding squeak."""
    x = D.resample_linear(D.fade_edges(footstep_stone(Synth(s.rng, s.sr, 0.24, s.variant * 2)), s.sr), 1.26)
    s.n = len(x)
    f = 2300 + 500 * s.variant + 700 * s.ramp(0.08)
    squeak = s.sweep(f) * s.decay(0.006, 0.035, 0.02)
    return x + squeak * 0.12 + s.burst(0.02, 0.004, 0.04, 3000, 9000, 0.12)


@sound("player/land_soft", 0.45, 1100, "footstep", 8, -19.0, fade=0.04)
def land_soft(s):
    """Landing on dirt, grass or snow: a padded thud and a scatter of grit."""
    x = s.thump(0.0, 70, 42, 0.08, 1.0) + s.burst(0.0, 0.004, 0.06, 60, 900, 0.7)
    x += s.crackles(700, 0.005, 0.14, 900, 5000, 0.002, 0.35)
    cloth = s.noise() * s.env([(0, 0), (0.02, 0.5), (0.25, 0.0)])
    x += s.band(cloth, 900, 4000) * 0.25
    return x


@sound("player/land_water", 1.1, 1400, "footstep", 8, -14.0, clip=1.2, fade=0.08)
def land_water(s):
    """Landing in water: a deep plunge, a big splash and falling drops."""
    plunge = s.thump(0.0, 90, 45, 0.09, 0.9)
    splash = s.svf(s.noise(), 700 + 6000 * np.exp(-s.t / 0.1), 0.8, "low")
    splash = s.biquad(splash, "highpass", 200) * s.decay(0.005, 0.18)
    bubbles = np.zeros(s.n)
    for _ in range(36):
        t0 = min(0.9, s.rng.exponential(0.2))
        bubbles += s.ring(s.rng.uniform(350, 1600), s.rng.uniform(0.015, 0.05), t0,
                          chirp=s.rng.uniform(4, 9)) * s.rng.uniform(0.08, 0.35)
    drops = s.crackles(40, 0.25, 0.95, 2000, 7000, 0.002, 0.3)
    return plunge + splash * 1.3 + bubbles + drops


@sound("player/cloth", 0.25, 500, "footstep", 5, -26.0, fade=0.03, variants=3)
def cloth_rustle(s):
    """A quiet rustle of robes and straps (jumps, sharp turns)."""
    s.n = s.count(0.25 + 0.04 * s.variant)
    env = s.env([(0, 0), (0.03 + 0.01 * s.variant, 1.0), (0.12, 0.5), (s.n / s.sr, 0.0)], 1.3)
    flutter = 1.0 + 0.5 * np.sin(2 * np.pi * s.rng.uniform(18, 30) * s.t)
    return (s.band(s.noise(), 1200, 6500) * env * flutter
            + s.crackles(120, 0.0, s.n / s.sr * 0.8, 2000, 7000, 0.0015, 0.3))


@sound("player/draw_wand", 0.45, 600, "footstep", 6, -20.0, fade=0.04)
def draw_wand(s):
    """Drawing a wand: a light flick, a wooden tick and a small sparkle."""
    flick = s.svf(s.noise(), 1200 + 3000 * np.sin(np.pi * s.ramp(0.12)), 1.5, "band")
    flick *= s.env([(0, 0), (0.05, 1.0), (0.12, 0.0)])
    x = flick * 0.6 + s.click(0.11, 2400, 1.2, 0.003, 0.6)
    x += s.bell(1760.0, 0.12, 0.12, 0.2) + s.bell(2637.0, 0.16, 0.1, 0.15)
    return x


@sound("player/draw_staff", 0.6, 600, "footstep", 6, -19.0, fade=0.05)
def draw_staff(s):
    """Drawing a staff: a heavy swing, a wooden knock in the hand and a low hum."""
    swing = s.svf(s.noise(), 400 + 1600 * np.sin(np.pi * s.ramp(0.22)), 1.2, "band")
    swing *= s.env([(0, 0), (0.1, 1.0), (0.22, 0.0)], 1.3)
    knock = s.partials(190, ((1.0, 0.06, 1.0), (2.31, 0.04, 0.5), (3.93, 0.025, 0.3)), 0.21)
    hum = s.tone(110) * s.decay(0.05, 0.15, 0.22) * 0.25
    return swing * 0.8 + knock * 0.6 + hum + s.click(0.21, 1800, 1.0, 0.003, 0.5)


@sound("player/draw_tome", 0.55, 600, "footstep", 6, -20.0, fade=0.04)
def draw_tome(s):
    """Drawing a tome: a leather slap and a flutter of pages."""
    x = s.thump(0.0, 180, 120, 0.02, 0.5) + s.burst(0.0, 0.002, 0.02, 300, 3000, 0.7)
    flutter = np.zeros(s.n)
    for k in range(9):
        t0 = 0.08 + 0.035 * k + s.rng.uniform(-0.008, 0.008)
        flutter += s.burst(t0, 0.002, 0.012, 1500, 7000, s.rng.uniform(0.25, 0.5) * (1 - k / 12))
    x += flutter + s.thump(0.42, 150, 100, 0.02, 0.35)
    return x


@sound("player/draw_blade", 0.5, 600, "footstep", 6, -20.0, fade=0.05)
def draw_blade(s):
    """Drawing the dagger: a bright scrape out of the sheath and a ring."""
    scrape = s.svf(s.noise(), 2500 + 5000 * s.ramp(0.18), 4.0, "band")
    scrape *= s.env([(0, 0), (0.03, 0.6), (0.17, 1.0), (0.2, 0.0)])
    ring = sum(s.ring(f, tau, 0.18, phase=s.rng.uniform(0, 6.28)) * amp
               for f, tau, amp in ((2840, 0.18, 0.35), (4410, 0.12, 0.25), (6930, 0.08, 0.15)))
    return scrape + ring


@sound("player/heal_tick", 0.4, 500, "world", 6, -20.0, fade=0.05)
def heal_tick(s):
    """A Sanctuary heal tick: a soft warm two-note chime."""
    return (s.bell(1046.5, 0.0, 0.15, 0.5) + s.bell(1568.0, 0.05, 0.18, 0.4)
            + s.band(s.noise() * s.decay(0.02, 0.08), 3000, 9000) * 0.05)


@sound("spells/stream_start", 0.6, 2200, "spell", 9, -11.0, clip=1.4, fade=0.06)
def stream_start(s):
    """Hellfire Stream ignition: a gas 'fwoomp' that opens into the jet."""
    fwoomp = s.thump(0.0, 130, 50, 0.09, 0.9)
    jet = s.svf(s.noise(), 400 + 3200 * s.env([(0, 0), (0.12, 1.0), (0.6, 0.7)]), 0.9, "band")
    jet *= s.env([(0, 0), (0.04, 0.8), (0.15, 1.0), (0.6, 0.0)])
    roar = s.band(s.noise(), 60, 600) * s.env([(0, 0), (0.05, 1.0), (0.6, 0.0)])
    roar *= 1.0 + 0.4 * s.tone(31)
    return fwoomp + jet + roar * 0.8 + s.crackles(60, 0.05, 0.5, 1800, 8000, 0.003, 0.5)


far("spells/stream_start_far", 60, 900, 1.0, 3500, -16.0, boom=0.4)


@sound("spells/stream_loop", 2.0, 1600, "spell", 8, -14.0, loop=True)
def stream_loop(s):
    """The Hellfire Stream: a roaring, turbulent flame jet (seamless loop)."""
    roar = s.pink(50, 1400) * s.wobble((23, 37, 61), 0.4)
    jet = s.loop_band(s.noise(), 900, 5000) * 0.45 * s.wobble((11, 17, 43), 0.35)
    hiss = s.loop_band(s.noise(), 4000, 11000) * 0.15
    flutter = s.wobble((58, 66), 0.25)
    return (roar + jet) * flutter + hiss + s.crackles(16, 0.0, 2.0, 1500, 8000, 0.003, 1.2, circular=True)


@sound("spells/arc_start", 0.5, 2400, "spell", 9, -11.0, clip=1.4, fade=0.05)
def arc_start(s):
    """Arc Lightning: the snap that opens the arc, then the buzz rising in."""
    crack = s.biquad(s.noise() * s.decay(0.0003, 0.006), "highpass", 1500) * 1.5
    buzz = np.sign(s.sweep(120 + 60 * np.exp(-s.t / 0.05)))
    buzz = s.band(buzz, 100, 3500) * s.env([(0, 0), (0.02, 0.4), (0.3, 0.9), (0.5, 0.0)])
    gate = s.gate(60, 240)
    return crack + buzz * 0.6 + s.biquad(s.noise(), "highpass", 3000) * gate * s.decay(0.005, 0.2) * 0.6


far("spells/arc_start_far", 150, 1500, 0.9, 4000, -16.0)


@sound("spells/arc_loop", 1.5, 1800, "spell", 8, -14.0, loop=True)
def arc_loop(s):
    """Arc Lightning: continuous crackling lightning (seamless loop)."""
    buzz = np.zeros(s.n)
    for k, amp in ((180, 0.5), (360, 0.3), (540, 0.2), (900, 0.12)):  # whole cycles per loop
        buzz += np.sign(np.sin(2 * np.pi * k * s.t / s.seconds)) * amp
    buzz = s.loop_band(buzz, 100, 4000) * s.wobble((7, 13), 0.4)
    gate = s.loop_gate(90, 400)
    sizzle = s.loop_band(s.noise(), 2500, 10000) * gate
    return buzz * 0.6 + sizzle * 0.8 + s.crackles(30, 0.0, s.seconds, 1500, 9000, 0.0015, 1.0, circular=True)


@sound("spells/ball_cast", 0.8, 2400, "spell", 9, -11.0, clip=1.4, fade=0.06)
def ball_cast(s):
    """Ball Lightning launch: a charging hum swelling into a zap."""
    f = 90 + 70 * s.ramp(0.25)
    hum = s.sweep(f, 2.0 * s.sweep(f * 3.01))
    hum *= s.env([(0, 0), (0.2, 1.0), (0.35, 0.8), (0.8, 0.0)])
    zap = s.zap(1800, 300, 0.05, 5.0) * s.decay(0.002, 0.12, 0.2)
    return hum * 0.7 + zap * 0.6 + s.biquad(s.noise() * s.decay(0.0003, 0.008, 0.2), "highpass", 1500) * 1.2


@sound("spells/ball_loop", 1.5, 1500, "spell", 7, -16.0, loop=True)
def ball_loop(s):
    """Ball Lightning in flight: a humming, spitting orb (seamless loop)."""
    k = 150  # 100 Hz, whole cycles
    wob = 1.5 * np.sin(2 * np.pi * 9 * s.t / s.seconds)  # FM wobble, whole cycles
    hum = np.sin(2 * np.pi * k * s.t / s.seconds + wob) + 0.5 * np.sin(2 * np.pi * 2 * k * s.t / s.seconds + 2 * wob)
    hum += 0.25 * np.sign(np.sin(2 * np.pi * 3 * k * s.t / s.seconds))
    hum = s.loop_band(hum, 60, 3000) * s.wobble((5, 11), 0.3)
    spits = s.crackles(22, 0.0, s.seconds, 2000, 9000, 0.002, 1.4, circular=True)
    return hum * 0.6 + spits + s.loop_band(s.noise(), 4000, 10000) * 0.15 * s.loop_gate(40, 200)


@sound("spells/ball_zap", 0.3, 1500, "spell", 7, -13.0, clip=1.3, fade=0.03)
def ball_zap(s):
    """Ball Lightning's aura striking someone: a short electric snap."""
    crack = s.biquad(s.noise() * s.decay(0.0002, 0.005), "highpass", 2000) * 1.3
    zap = s.zap(2600, 500, 0.02, 6.0) * s.decay(0.001, 0.05)
    gate = s.gate(100, 300)
    return crack + zap * 0.6 + s.biquad(s.noise(), "highpass", 3500) * gate * s.decay(0.002, 0.06) * 0.6


@sound("spells/prism_cast", 0.45, 2000, "spell", 9, -12.0, clip=1.2, fade=0.04)
def prism_cast(s):
    """Prism Wand: a crystalline zap with a bright glassy chord."""
    zap = s.zap(3200, 1200, 0.02, 4.0) * s.decay(0.001, 0.05)
    x = zap * 0.6 + s.click(0.0, 5000, 0.8, 0.0015, 0.7)
    for f, tau, amp in ((2093.0, 0.12, 0.35), (2637.0, 0.1, 0.3), (3136.0, 0.08, 0.25)):
        x += s.bell(f, 0.0, tau, amp)
    return x


far("spells/prism_cast_far", 300, 2200, 0.8, 3500, -17.0)


@sound("spells/prism_bounce", 0.45, 1200, "spell", 7, -15.0, fade=0.04)
def prism_bounce(s):
    """A Prism Bolt ricochet: a glassy ping."""
    x = s.click(0.0, 6000, 0.8, 0.001, 0.6)
    base = 2900 * s.rng.uniform(0.95, 1.05)
    for ratio, tau, amp in ((1.0, 0.16, 0.6), (1.48, 0.12, 0.4), (2.11, 0.08, 0.3), (2.93, 0.05, 0.2)):
        x += s.ring(base * ratio, tau, 0.001, phase=s.rng.uniform(0, 6.28)) * amp
    return x


@sound("spells/orb_cast", 0.7, 2200, "spell", 9, -12.0, clip=1.4, fade=0.06)
def orb_cast(s):
    """Arcane Orb: a deep arcane thrum and a whoosh as the orb leaves."""
    thrum = s.zap(600, 160, 0.06, 6.0) * s.decay(0.002, 0.2)
    whoosh = s.svf(s.noise(), 3000 * np.exp(-s.t / 0.15) + 500, 1.3, "band")
    whoosh *= s.env([(0, 0), (0.03, 1.0), (0.5, 0.0)])
    return thrum * 0.8 + whoosh * 0.5 + s.thump(0.0, 160, 70, 0.06, 0.6) + s.bell(784.0, 0.0, 0.2, 0.2)


@sound("spells/cinder_cast", 0.7, 2000, "spell", 9, -12.0, clip=1.3, fade=0.06)
def cinder_cast(s):
    """Cinder Bomb: a lobbed whoosh with an ember trail."""
    whoosh = s.svf(s.noise(), 500 + 1800 * np.sin(np.pi * s.ramp(0.5)), 1.3, "band")
    whoosh *= s.env([(0, 0), (0.08, 1.0), (0.5, 0.3), (0.7, 0.0)], 1.3)
    return whoosh + s.thump(0.0, 120, 60, 0.06, 0.8) + s.crackles(70, 0.05, 0.6, 1800, 7000, 0.003, 0.5)


@sound("spells/carpet_cast", 0.85, 2000, "spell", 9, -12.0, clip=1.3, fade=0.08)
def carpet_cast(s):
    """Flame Carpet: a heavy lob of liquid flame, sloshing and catching."""
    slosh = s.svf(s.noise(), 300 + 1300 * np.sin(np.pi * s.ramp(0.4)), 1.0, "band")
    slosh *= s.env([(0, 0), (0.06, 1.0), (0.4, 0.5), (0.85, 0.0)])
    gurgle = sum(s.ring(s.rng.uniform(120, 320), s.rng.uniform(0.02, 0.05), s.rng.uniform(0.02, 0.4),
                        chirp=s.rng.uniform(2, 5)) * s.rng.uniform(0.2, 0.4) for _ in range(8))
    roar = s.band(s.noise(), 60, 700) * s.env([(0, 0), (0.1, 0.8), (0.85, 0.0)])
    return slosh + gurgle + roar * 0.6 + s.thump(0.0, 110, 55, 0.07, 0.6)


@sound("spells/icewall_rise", 1.0, 2000, "spell", 9, -12.0, clip=1.3, fade=0.08)
def icewall_rise(s):
    """Ice Wall: ice cracking and growing upward, ending in a solid set."""
    grow = s.ramp(0.5)
    crack = s.crackles(900, 0.0, 0.55, 2000, 11000, 0.0012, 1.0) * (0.3 + grow)
    creak_f = 300 + 900 * grow
    creak = s.svf(s.saw(creak_f), 1200 + 1800 * grow, 5.0, "band")
    creak *= s.env([(0, 0), (0.05, 0.4), (0.5, 0.8), (0.55, 0.0)]) * (1.0 + 0.6 * s.tone(23))
    grind = s.band(s.noise(), 60, 500) * s.env([(0, 0), (0.1, 0.7), (0.5, 0.5), (0.6, 0.0)])
    sets = s.thump(0.5, 140, 70, 0.08, 0.8) + s.click(0.5, 4000, 0.8, 0.003, 0.7)
    ring = sum(s.ring(f, 0.25, 0.5) * 0.12 for f in (1975.5, 2959.0, 3951.0))
    return crack * 0.7 + creak * 0.5 + grind * 0.6 + sets + ring


@sound("spells/icewall_break", 1.3, 2000, "spell", 9, -11.0, clip=1.3, fade=0.1)
def icewall_break(s):
    """Ice Wall destroyed or melted: a heavy shatter and tinkling fragments."""
    glass = s.crackles(1500, 0.0, 0.35, 2500, 12000, 0.0015, 1.0) * s.decay(0.0005, 0.25)
    thud = s.thump(0.0, 120, 50, 0.15, 1.0)
    tinkle = sum(s.ring(s.rng.uniform(2500, 7000), s.rng.uniform(0.03, 0.09),
                        s.rng.uniform(0.1, 1.0)) * s.rng.uniform(0.05, 0.15) for _ in range(18))
    return glass + thud + tinkle + s.burst(0.0, 0.005, 0.2, 100, 1500, 0.6)


@sound("spells/leap", 0.8, 1500, "spell", 8, -13.0, clip=1.3, fade=0.08)
def leap(s):
    """Wind Leap: a gust that launches the caster."""
    fc = 400 + 2800 * s.env([(0, 0), (0.08, 1.0), (0.8, 0.15)])
    gust = s.svf(s.noise(), fc, 0.8, "band") * s.env([(0, 0), (0.02, 1.0), (0.25, 0.6), (0.8, 0.0)], 1.4)
    whump = s.thump(0.0, 110, 50, 0.07, 0.9)
    flutter = s.band(s.noise(), 800, 3000) * (0.5 + 0.5 * s.tone(26))
    flutter *= s.env([(0, 0), (0.1, 0.5), (0.6, 0.0)])
    return gust * 1.2 + whump + flutter * 0.4


@sound("spells/sanctuary_bloom", 1.5, 2000, "spell", 9, -13.0, fade=0.1)
def sanctuary_bloom(s):
    """Sanctuary Rune: a warm choir-like swell blooming open, with sparkle."""
    env = s.env([(0, 0), (0.35, 1.0), (0.8, 0.7), (1.5, 0.0)], 1.3)
    x = sum(np.sin(2 * np.pi * (f + det) * s.t + s.rng.uniform(0, 6.28)) * amp
            for f, amp in ((261.63, 0.5), (329.63, 0.35), (392.0, 0.3), (523.25, 0.2)) for det in (-0.6, 0.6))
    x *= env * (1.0 + 0.25 * s.tone(2.5))
    sparkle = s.band(s.noise(), 4000, 10000) * env * 0.08
    x += sparkle + s.bell(1046.5, 0.25, 0.4, 0.3) + s.bell(1568.0, 0.35, 0.4, 0.25)
    return x


@sound("spells/sanctuary_loop", 4.0, 900, "spell", 6, -22.0, sr=SR_LO, loop=True)
def sanctuary_loop(s):
    """Sanctuary field: a warm, shimmering choir chord (seamless loop)."""
    x = np.zeros(s.n)
    for ratio, amp in ((1.0, 0.5), (1.25, 0.35), (1.5, 0.3), (2.0, 0.18), (3.0, 0.06)):
        for det in (-1, 1):
            f = round(261.63 * ratio * s.seconds + det) / s.seconds  # whole cycles per loop
            x += np.sin(2 * np.pi * f * s.t + s.rng.uniform(0, 6.28)) * amp
    x *= s.wobble((1, 2, 3), 0.3)
    return x * 0.5 + s.loop_band(s.noise(), 5000, 11000) * 0.03 * s.wobble((5, 7), 0.8)


@sound("spells/glyph_arm", 0.4, 500, "spell", 7, -22.0, fade=0.04)
def glyph_arm(s):
    """Snare Glyph arming: a quiet rune locking into place."""
    x = s.click(0.0, 2500, 1.2, 0.002, 0.6) + s.thump(0.0, 220, 150, 0.03, 0.5)
    x += s.bell(659.25, 0.06, 0.08, 0.35) + s.bell(987.77, 0.12, 0.12, 0.35)
    return x


@sound("spells/glyph_trigger", 1.3, 2500, "spell", 9, -10.0, clip=1.8, fade=0.1)
def glyph_trigger(s):
    """Snare Glyph going off: a sharp snap, a blast and a frost hiss."""
    snap = s.biquad(s.noise() * s.decay(0.0002, 0.004), "highpass", 2500) * 1.6
    boom = s.thump(0.005, 95, 35, 0.25, 1.1)
    blast = s.svf(s.noise(), 300 + 5000 * np.exp(-s.t / 0.12), 0.8, "low") * s.decay(0.003, 0.22)
    frost = s.crackles(500, 0.02, 0.6, 3000, 11000, 0.0012, 0.6) * np.exp(-s.t / 0.4)
    return snap + boom + blast * 1.1 + frost


@sound("spells/rime_burst", 1.2, 2000, "spell", 9, -12.0, clip=1.3, fade=0.1)
def rime_burst(s):
    """Rime Rune: a burst of freezing air spreading with crackling frost."""
    gust = s.svf(s.noise(), 4500 * np.exp(-s.t / 0.3) + 600, 0.9, "band")
    gust *= s.env([(0, 0), (0.03, 1.0), (0.4, 0.5), (1.2, 0.0)])
    frost = s.crackles(700, 0.03, 0.9, 2500, 11000, 0.0012, 0.8) * s.env([(0, 0), (0.1, 1.0), (1.0, 0.0)])
    x = gust + frost + s.thump(0.0, 150, 70, 0.08, 0.6)
    x += s.bell(2349.3, 0.05, 0.3, 0.2) + s.bell(3136.0, 0.12, 0.3, 0.15)
    return x


@sound("spells/rime_loop", 4.0, 900, "spell", 6, -22.0, sr=SR_LO, loop=True)
def rime_loop(s):
    """Rime field: creaking frost under a cold wind (seamless loop)."""
    wind = s.loop_band(s.noise(), 300, 2500) * s.wobble((1, 2, 3), 0.6) * 0.5
    whistle = s.loop_filter(s.noise(), lambda f: np.exp(-((f - 1350) / 50.0) ** 2)) * 0.3
    whistle *= np.clip(s.wobble((1, 2), 1.0) - 0.8, 0, None)

    def creak(k):
        m = s.count(s.rng.uniform(0.12, 0.25))
        tt = D.tvec(m, s.sr)
        f = s.rng.uniform(500, 900) * (1.0 + 0.4 * tt / tt[-1])
        y = s.loop_band(D.saw(f, s.sr, m), 600, 3500) * np.sin(np.pi * tt / tt[-1]) ** 2
        return y * (1.0 + 0.8 * np.sign(np.sin(2 * np.pi * s.rng.uniform(25, 45) * tt))) * 0.15
    creaks = s.events(s.rng.uniform(0, s.seconds, 5), creak)
    return wind + whistle + creaks + s.crackles(18, 0.0, s.seconds, 3000, 11000, 0.0012, 0.9, circular=True)


@sound("spells/bulwark_rise", 1.0, 2000, "spell", 9, -12.0, clip=1.4, fade=0.08)
def bulwark_rise(s):
    """Stone Bulwark: stone grinding up out of the floor, settling with a thud."""
    env = s.env([(0, 0), (0.05, 1.0), (0.4, 0.9), (0.45, 0.0)])
    rumble = s.band(s.noise(), 30, 400) * env
    grind = s.band(s.noise(), 300, 1800) * env * (1.0 + 0.6 * s.tone(17))
    grit = s.crackles(400, 0.0, 0.45, 1000, 6000, 0.002, 0.6)
    settle = s.thump(0.42, 90, 45, 0.12, 1.0) + s.burst(0.42, 0.003, 0.08, 60, 1200, 0.6)
    return rumble + grind * 0.6 + grit + settle


@sound("spells/bulwark_break", 1.3, 2000, "spell", 9, -11.0, clip=1.4, fade=0.1)
def bulwark_break(s):
    """Stone Bulwark destroyed: a crack, crumbling rubble and dust."""
    crack = s.click(0.0, 1500, 0.6, 0.006, 1.0)
    boom = s.thump(0.0, 85, 40, 0.18, 1.0)
    debris = np.zeros(s.n)
    for _ in range(14):
        t0 = s.rng.uniform(0.05, 0.9)
        debris += s.thump(t0, s.rng.uniform(160, 300), s.rng.uniform(80, 140), s.rng.uniform(0.02, 0.05),
                          s.rng.uniform(0.15, 0.4))
    rubble = s.crackles(500, 0.02, 1.0, 600, 5000, 0.003, 0.7) * np.exp(-s.t / 0.5)
    dust = s.burst(0.05, 0.05, 0.4, 400, 3000, 0.3)
    return crack + boom + debris + rubble + dust


@sound("world/marsh_loop", 8.0, 1200, "world", 1, -28.0, sr=SR_LO, loop=True)
def marsh_loop(s):
    """A marsh at night: sparse frogs, crickets, lapping water, a low air bed."""
    bed = s.loop_band(s.noise(), 80, 700) * 0.12 * s.wobble((1, 2), 0.5)
    lap = s.loop_band(s.noise(), 200, 1500) * 0.2 * np.clip(s.wobble((3, 5, 7), 1.0) - 0.6, 0, None)

    def frog(k):
        m = s.count(s.rng.uniform(0.18, 0.32))
        tt = D.tvec(m, s.sr)
        f = s.rng.uniform(260, 520)
        pulses = (0.5 + 0.5 * np.sin(2 * np.pi * s.rng.uniform(22, 34) * tt)) ** 3
        y = (np.sin(2 * np.pi * f * tt) + 0.5
             * np.sin(2 * np.pi * 2.02 * f * tt)) * pulses * np.sin(np.pi * tt / tt[-1])
        return y * s.rng.uniform(0.2, 0.45)

    def cricket(k):
        m = s.count(s.rng.uniform(0.6, 1.2))  # a short trill of chirps
        tt = D.tvec(m, s.sr)
        chirp = (np.sin(2 * np.pi * 45 * tt) > 0.3) * (np.sin(2 * np.pi * 3 * tt) > -0.2)
        chirp = chirp * np.sin(2 * np.pi * s.rng.uniform(4200, 4800) * tt)
        return s.loop_band(chirp * np.sin(np.pi * tt / tt[-1]), 3000, None) * s.rng.uniform(0.02, 0.04)
    frogs = s.events(s.rng.uniform(0, s.seconds, 6), frog)
    crickets = s.events(s.rng.uniform(0, s.seconds, 3), cricket)
    return bed + lap + frogs + crickets + s.crackles(1.5, 0.0, s.seconds, 900, 3000, 0.004, 0.6, circular=True)


@sound("world/water_loop", 6.0, 900, "world", 2, -26.0, sr=SR_LO, loop=True)
def water_loop(s):
    """A water channel flowing: broadband rush with burbling (seamless loop)."""
    rush = s.pink(150, 5000) * 0.5 * s.wobble((2, 3, 7), 0.25)
    low = s.brown(50, 400) * 0.4

    def bubble(k):
        m = s.count(0.06)
        tt = D.tvec(m, s.sr)
        f = s.rng.uniform(400, 1400)
        return s.sweep(f * (1 + 6 * tt)) * np.exp(-tt / s.rng.uniform(0.01, 0.025))
    return rush + low + s.events(s.rng.uniform(0, s.seconds, 140), lambda k: bubble(k) * s.rng.uniform(0.05, 0.25))


@sound("world/forge_loop", 6.0, 1400, "world", 2, -25.0, sr=SR_LO, loop=True)
def forge_loop(s):
    """A forge: fire roar, the bellows breathing and distant hammering."""
    roar = s.brown(40, 900) * 0.4 * s.wobble((5, 11, 17), 0.3)
    pump = np.clip(np.sin(2 * np.pi * 2 * s.t / s.seconds), 0, None) ** 1.5  # two pumps per loop
    bellows = s.loop_band(s.noise(), 200, 2500) * pump * 0.35

    def hammer(k):
        m = s.count(0.5)
        tt = D.tvec(m, s.sr)
        y = np.zeros(m)
        for f, tau, amp in ((1210, 0.2, 0.5), (2350, 0.12, 0.35), (3570, 0.08, 0.25), (5130, 0.05, 0.15)):
            y += np.sin(2 * np.pi * f * tt) * np.exp(-tt / tau) * amp
        y += np.sin(2 * np.pi * 110 * tt) * np.exp(-tt / 0.03) * 0.5
        return s.loop_band(y, 80, 3500) * np.clip(tt / 0.001, 0, 1) * (0.5 if k % 3 == 2 else 0.35)
    times = np.array([0.6, 1.2, 1.8, 3.6, 4.2, 4.8]) + s.rng.uniform(-0.03, 0.03, 6)
    hammers = s.events(times, hammer)
    return roar + bellows + hammers + s.crackles(6, 0.0, s.seconds, 900, 6000, 0.003, 0.8, circular=True)


@sound("world/lava_loop", 6.0, 1100, "world", 2, -25.0, sr=SR_LO, loop=True)
def lava_loop(s):
    """Lava: a low roar with slow bubbling blorps and spits (seamless loop)."""
    roar = s.brown(25, 400) * 0.7 * s.wobble((1, 3, 5), 0.3)
    hiss = s.loop_band(s.noise(), 1500, 6000) * 0.05

    def blorp(k):
        m = s.count(0.3)
        tt = D.tvec(m, s.sr)
        f = s.rng.uniform(70, 160) * (1 + 2.5 * tt)
        return s.sweep(f) * np.exp(-tt / 0.07) * np.clip(tt / 0.01, 0, 1)
    blorps = s.events(s.rng.uniform(0, s.seconds, 14), lambda k: blorp(k) * s.rng.uniform(0.3, 0.7))
    spits = s.crackles(4, 0.0, s.seconds, 800, 5000, 0.004, 0.8, circular=True)
    return roar + hiss + blorps + spits


@sound("world/library_loop", 8.0, 700, "world", 1, -30.0, sr=SR_LO, loop=True)
def library_loop(s):
    """An arcane library: a quiet beating hum, air, now and then a page."""
    hum = np.zeros(s.n)
    for cycles, amp in ((880, 0.3), (882, 0.3), (1320, 0.12), (1764, 0.08)):    # 110 Hz family, beating
        hum += np.sin(2 * np.pi * cycles * s.t / s.seconds + s.rng.uniform(0, 6.28)) * amp
    hum *= s.wobble((1, 2), 0.3)
    air = s.pink(100, 4000) * 0.04

    def page(k):
        m = s.count(0.35)
        y = s.rng.standard_normal(m) * D.env_points([(0, 0), (0.05, 1.0), (0.2, 0.4), (0.35, 0.0)], s.sr, m)
        return s.loop_band(y, 1500, 7000) * 0.12
    pages = s.events(s.rng.uniform(0, s.seconds, 2), page)
    chime = s.events([s.rng.uniform(0, s.seconds)], lambda k: D.damped_sine(2093.0, 0.6, s.sr, s.count(2.0)) * 0.04)
    return hum * 0.5 + air + pages + chime


@sound("world/harbor_loop", 8.0, 2048, "world", 1, -28.0, sr=SR_LO, loop=True)
def harbor_loop(s):
    """A frozen harbour: wind, creaking ice and timber, a slow slosh."""
    wind = s.loop_band(s.noise(), 80, 900) * 0.35 * s.wobble((1, 2, 3), 0.7)
    gusts = s.loop_band(s.noise(), 400, 1800) * 0.2 * np.clip(s.wobble((1, 3), 1.0) - 0.7, 0, None)
    slosh = s.brown(40, 500) * 0.25 * s.wobble((2, 3), 0.6)

    def creak(k):
        m = s.count(s.rng.uniform(0.3, 0.6))
        tt = D.tvec(m, s.sr)
        f = s.rng.uniform(140, 260) * (1.0 + s.rng.uniform(-0.3, 0.3) * tt / tt[-1])
        y = s.loop_band(D.saw(f, s.sr, m), 200, 2500) * np.sin(np.pi * tt / tt[-1]) ** 2
        return y * (0.7 + 0.6 * (np.sin(2 * np.pi * s.rng.uniform(12, 25) * tt) > 0)) * s.rng.uniform(0.12, 0.25)
    creaks = s.events(s.rng.uniform(0, s.seconds, 5), creak)
    ice = s.crackles(3, 0.0, s.seconds, 1500, 8000, 0.003, 0.7, circular=True)
    return wind + gusts + slosh + creaks + ice


@sound("world/fire_loop", 4.0, 700, "world", 2, -23.0, sr=SR_LO, loop=True)
def fire_loop(s):
    """A brazier: a bigger fire than torch_loop, roaring with pops and snaps."""
    roar = s.brown(40, 700) * 0.6 * s.wobble((3, 7, 13), 0.4)
    hiss = s.pink(300, 6000) * 0.3 * s.wobble((2, 5, 11), 0.35)
    pops = s.crackles(22, 0.0, 4.0, 900, 7000, 0.0025, 1.6, circular=True)
    snaps = s.crackles(4, 0.0, 4.0, 600, 4000, 0.006, 1.6, circular=True)
    return roar + hiss + pops + snaps


@sound("world/teleport", 1.2, 1400, "world", 7, -14.0, fade=0.1)
def teleport(s):
    """A teleporter: air sucked in, a rising shimmer and a bright pop out."""
    suck = s.svf(s.noise(), 400 + 4000 * s.ramp(0.5), 1.2, "band")
    suck *= s.env([(0, 0), (0.45, 1.0), (0.5, 0.2), (1.2, 0.0)], 1.5)
    rise = s.sweep(300 + 900 * s.ramp(0.5))
    rise *= s.env([(0, 0), (0.4, 0.6), (0.5, 0.0)])
    pop = s.thump(0.5, 200, 80, 0.06, 0.8) + s.click(0.5, 3000, 0.7, 0.003, 0.7)
    tail = s.bell(1318.5, 0.5, 0.35, 0.35) + s.bell(1975.5, 0.55, 0.3, 0.25)
    shimmer = s.band(s.noise(), 4000, 11000) * s.decay(0.01, 0.25, 0.5) * 0.25
    return suck * 0.8 + rise * 0.4 + pop + tail + shimmer


@sound("world/jump_pad", 0.7, 1400, "world", 7, -15.0, clip=1.3, fade=0.06)
def jump_pad(s):
    """A jump pad: a springy thump and a rising rush of air."""
    thump = s.thump(0.0, 120, 70, 0.06, 1.0)
    boing = s.sweep(180 + 420 * s.ramp(0.2)) * s.decay(0.003, 0.12)
    rush = s.svf(s.noise(), 600 + 3000 * s.env([(0, 0), (0.15, 1.0), (0.7, 0.3)]), 1.0,
                 "band") * s.env([(0, 0), (0.05, 1.0), (0.7, 0.0)], 1.4)
    return thump + boing * 0.4 + rush


@sound("world/gate_open", 2.6, 2000, "world", 5, -16.0, sr=SR_LO, clip=1.3, fade=0.12)
def gate_open(s):
    """A portcullis or gate: a chain rattling over a winch, stone grinding, a final clank."""
    env = s.env([(0, 0), (0.1, 1.0), (2.1, 1.0), (2.2, 0.0)])
    links = np.zeros(s.n)
    for k in range(int(2.1 * 14)):
        t0 = 0.05 + k / 14 + s.rng.uniform(-0.01, 0.01)
        for f, tau in ((s.rng.uniform(2200, 2800), 0.03), (s.rng.uniform(3800, 4600), 0.02)):
            links += s.ring(f, tau, t0) * s.rng.uniform(0.1, 0.25)
    grind = s.band(s.noise(), 60, 700) * env * (1.0 + 0.4 * s.tone(7))
    clank = s.thump(2.15, 90, 50, 0.15, 1.0) + s.click(2.15, 1500, 0.7, 0.008, 0.8)
    for f, tau in ((610, 0.3), (1287, 0.2), (2023, 0.12)):
        clank += s.ring(f, tau, 2.15) * 0.15
    return links + grind * 0.6 + clank


@sound("world/wood_break", 1.0, 1800, "world", 7, -13.0, clip=1.4, fade=0.08)
def wood_break(s):
    """Breakable wood: a crack, splintering and knocking planks."""
    crack = s.click(0.0, 2200, 0.6, 0.005, 1.2)
    splinter = s.crackles(1200, 0.0, 0.25, 1000, 8000, 0.002, 1.0) * s.decay(0.001, 0.15)
    knocks = np.zeros(s.n)
    for _ in range(6):
        t0 = s.rng.uniform(0.05, 0.6)
        f0 = s.rng.uniform(160, 320)
        for ratio, tau, amp in ((1.0, 0.05, 1.0), (2.31, 0.035, 0.5), (3.93, 0.02, 0.3)):
            knocks += s.ring(f0 * ratio, tau, t0) * amp * s.rng.uniform(0.15, 0.35)
    return crack + splinter + knocks + s.thump(0.0, 130, 70, 0.05, 0.6)


def _music_note(s, f, t0, dur, amp):
    """A plucked-and-bowed note: FM bell attack plus a soft sustained pad."""
    tt = D.tvec(s.count(dur), s.sr)
    pad = (np.sin(2 * np.pi * f * tt) + 0.3 * np.sin(2 * np.pi * f * 2.001 * tt)) * amp * 0.25
    pad *= np.sin(np.pi * np.clip(tt / dur, 0, 1)) ** 2
    return D.place(s.bell(f, t0, dur * 0.5, amp * 0.6), pad, s.count(t0), circular=True)


def menu_theme(s):
    """A slow minor-key theme over a drone; the last second's tails crossfade into the start, so it loops."""
    drone = (s.tone(55.0) * 0.5 + s.tone(82.5) * 0.3) * s.wobble((1, 2), 0.2)
    melody = [220.0, 261.63, 246.94, 196.0, 220.0, 293.66, 261.63, 246.94, 220.0, 196.0, 174.61, 220.0]
    x = drone * 0.4
    for k, f in enumerate(melody):
        x = x + _music_note(s, f, 2.0 * k, 2.4, 0.5)
        x = x + _music_note(s, f * 0.5, 2.0 * k, 2.4, 0.25)
    return D.crossfade_loop(x, s.count(1.0))


def last_ten_bed(s):
    """The last ten seconds: a pulsing low drone at 120 bpm."""
    pulse, tick = np.zeros(s.n), np.zeros(s.n)
    for k in range(8):
        pulse += s.thump(k * 0.5, 90, 45, 0.12, 0.8)
        D.place(tick, D.damped_sine(1760, 0.03, s.sr, s.count(0.1)) * 0.25, s.count(k * 0.5 + 0.25), circular=True)
    return (s.tone(55.0) * 0.5 + s.tone(58.25) * 0.25) * 0.5 + pulse + tick


MUSIC = [("menu_theme", 25.0, -20.0, menu_theme), ("last_ten", 4.0, -18.0, last_ten_bed)]

# One spec per line of content/defs/voices.gdf, the source of the text; voice.py synthesises the placeholders.
VOICE_SPECS = [SoundSpec(line.sound, 0.0, V.audible(line.id), "voice", V.priority(line.id), V.EMOTION[line.id].target,
                         partial(V.line_sound, line), sr=V.VOICE_SR, fade=None)
               for v in V.load_script() for line in v.lines if line.id in V.EMOTION]
SOUNDS += VOICE_SPECS


GDF_HEADER = """\
// sounds.gdf -- generated by tools/content_gen/generate_assets.py. Do not edit by hand.
//
// sound "<path>" { file "sounds/<path>.wav"  volume <0..1>  loop true|false  audible <units>
//                   class footstep|spell|world|ui|voice  priority <0..10> }
//
// file      16-bit PCM mono WAV, 44100 Hz (22050 Hz where noted), peak -1 dBFS
// volume    linear gain that brings the file to its perceived-level target
// loop      true: the whole file loops seamlessly (loop start = first sample, end = last sample)
// audible   max audible distance in units; 0 = 2D/local sound (UI)
// priority  higher = more important; voices with lower priority are stolen first
"""
GDF_VOICES = """
// Voice lines (content/defs/voices.gdf): synthesised placeholders, replaced file-for-file
// by recordings. 22050 Hz."""


def write_gdf(path, volumes):
    lines = [GDF_HEADER]
    for specs in (SOUNDS[:-len(VOICE_SPECS)], VOICE_SPECS):
        width = max(len(s.path) for s in specs) + 2
        if specs is VOICE_SPECS:
            lines.append(GDF_VOICES)
        for s in specs:
            name = f'"{s.path}"'
            lines.append(f'sound {name:<{width}} {{ file "sounds/{s.path}.wav"  volume {volumes[s.path]:.2f}  '
                         f"loop {'true' if s.loop else 'false'}  audible {s.audible}  class {s.klass}  "
                         f"priority {s.priority} }}" + (f"  // {s.sr} Hz" if s.sr != SR else ""))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def render(spec: SoundSpec):
    """The mastered samples and the volume that brings them to the target loudness."""
    x = spec.func(Synth(C.rng_for(f"sound/{spec.path}"), spec.sr, spec.seconds, spec.variant))
    if spec.clip:
        x = D.soft_clip(x, spec.clip)
    if not spec.loop and spec.fade is not None:
        x = D.fade_edges(x, spec.sr, fade_out=spec.fade)
    x, lufs = D.master(x, spec.sr, spec.target, loop=spec.loop)
    if not spec.loop:    # make sure one-shots end in silence after saturation
        x = D.peak_normalise(D.fade_edges(x, spec.sr, fade_in=0.0005, fade_out=0.005))
    return x, float(min(1.0, 10 ** ((spec.target - lufs) / 20.0)))


def generate() -> list[str]:
    volumes, written = {}, []
    for spec in SOUNDS:
        x, vol = render(spec)
        path = C.out_path("sounds", spec.path + ".wav")
        D.write_wav(path, x, spec.sr)
        volumes[spec.path] = round(vol, 2)
        written.append(C.rel_content(path))
    path = C.out_path("sounds", "sounds.gdf")
    write_gdf(path, volumes)
    written.append(C.rel_content(path))
    for name, seconds, target, func in MUSIC:
        path = C.out_path("music", name + ".wav")
        x, _ = D.master(func(Synth(C.rng_for(f"music/{name}"), SR_LO, seconds)), SR_LO, target, loop=True)
        D.write_wav(path, x, SR_LO)
        written.append(C.rel_content(path))
    return written
