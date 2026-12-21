"""Small numpy DSP toolkit for synthesising placeholder sound effects.

Filters come in two flavours:
* causal IIR (biquad, state-variable filter with per-sample cutoff) for
  transients, so attacks stay crisp (no pre-ringing);
* FFT magnitude shaping, which is circular and therefore perfect for
  seamless loops (a loop rendered with only circular operations and
  integer-cycle modulations has no seam at all).
"""

from __future__ import annotations

import math
import struct
import wave
from pathlib import Path

import numpy as np

PEAK_DBFS = -1.0
PEAK_LINEAR = 10.0 ** (PEAK_DBFS / 20.0)


# ---------------------------------------------------------------------------
# sources
# ---------------------------------------------------------------------------

def tvec(n, sr):
    return np.arange(n, dtype=np.float64) / sr


def white(rng, n):
    return rng.standard_normal(n)


def shaped_noise(rng, n, sr, mag_fn):
    """Circular noise with an arbitrary magnitude spectrum mag_fn(freq_hz)."""
    spec = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1.0 / sr)
    out = np.fft.irfft(spec * mag_fn(f), n)
    s = out.std()
    return out / (s if s > 0 else 1.0)


def pink(rng, n, sr, lo=20.0, hi=None):
    hi = hi or sr / 2
    return shaped_noise(rng, n, sr, lambda f: np.where((f >= lo) & (f <= hi), 1.0 / np.sqrt(np.maximum(f, lo)), 0.0))


def brown(rng, n, sr, lo=20.0, hi=None):
    hi = hi or sr / 2
    return shaped_noise(rng, n, sr, lambda f: np.where((f >= lo) & (f <= hi), 1.0 / np.maximum(f, lo), 0.0))


def sine(freq, sr, n=None, phase=0.0):
    """freq: scalar or per-sample array (Hz)."""
    if np.isscalar(freq):
        return np.sin(2 * np.pi * freq * tvec(n, sr) + phase)
    ph = 2 * np.pi * np.cumsum(freq) / sr
    return np.sin(ph + phase)


def saw(freq, sr, n=None):
    """Band-limited-ish sawtooth (polyBLEP)."""
    f = np.full(n, float(freq)) if np.isscalar(freq) else np.asarray(freq, np.float64)
    inc = f / sr
    ph = np.cumsum(inc) % 1.0
    out = 2.0 * ph - 1.0
    # polyBLEP correction around the wrap
    t = ph / np.maximum(inc, 1e-9)
    m1 = ph < inc
    out[m1] -= (t[m1] + t[m1] - t[m1] * t[m1] - 1.0)
    t2 = (ph - 1.0) / np.maximum(inc, 1e-9)
    m2 = ph > 1.0 - inc
    out[m2] -= (t2[m2] * t2[m2] + t2[m2] + t2[m2] + 1.0)
    return out


def damped_sine(freq, tau, sr, n, t0=0.0, chirp=0.0, phase=0.0):
    """Exponentially decaying sine starting at t0 seconds. chirp: relative
    frequency change per second (e.g. 0.5 = +50%/s)."""
    out = np.zeros(n)
    i0 = int(round(t0 * sr))
    if i0 >= n:
        return out
    m = n - i0
    t = tvec(m, sr)
    f = freq * (1.0 + chirp * t)
    ph = 2 * np.pi * np.cumsum(f) / sr + phase
    out[i0:] = np.sin(ph) * np.exp(-t / tau)
    return out


def impulse_train(rng, n, sr, rate, t_start=0.0, t_end=None, circular=False):
    """Poisson-distributed impulse times; returns list of (index, amplitude)."""
    t_end = n / sr if t_end is None else t_end
    count = rng.poisson(rate * (t_end - t_start))
    times = rng.uniform(t_start, t_end, count)
    amps = rng.uniform(0.2, 1.0, count) ** 2
    idx = (times * sr).astype(int)
    if circular:
        idx %= n
    else:
        keep = idx < n
        idx, amps = idx[keep], amps[keep]
    return list(zip(idx.tolist(), amps.tolist()))


def place(out, snippet, i0, circular=False):
    """Add snippet into out at index i0 (wrapping if circular)."""
    n = len(out)
    m = len(snippet)
    if circular:
        idx = (np.arange(m) + i0) % n
        np.add.at(out, idx, snippet)
    else:
        end = min(n, i0 + m)
        if i0 < n:
            out[i0:end] += snippet[:end - i0]
    return out


# ---------------------------------------------------------------------------
# envelopes
# ---------------------------------------------------------------------------

def env_points(points, sr, n, curve=1.0):
    """Piecewise envelope through (time_s, level) points; curve > 1 makes
    segments ease in (exponential-ish feel)."""
    t = tvec(n, sr)
    ts = np.array([p[0] for p in points])
    ls = np.array([p[1] for p in points], np.float64)
    e = np.interp(t, ts, ls)
    if curve != 1.0:
        e = np.sign(e) * np.abs(e) ** curve
    return e


def exp_env(sr, n, attack, tau, t0=0.0):
    t = tvec(n, sr) - t0
    a = np.clip(t / max(attack, 1e-5), 0, 1)
    return np.where(t < 0, 0.0, a * np.exp(-np.clip(t - attack, 0, None) / tau))


# ---------------------------------------------------------------------------
# filters
# ---------------------------------------------------------------------------

def biquad_coeffs(kind, fc, sr, q=0.7071, gain_db=0.0):
    """RBJ cookbook coefficients (b0, b1, b2, a1, a2), normalised."""
    w0 = 2 * math.pi * min(fc, sr * 0.49) / sr
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2 * q)
    A = 10 ** (gain_db / 40.0)
    if kind == "lowpass":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "highpass":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "bandpass":           # constant 0 dB peak gain
        b = [alpha, 0.0, -alpha]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "peak":
        b = [1 + alpha * A, -2 * cw, 1 - alpha * A]
        a = [1 + alpha / A, -2 * cw, 1 - alpha / A]
    elif kind == "highshelf":
        sq = 2 * math.sqrt(A) * alpha
        b = [A * ((A + 1) + (A - 1) * cw + sq), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sq)]
        a = [(A + 1) - (A - 1) * cw + sq, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sq]
    else:
        raise ValueError(kind)
    return b[0] / a[0], b[1] / a[0], b[2] / a[0], a[1] / a[0], a[2] / a[0]


def biquad(x, kind, fc, sr, q=0.7071, gain_db=0.0):
    """Causal biquad (direct form II transposed)."""
    b0, b1, b2, a1, a2 = biquad_coeffs(kind, fc, sr, q, gain_db)
    out = [0.0] * len(x)
    z1 = z2 = 0.0
    for i, v in enumerate(np.asarray(x, np.float64).tolist()):
        y = b0 * v + z1
        z1 = b1 * v - a1 * y + z2
        z2 = b2 * v - a2 * y
        out[i] = y
    return np.array(out)


def svf(x, fc, sr, q=0.7071, mode="low"):
    """TPT state-variable filter with a per-sample (or scalar) cutoff.
    mode: low | band | high."""
    xs = np.asarray(x, np.float64).tolist()
    n = len(xs)
    fcs = np.full(n, float(fc)) if np.isscalar(fc) else np.asarray(fc, np.float64)
    g = np.tan(np.pi * np.clip(fcs, 10.0, sr * 0.45) / sr).tolist()
    k = 1.0 / q
    ic1 = ic2 = 0.0
    out = [0.0] * n
    want = {"low": 0, "band": 1, "high": 2}[mode]
    for i in range(n):
        gi = g[i]
        a1 = 1.0 / (1.0 + gi * (gi + k))
        a2 = gi * a1
        a3 = gi * a2
        v3 = xs[i] - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + a2 * ic1 + a3 * v3
        ic1 = 2.0 * v1 - ic1
        ic2 = 2.0 * v2 - ic2
        if want == 0:
            out[i] = v2
        elif want == 1:
            out[i] = v1
        else:
            out[i] = xs[i] - k * v1 - v2
    return np.array(out)


def fft_filter(x, sr, mag_fn):
    """Zero-phase circular filtering by a magnitude response mag_fn(f)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1.0 / sr)
    return np.fft.irfft(np.fft.rfft(x) * mag_fn(f), n)


def band_mag(lo=None, hi=None, order=2):
    """Butterworth-like magnitude: highpass at lo, lowpass at hi."""
    def fn(f):
        m = np.ones_like(f)
        if lo:
            m = m / np.sqrt(1.0 + (lo / np.maximum(f, 1e-3)) ** (2 * order))
        if hi:
            m = m / np.sqrt(1.0 + (f / hi) ** (2 * order))
        return m
    return fn


def fft_band(x, sr, lo=None, hi=None, order=2):
    return fft_filter(x, sr, band_mag(lo, hi, order))


def padded_fft_band(x, sr, lo=None, hi=None, order=2, pad_s=0.25):
    """Non-circular version for one-shot sounds (pads to avoid wrap-around)."""
    pad = int(pad_s * sr)
    y = fft_band(np.concatenate([x, np.zeros(pad)]), sr, lo, hi, order)
    return y[:len(x)]


def minimum_phase(mag, nfft):
    """Minimum-phase (causal) spectra with the magnitudes mag (..., nfft//2+1),
    by cepstral folding along the last axis."""
    c = np.fft.irfft(np.log(np.maximum(mag, 1e-6)), nfft, axis=-1)
    fold = np.zeros(nfft)
    fold[0] = 1.0
    fold[1:nfft // 2] = 2.0
    fold[nfft // 2] = 1.0
    return np.exp(np.fft.rfft(c * fold, nfft, axis=-1))


def ola_frame_centres(n, win):
    """Frame count and frame-centre sample positions of ola_filter for a
    signal of n samples (Hann frames of win samples, hop win // 2)."""
    hop = win // 2
    count = int(math.ceil((n + hop) / hop))
    return count, np.arange(count) * hop + win / 2 - hop


def ola_filter(x, mags, win, nfft):
    """Time-varying filtering by block convolution: x is cut into Hann frames
    of win samples at hop win // 2 (the windows sum to one), frame k is
    filtered by the minimum-phase filter with magnitudes mags[k] (nfft//2+1
    bins; ola_frame_centres says where frame k sits) and the frames are
    overlap-added. The filter's impulse response may be up to nfft - win
    samples long. Vectorised: no per-sample Python loop."""
    hop = win // 2
    n = len(x)
    count = mags.shape[0]
    assert nfft % hop == 0 and count == ola_frame_centres(n, win)[0]
    xp = np.zeros(count * hop + win)
    xp[hop:hop + n] = x
    idx = np.arange(count)[:, None] * hop + np.arange(win)[None, :]
    w = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(win) / win)
    y = np.fft.irfft(np.fft.rfft(xp[idx] * w, nfft, axis=1) * minimum_phase(mags, nfft), nfft, axis=1)
    blocks = nfft // hop
    out = np.zeros((count + blocks, hop))
    y = y.reshape(count, blocks, hop)
    for b in range(blocks):
        out[b:b + count] += y[:, b, :]
    return out.reshape(-1)[hop:hop + n]


def smooth(x, sr, seconds):
    """Zero-phase moving average with a Hann kernel of the given length
    (control-signal smoothing; the edges are held, not zero-padded)."""
    m = max(1, int(round(seconds * sr)))
    if m < 3:
        return np.asarray(x, np.float64)
    k = np.hanning(m)
    k /= k.sum()
    pad = m
    xp = np.concatenate([np.full(pad, x[0]), x, np.full(pad, x[-1])])
    return np.convolve(xp, k, mode="same")[pad:pad + len(x)]


def resample_linear(x, factor):
    """Pitch/speed change by linear interpolation: factor > 1 = higher and
    shorter."""
    n = int(len(x) / factor)
    return np.interp(np.arange(n) * factor, np.arange(len(x)), x)


def sample_hold(rng, n, sr, rate_lo, rate_hi, circular_n=None):
    """Random sample-and-hold gate (electric crackle)."""
    out = np.zeros(n)
    i = 0
    while i < n:
        step = int(sr / rng.uniform(rate_lo, rate_hi))
        out[i:i + step] = rng.uniform(0, 1) ** 1.5
        i += step
    return out


def soft_clip(x, drive=1.0):
    return np.tanh(x * drive) / np.tanh(drive)


def fade_edges(x, sr, fade_in=0.001, fade_out=0.01):
    n = len(x)
    a = min(n, max(1, int(fade_in * sr)))
    b = min(n, max(1, int(fade_out * sr)))
    y = x.copy()
    y[:a] *= np.linspace(0, 1, a)
    y[n - b:] *= np.linspace(1, 0, b)
    return y


def remove_dc(x):
    return x - x.mean()


# ---------------------------------------------------------------------------
# loudness and normalisation
# ---------------------------------------------------------------------------

def k_weight(x, sr):
    """Approximate ITU-R BS.1770 K-weighting (high shelf + RLB high-pass)."""
    def mag(f):
        shelf_db = 4.0 / (1.0 + (1500.0 / np.maximum(f, 1e-3)) ** 2)
        hp = 1.0 / np.sqrt(1.0 + (38.0 / np.maximum(f, 1e-3)) ** 4)
        return 10 ** (shelf_db / 20.0) * hp
    pad = int(0.1 * sr)
    y = fft_filter(np.concatenate([x, np.zeros(pad)]), sr, mag)
    return y[:len(x)]


def loudness(x, sr, loop=False):
    """Maximum momentary loudness (400 ms windows, 100 ms hop) in LUFS-like
    units. Short sounds are zero-padded to one window; loops are measured
    circularly."""
    y = k_weight(np.tile(x, 2) if loop else x, sr)
    win = int(0.4 * sr)
    hop = int(0.1 * sr)
    if len(y) < win:
        y = np.concatenate([y, np.zeros(win - len(y))])
    sq = y * y
    c = np.concatenate([[0.0], np.cumsum(sq)])
    best = 0.0
    for s in range(0, len(y) - win + 1, hop):
        best = max(best, (c[s + win] - c[s]) / win)
    return -0.691 + 10.0 * math.log10(max(best, 1e-12))


def peak_normalise(x, peak=PEAK_LINEAR):
    p = np.max(np.abs(x))
    return x * (peak / p) if p > 0 else x


def master(x, sr, target_lufs, loop=False, max_drive=4.0):
    """Peak-normalise to -1 dBFS, then raise perceived level toward the target
    with gentle tanh saturation (keeping the -1 dBFS peak). Returns
    (signal, measured_lufs). Sounds that end up louder than the target are
    compensated by the 'volume' field written to sounds.gdf."""
    x = peak_normalise(remove_dc(x))
    lufs = loudness(x, sr, loop)
    drive = 1.0
    while lufs < target_lufs - 0.5 and drive < max_drive:
        drive *= 1.25
        y = peak_normalise(soft_clip(x, drive))
        lufs = loudness(y, sr, loop)
        if lufs >= target_lufs - 0.5 or drive >= max_drive:
            x = y
            break
    return x, lufs


def to_pcm16(x):
    return np.clip(np.round(x * 32767.0), -32768, 32767).astype("<i2")


def write_wav(path: Path, x, sr):
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = to_pcm16(x)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())


def read_wav(path: Path):
    with wave.open(str(path), "rb") as w:
        ch, sw, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        data = w.readframes(n)
    x = np.frombuffer(data, "<i2").astype(np.float64) / 32767.0
    return x, sr, ch, sw


def crossfade_loop(x, fade_n):
    """Make x[:len-fade_n] loop seamlessly by crossfading its tail into its
    head (equal power). Input length L + fade_n -> output length L."""
    L = len(x) - fade_n
    out = x[:L].copy()
    t = np.linspace(0, 1, fade_n, endpoint=False)
    fin = np.sin(t * np.pi / 2)
    fout = np.cos(t * np.pi / 2)
    out[:fade_n] = x[:fade_n] * fin + x[L:L + fade_n] * fout
    return out
