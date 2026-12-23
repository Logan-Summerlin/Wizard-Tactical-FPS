"""The eight music demos. Each function composes one and returns the song with its mix settings.

Usage: python3 demos.py [name ...]   writes <name>.wav and <name>.mid into music/demos; without a name, all eight.
"""

import pathlib
import sys

import numpy as np
from pedalboard import Bitcrush, Chorus, Compressor, HighShelfFilter, HighpassFilter, LowpassFilter, PeakFilter

from studio import (
    N,
    Song,
    choir,
    chop,
    chord,
    drums,
    duck,
    fm_bell,
    fm_ep,
    fx,
    gm,
    gurdy,
    highpass,
    lute,
    organ_bass,
    pad,
    reese,
    reverb,
    seq,
    shift,
    sub,
    sweep,
)

# Drum voices. "tune" is the sampler pitch: breaks of the time were sped up, so they sit above the recorded pitch.
BREAK = dict(
    k=dict(note=36, tune=2, len=0.28, gain=1.15),
    s=dict(note=38, kit=8, tune=2.5, len=0.3),
    g=dict(note=38, kit=32, tune=3, len=0.12, gain=0.8, late=0.004),
    h=dict(note=42, tune=1, len=0.12, gain=0.5, pan=0.2),
    o=dict(note=46, tune=1, len=0.3, gain=0.42, pan=0.2),
    r=dict(note=51, kit=32, tune=1, len=0.7, gain=0.5, pan=-0.25),
    c=dict(note=49, len=2.2, gain=0.55, pan=-0.15),
    t=dict(note=54, tune=1, len=0.2, gain=0.4, pan=-0.35),
    x=dict(note=37, tune=1, len=0.12, gain=0.8, pan=-0.2),
    b=dict(note=70, tune=0, len=0.1, gain=0.55, pan=0.4),
)


def breakbeat(song, pattern, kit=BREAK, ops=(), bits=12, drive=1.7, room=0.16, top=13000, **kw):
    """The sampler treatment: small room, chops, saturation, 12-bit, hard compression."""
    x = drums(song, pattern, kit, **kw)
    x = x / (np.abs(x).max() + 1e-9)
    x = x + room * reverb(x, t60=0.45, pre=0.002, bright=0.8, seed=4)
    x = chop(song, x, *ops)
    x = np.tanh(drive * x) / np.tanh(drive)
    return fx(
        x,
        HighpassFilter(38),
        Bitcrush(bits),
        Compressor(threshold_db=-17, ratio=4, attack_ms=7, release_ms=70),
        PeakFilter(3800, 2.0, 0.8),
        LowpassFilter(top),
    )


def ending(p, bar, crash="7"):
    """One last hit on the downbeat after the final bar."""
    p = {k: (v + ["." * 16] * bar)[:bar] for k, v in ({**p} if crash == "." else {"c": [], **p}).items()}
    return {k: v + [{"k": "9", "c": crash}.get(k, ".") + "." * 15] for k, v in p.items()}


def fin(beat, beats, notes, vel=84):
    return [(beat, beats, m, vel) for m in chord(notes)]


def kicks(pattern, voice="k", meter=4):
    return [
        b * meter + s * meter / len(bar.replace(" ", ""))
        for b, bar in enumerate(pattern[voice])
        for s, c in enumerate(bar.replace(" ", ""))
        if c in "56789"
    ]


def arp(chords, order, step=0.25, each=4.0, start=0.0, vel=80, gate=1.6):
    """Broken chords: order is indices into the chord, '.' rests; one chord every `each` beats."""
    out, o = [], order.replace(" ", "")
    for c, ch in enumerate(chords):
        for s in range(int(each / step)):
            k = o[s % len(o)]
            if k != ".":
                out.append(
                    (start + c * each + s * step, step * gate, ch[int(k) % len(ch)], vel + (10 if s % 4 == 0 else 0))
                )
    return out


def comp(chords, hits, each=4.0, start=0.0, vel=80):
    """hits: 'beat:length ...' played for every chord."""
    h = [tuple(map(float, x.split(":"))) for x in hits.split()]
    return [(start + c * each + b, d, m, vel) for c, ch in enumerate(chords) for b, d in h if b < each for m in ch]


def hold(chords, each=4.0, start=0.0, vel=80, gate=1.0):
    return [(start + c * each, each * gate, m, vel) for c, ch in enumerate(chords) for m in ch]


R = "." * 16

HEAVY = {**BREAK, "k": {**BREAK["k"], "body": 0.9, "len": 0.32}, "s": {**BREAK["s"], "body": 0.75, "len": 0.32}}

SOFT = {
    **BREAK,
    "k": dict(note=36, kit=32, tune=1, len=0.3, gain=1.0, body=0.45),
    "s": dict(note=38, kit=32, tune=1.5, len=0.28, body=0.35, late=0.004),
    "g": dict(note=38, kit=40, tune=2, len=0.14, gain=0.8),
}


def S(text, beats, start=0, vel=90, gate=1.0):
    """seq() that refuses a phrase of the wrong length."""
    got = sum(float(x.split(":")[1].rstrip("!?")) for x in text.split())
    assert abs(got - beats) < 1e-6, f"{got} beats, not {beats}: {text}"
    return seq(text, start, vel, gate)


def P(intro, bars, **v):
    """Drum bars: voice=bar or a list that repeats; voice_ does the same for the intro."""
    out = {}
    for k, x in v.items():
        x = [x] if isinstance(x, str) else x
        row = out.setdefault(k.rstrip("_"), [R] * (intro + bars))
        if k.endswith("_"):
            row[:intro] = [x[i % len(x)] for i in range(intro)]
        else:
            row[intro:] = [x[i % len(x)] for i in range(bars)]
    return ending(out, intro + bars)


def slow(ev, k=2, frm=0, to=0):
    return [(to + (b - frm) * k, d * k, m, v) for b, d, m, v in ev]


def rolling(roots, start, each=8, vel=100):
    """Liquid sub line: long root, short answers."""
    return [
        x
        for k, r in enumerate(roots)
        for x in S(
            f"{r}:1.4 r:.35 {r}:.7 {r}:1.3 r:.25 {r}:1.2 r:.3 {r}:.5 r:.25 {r}:1.5 r:.25", 8, start + each * k, vel
        )
    ]


# The sparse kit of Undertow: rim shots for a backbeat, a deep kick, shakers.
DEEP = {
    **HEAVY,
    "x": dict(note=37, kit=0, tune=-2, len=0.2, gain=1.0),
    "b": dict(note=70, tune=4, len=0.05, gain=0.4, pan=-0.35),
    "h": dict(note=42, tune=3, len=0.05, gain=0.3, pan=0.3),
}


def deep_kit(s, p, level=-19.5, **kw):
    s.add("drums", breakbeat(s, p, DEEP, **{**dict(drive=1.5, room=0.3, bits=13), **kw}), level, hall=0.22, echo_=0.12)
    return kicks(p, meter=kw.get("meter", 4))


def viol(s, ev, level=-19.5, hall=0.6, swell=0.5, low=0.6, name="solo viol", pan=0.0, echo_=0.1, top=41):
    """The solo voice of Undertow: viola with a cello under it."""
    x = fx(gm(s, ev, top, swell=swell) + low * gm(s, ev, 42, swell=swell, seed=5), HighShelfFilter(4500, -3))
    if pan:
        x = np.stack([x[0] * min(1, 1 - pan), x[1] * min(1, 1 + pan)])
    s.add(name, x, level, hall=hall, echo_=echo_, notes=ev, program=top)


def lutes(s, ev, level=-21, echo_=0.55, hall=0.4, **kw):
    s.add(
        "lute",
        lute(s, ev, **{**dict(damp=0.9972, pan=0.2, seed=3), **kw}),
        level,
        hall=hall,
        echo_=echo_,
        notes=ev,
        program=24,
    )


def dark_pad(s, ev, level=-26, cut=(220, 900), gain=None):
    s.add("pad", pad(s, ev, cut, 0.05, att=1.3), level, hall=0.5, gain=gain, notes=ev, program=89)


def pulses(roots, start, each=8, text="{r}:3 r:2.5 {r}:.4 r:.1 {r}:1 r:1", vel=104):
    return [x for k, r in enumerate(roots) for x in S(text.replace("{r}", r), each, start + each * k, vel)]


def deep_sub(s, ev, kb, level=-20.5):
    s.add("sub", sub(s, ev, drive=1.8, second=0.25), level, gain=duck(s, kb, 0.4, 0.07), notes=ev, program=39)


SPACE = dict(hall=dict(t60=4.2, bright=0.3), echo_fb=0.55, target=-16, fade=0.8)


# ================================================================ from Lachrimae Nightdrive
def undertow():
    """Undertow: minimal and deep. Lots of space, a solo viol, lute echoes, sub pulses."""
    s = Song(170)
    kit = {
        **HEAVY,
        "x": dict(note=37, kit=0, tune=-2, len=0.2, gain=1.0, pan=0),
        "b": dict(note=70, tune=4, len=0.05, gain=0.4, pan=-0.35),
        "h": dict(note=42, tune=3, len=0.05, gain=0.3, pan=0.3),
    }
    p = P(
        2,
        8,
        k=["9...............", "......8........."],
        x=["........9.......", "........9.....4."],
        b="3.5.3.5.3.5.3.53",
        h=["..5...5...5..5..", "..5...5..55..5.."],
        b_="2.3.2.3.2.3.2.3.",
    )
    s.add("drums", breakbeat(s, p, kit, drive=1.5, room=0.3, bits=13), -19.5, hall=0.22, echo_=0.12)
    kb = kicks(p)
    lc = [chord("A3 E4 B4 C5")] * 3 + [chord("F3 C4 G4 A4"), chord("E3 B3 D4 A4")]
    lu = (
        arp(lc[:4], "0.213.2.", 0.5, 8, 0, 86)
        + arp([lc[4]], "0.213.2.", 0.5, 4, 32, 86)
        + arp([chord("E3 B3 D4 G#4")], "0.213.2.", 0.5, 4, 36, 86)
        + fin(40, 2.5, "A3 E4 C5", 90)
    )
    s.add("lute", lute(s, lu, damp=0.9972, pan=0.2, seed=3), -21, hall=0.4, echo_=0.55, notes=lu, program=24)
    vi = S("r:8 A4:3 G4:1 F4:1 E4:7 r:4 C5:3 B4:1 A4:1 G4:3 B4:2 A4:2 G#4:4 A4:2.6", 42.6, 0, 96)
    s.add(
        "solo viol",
        fx(gm(s, vi, 41, swell=0.5) + 0.6 * gm(s, vi, 42, swell=0.5, seed=5), HighShelfFilter(4500, -3)),
        -19.5,
        hall=0.6,
        echo_=0.1,
        notes=vi,
        program=41,
    )
    pn = (
        hold([chord("A2 E3 C4 B4")], 24, 0, 66)
        + hold([chord("F2 C3 G3 A3"), chord("E2 B2 D3 A3")], 8, 24, 70)
        + fin(40, 2.6, "A2 E3 C4 E4", 66)
    )
    s.add("pad", pad(s, pn, (220, 900), 0.05, att=1.4), -26, hall=0.5, notes=pn, program=89)
    ba = [
        x
        for k, r in enumerate(("A1", "A1", "F1", "E1"))
        for x in S(f"{r}:3 r:2.5 {r}:.4 r:.1 {r}:1 r:1", 8, 8 + 8 * k, 104)
    ] + fin(40, 2.6, "A1", 100)
    s.add("sub", sub(s, ba, drive=1.8, second=0.25), -20.5, gain=duck(s, kb, 0.4, 0.07), notes=ba, program=39)
    lo = [(24, 8, N("F2"), 74), (32, 8, N("E2"), 78)]
    s.add("low choir", choir(s, lo, "o u", "bass", 7, 0.9, vib=0.6), -28, hall=0.8, notes=lo, program=52)
    return s, dict(hall=dict(t60=4.2, bright=0.3), echo_fb=0.55, target=-16, fade=0.8)


def masque_in_three():
    """Masque in Three: a true galliard in 3/4, limping drum and bass under viols, lute and field drum."""
    s = Song(178, meter=3)
    p = P(
        2,
        12,
        k=["9.....5.....", "8...7......."],
        s=["........9...", "........9..5"],
        g=["...4.4....4.", "..4..4....4."],
        r="8.6.8.6.8.6.",
        c=["7...........", R, R, R, R, R],
        s_=[R, "......5.7899"],
        r_="6.4.6.4.6.4.",
    )
    s.add("break", breakbeat(s, p, HEAVY, drive=1.9, meter=3), -17.5, hall=0.06)
    kb = kicks(p, meter=3)
    td = drums(
        s,
        dict(k=["9..7..8..7.6"] * 14 + ["9..........."]),
        {"k": dict(note=45, kit=48, tune=-2, len=0.4, gain=1.1)},
        meter=3,
    )
    s.add("field drum", fx(np.tanh(2 * td / np.abs(td).max()), LowpassFilter(3500)), -24.5, hall=0.4)
    prog = "Dm C Dm A F C DA Dm F C DA Dm".split()
    T = dict(Dm="D3 A3 D4 F4", C="C3 G3 C4 E4", A="A2 E3 A3 C#4", F="F3 C4 F4 A4")
    seg = (
        [(0, 6, "Dm")]
        + [
            x
            for k, c in enumerate(prog)
            for x in ([(6 + 3 * k, 3, c)] if c != "DA" else [(6 + 3 * k, 2, "Dm"), (8 + 3 * k, 1, "A")])
        ]
        + [(42, 2.2, "Dm")]
    )
    lu = [
        (b + q * 0.5, 0.9, chord(T[c])[(0, 2, 1, 3, 2, 1)[q % 6]] + 12 * (q % 2), 84)
        for b, d, c in seg
        if b < 42
        for q in range(int(d * 2))
    ] + [(42 + 0.02 * i, 2.2, m, 90) for i, m in enumerate(chord("D3 A3 D4 F4 A4"))]
    s.add("lute", lute(s, lu, pan=0.3), -22.5, hall=0.3, echo_=0.12, notes=lu, program=24)
    me = S(
        "r:6 A4:1 D5:1 F5:1 E5:1.5 D5:.5 C5:1 D5:1 A4:1 D5:1 C#5:1.5 B4:.5 A4:1 "
        "C5:1 F5:1 A5:1 G5:1.5 F5:.5 E5:1 F5:1 E5:.5 D5:.5 C#5:1 D5:1.5 A4:.5 D5:1 "
        "C6:1 A5:1 F5:1 G5:1.5 A5:.5 G5:1 F5:1 E5:.5 D5:.5 C#5:1 D5:5.2",
        44.2,
        0,
        98,
        0.96,
    )
    s.add(
        "viols",
        fx(
            gm(s, me, 40, swell=0.25) + 0.7 * gm(s, shift(me, 0, -12), 41, swell=0.25, seed=3),
            HighShelfFilter(4500, -3),
        ),
        -19.5,
        hall=0.4,
        notes=me,
        program=40,
    )
    st = [(b, d, m, 76) for b, d, c in seg for m in chord(T[c])]
    s.add("consort", gm(s, st, 48, swell=0.25), -24.5, hall=0.4, gain=duck(s, kb, 0.25), notes=st, program=48)
    ba = [
        (b + o, l, {"Dm": 38, "C": 36, "A": 33, "F": 41 - 12}[c], 100)
        for b, d, c in seg
        if 6 <= b < 42
        for o, l in (((0, 1.4), (1.75, 0.9)) if d == 3 else ((0, d - 0.1),))
    ] + fin(42, 2.2, "D2", 98)
    s.add("sub", sub(s, ba), -21.5, gain=duck(s, kb, 0.5, 0.08), notes=ba, program=39)
    return s, dict(
        hall=dict(t60=2.2, bright=0.5), echo_beats=0.5, target=-15.5, fade=0.6, tone=(PeakFilter(330, -1.5, 0.8),)
    )


def vigil():
    """Vigil: the night before. The same dance tune at half speed on a lone fiddle, over a mellow rolling break."""
    s = Song(168)
    ch = [chord(x) for x in ("D3 A3 C4 E4 F4", "C3 G3 D4 E4", "F3 A3 C4 E4 G4", "G3 B3 D4 E4")]
    ch[0] = chord("D3 A3 C4 F4")
    p = P(
        2,
        8,
        k=["9.........7.....", "9.5.......7....."],
        s=["....8.......8...", "....8..4.4..8..5"],
        g=[".......4.4.....3", R],
        r="7...5...7...5...",
        h="..4...4...4...4.",
        c=["6" + "." * 15, R, R, R],
    )
    s.add("break", breakbeat(s, p, {**HEAVY, "s": {**SOFT["s"], "body": 0.5}}, drive=1.6, top=11000), -18.5, hall=0.07)
    kb = kicks(p)
    me = slow(
        seq(
            (
                "D4:.5 E4:.5 F4:.5 D4:.5 A4:1! G4:.5 F4:.5 E4:.5 F4:.5 G4:.5 E4:.5 D4:1! C4:1 "
                "D4:.5 E4:.5 F4:.5 G4:.5 A4:.5 B4:.5 C5:.5 A4:.5 B4:.5 G4:.5 A4:.5 F4:.5 E4:.5 "
                "C4:.5 D4:2.2"
            ),
            0,
            90,
        ),
        2,
        0,
        8,
    )
    s.add(
        "fiddle",
        fx(gm(s, shift(me, 0, 12), 40, swell=0.4) + 0.6 * gm(s, me, 41, swell=0.4, seed=2), HighShelfFilter(4500, -3)),
        -19,
        hall=0.55,
        echo_=0.12,
        notes=shift(me, 0, 12),
        program=40,
    )
    s.add(
        "hurdy-gurdy",
        fx(gurdy(s, 0, 42, "D3 A3 D4", "4...3...4...3..."), LowpassFilter(1800)),
        -25.5,
        hall=0.4,
        notes=[(0, 42, m, 70) for m in chord("D3 A3 D4")],
        program=109,
    )
    pn = (
        hold([ch[0]], 8, 0, 60)
        + hold(ch[:3], 8, 8, 76)
        + fin(32, 4, "G3 B3 D4 E4", 76)
        + fin(36, 2, "A3 C4 E4 G4", 76)
        + fin(38, 4.3, "D3 F3 A3 C4 E4", 76)
    )
    s.add("pad", pad(s, pn, (450, 1900), 0.04, att=0.9), -24.5, hall=0.4, gain=duck(s, kb, 0.3), notes=pn, program=89)
    lu = (
        arp(
            [chord("D4 F4 A4 E5")] + [chord(x) for x in ("D4 F4 A4 E5", "C4 G4 B4 E5", "C4 F4 A4 G5")],
            "0.1.2.3.2.1.2.1.",
            0.5,
            8,
            0,
            80,
        )
        + arp([chord("D4 G4 B4 E5"), chord("C4 E4 A4 E5")], "0.1.2.3.", 0.5, 4, 32, 80)
        + fin(40, 2.4, "D4 A4 E5", 84)
    )
    s.add("lute", lute(s, lu, pan=0.3), -22.5, hall=0.3, echo_=0.35, notes=lu, program=24)
    ba = (
        rolling(("D2", "C2", "F1"), 8)
        + S("G1:1.4 r:.35 G1:.7 G1:1.3 r:.25 A1:1.7 r:.3 D2:2", 8, 32, 100)
        + fin(40, 2.4, "D2", 96)
    )
    s.add("sub", sub(s, ba), -21.5, gain=duck(s, kb, 0.5, 0.08), notes=ba, program=39)
    lc = S("D3:8 D3:8 C3:8 F3:8 G3:4 A3:2 D3:4.3", 42.3, 0, 78)
    s.add("low choir", choir(s, lc, "o o o o a o o", "bass", 7, 0.9), -26, hall=0.8, notes=lc, program=52)
    return s, dict(hall=dict(t60=3.2, bright=0.4), target=-15.5, fade=0.7, tone=(PeakFilter(330, -2, 0.8),))


def sunrise():
    """Sunrise: bright gospel piano house. Major chords, claps, tambourine, a full choir on Alleluia."""
    s = Song(124)
    p = P(
        0,
        7,
        k="9...9...9...9...",
        s=["....8.......8...", "....8.......8..5"],
        o="..8...8...8...8.",
        h="5.4.5.4.5.4.5.44",
        t="..5..56...5..56.",
        c=["7" + "." * 15, R, R, R],
    )
    kit = {
        **BREAK,
        "k": dict(note=36, kit=24, tune=1, len=0.3, gain=1.1, body=0.8),
        "s": dict(note=39, kit=25, tune=1, len=0.25, gain=0.9),
        "o": dict(note=46, kit=24, tune=1, len=0.17, gain=0.42, pan=0.1),
    }
    s.add("drums", breakbeat(s, p, kit, swing=0.12, bits=14, drive=1.6, room=0.12, top=15000), -17, hall=0.05)
    kb = kicks(p)
    ch = [
        chord(x)
        for x in (
            "Ab3 C4 Eb4 G4",
            "Ab3 C4 D4 G4",
            "G3 Bb3 D4 F4",
            "G3 Bb3 Db4 E4",
            "Ab3 C4 Eb4 G4",
            "Ab3 C4 Eb4 F4",
            "G3 Bb3 C4 F4",
        )
    ]
    st = comp(ch, "0:.5 .75:.4 1.5:.6 2.75:.4 3.5:.4", 4, 0, 96) + fin(28, 2, "G3 Bb3 Eb4 G4", 104)
    s.add(
        "piano",
        fx(
            gm(s, st, 0) + 0.5 * gm(s, shift(st, 0, 12), 1, seed=2),
            Compressor(threshold_db=-24, ratio=3),
            HighShelfFilter(3500, 2),
        ),
        -19.5,
        hall=0.2,
        gain=duck(s, kb, 0.3, 0.08),
        notes=st,
        program=0,
    )
    v = dict(
        soprano=S(
            (
                "G4:1.5 Ab4:.5 C5:2 D5:1.5 C5:.5 Bb4:2 Bb4:1 D5:1 G4:2 G4:1 Bb4:1 E5:2 Eb5:1.5 "
                "C5:.5 G4:2 C5:2 D5:2 Bb4:1 D5:1 Eb5:4"
            ),
            30,
            0,
            100,
        ),
        alto=S("Eb4:4 F4:4 D4:4 E4:4 Eb4:4 F4:4 G4:4 G4:2", 30, 0, 90),
        tenor=S("C4:4 Ab3:4 Bb3:4 Bb3:4 C4:4 Ab3:4 Bb3:4 Bb3:2", 30, 0, 92),
    )
    s.add(
        "choir",
        choir(s, v["soprano"], "al le lu - - ja al - le lu - ja al - le lu ja a - men", "soprano", 9, 0.7, seed=1)
        + 0.75 * choir(s, v["alto"], "al le lu ja al le lu men", "alto", 7, 0.95, seed=2)
        + 0.85 * choir(s, v["tenor"], "al le lu ja al le lu men", "tenor", 7, 0.85, seed=3),
        -18.5,
        hall=0.45,
        notes=sum(v.values(), []),
        program=52,
    )
    ba = [
        x
        for k, (r, q) in enumerate(
            (("F1", "F1"), ("Bb1", "Bb1"), ("Eb2", "Eb2"), ("C2", "C2"), ("F1", "F1"), ("Bb1", "Bb1"), ("Eb2", "Bb1"))
        )
        for x in S(f"{r}:.45 r:.3 {r}:.35 r:.4 {r}:.4 r:.1 {q}:.4 r:.35 {q}:.35 r:.4 {q}:.5", 4, 4 * k, 104)
    ] + fin(28, 2, "Eb2", 104)
    s.add("organ bass", organ_bass(s, ba), -20, gain=duck(s, kb, 0.45, 0.06), notes=ba, program=38)
    og = hold(ch, 4, 0, 74) + fin(28, 2, "G3 Bb3 Eb4 G4", 80)
    s.add(
        "organ",
        fx(gm(s, og, 16), Chorus(rate_hz=5.5, depth=0.12, mix=0.35)),
        -25,
        hall=0.2,
        gain=duck(s, kb, 0.4),
        notes=og,
        program=16,
    )
    be = S(
        (
            "r:3 Bb5:.5 C6:.5 r:3 D6:.5 Bb5:.5 r:3 G5:.5 Bb5:.5 r:3 E6:.5 Db6:.5 r:3 C6:.5 "
            "Eb6:.5 r:3 D6:.5 F6:.5 r:3 G6:.5 F6:.5"
        ),
        28,
        0,
        80,
    )
    s.add("bells", fm_bell(s, be, 3.5, 1.5, 0.8), -27, hall=0.4, echo_=0.4, notes=be, program=9)
    return s, dict(
        hall=dict(t60=2.4, bright=0.6), echo_fb=0.4, target=-14.5, fade=0.9, tone=(HighShelfFilter(8000, 1),)
    )


def vesper_circuit():
    """Vesper Circuit: atmospheric liquid drum and bass, D Dorian, organum over a rolling break."""
    s = Song(170)
    soft = [chord("D3 F3 A3 C4 E4"), chord("A2 E3 G3 C4 D4"), chord("F3 C4 E4 G4 A4"), chord("G3 D4 E4 A4 B4")]
    p = dict(
        k=["", ""] + ["9.........8.....", "9.6.......8....."] * 4,
        s=["", "............4.68"]
        + ["....9.......9...", "....9.......9..."] * 3
        + ["....9.......9...", "....9..6.9..9.78"],
        g=["", ""] + [".......4.5.....3", ".......4.3....4."] * 4,
        h=["", ""] + ["7.4.7.4.7.4.7.5."] * 8,
        r=["", ""] + ["8...6...8...6..."] * 8,
        c=["", "", "7"] + [""] * 7,
    )
    p = {k: [b or "." * 16 for b in v] for k, v in p.items()}
    p = ending(p, 10)
    d = breakbeat(s, p, ops=[("rev", 23.5, 0.5), ("roll", 39.0, 0.5, 0.125, 1)])
    kb = kicks(p)
    g = duck(s, kb, 0.35)
    s.add("break", d, -17, hall=0.05)
    pn = hold([soft[0]], 8, 0, 62) + hold(soft, 8, 8, 80) + fin(40, 2.4, "D3 F3 A3 C4 E4")
    s.add("pad", pad(s, pn, (500, 2600), 0.035, att=0.9), -25, hall=0.35, gain=g, notes=pn, program=89)
    ep = comp(
        [chord("F3 A3 C4 E4"), chord("G3 B3 C4 E4"), chord("A3 C4 E4 G4"), chord("A3 B3 D4 E4")],
        "0:1.4 1.5:.4 3.5:1.4 6.5:1.2",
        8,
        8,
        74,
    ) + fin(40, 2.4, "F3 A3 C4 E4 A4")
    s.add(
        "electric piano",
        fx(fm_ep(s, ep), Chorus(rate_hz=0.8, depth=0.2, mix=0.35)),
        -23.5,
        hall=0.25,
        echo_=0.12,
        notes=ep,
        program=4,
    )
    low = seq("D3:1.5 F3:1 G3:.5 A3:1.5 G3:.5 F3:.5 E3:.5 D3:2", 0, 96) + seq(
        "A3:3 C4:1 B3:1 A3:3 G3:2 A3:2 E3:4 A3:3 G3:1 F3:4 G3:2 A3:2 D3:6", 8, 80
    )
    hi = [(b, d_, m + (5 if m == 59 else 7), v) for b, d_, m, v in low]
    text = "ky ri e - e - - le i son".replace(" i son", "son") + " ky - ri e e - le i son chris - te e le i son"
    ch = choir(s, low, text, "tenor", 7, 0.5, seed=1) + 0.9 * choir(s, hi, text, "tenor", 6, 0.9, seed=2)
    s.add("chant", highpass(ch, 170), -21.5, hall=0.75, echo_=0.1, notes=low + hi, program=52)
    lu = arp(
        [chord("D4 F4 A4 C5 E5"), chord("C4 E4 G4 B4 D5"), chord("C4 F4 A4 E5 G5"), chord("D4 G4 A4 B4 E5")],
        "0.2.1.3.2.4.3.1.",
        0.5 / 2,
        8,
        8,
        78,
    )
    s.add("lute", lute(s, lu, pan=0.3), -25, hall=0.3, echo_=0.35, notes=lu, program=24)
    be = seq(
        (
            "r:1 E5:.5 D5:.5 A5:2 r:4 r:1 D5:.5 E5:.5 G5:2.5 B4:1.5 r:2 r:1 C5:.5 E5:.5 A5:2 "
            "G5:1 E5:3 r:1 D5:.5 E5:.5 B5:2 A5:4"
        ),
        8,
        84,
    )
    s.add("bells", fm_bell(s, be), -26.5, hall=0.5, echo_=0.4, notes=be, program=11)
    ba = [
        x
        for k, r in enumerate(("D2", "A1", "F1", "G1"))
        for x in seq(f"{r}:1.4 r:.35 {r}:.7 {r}:1.3 r:.25 {r}:1.2 r:.3 {r}:.5 r:.25 {r}:1.5", 8 + 8 * k, 100)
    ] + fin(40, 2.2, "D2", 95)
    s.add("sub", sub(s, ba), -21.5, gain=duck(s, kb, 0.5, 0.08), notes=ba, program=39)
    s.add("air", sweep(s, 4, 4, seed=1) + 0.7 * sweep(s, 8, 6, False, 2), -31, hall=0.3)
    return s, dict(
        hall=dict(t60=3.6, bright=0.45),
        target=-15.5,
        fade=0.7,
        tone=(PeakFilter(330, -2.5, 0.8), HighShelfFilter(8000, 1.5)),
    )


def lachrimae_nightdrive():
    """Lachrimae Nightdrive: dark half-time drum and bass on Dowland's falling 'tear' motif; viols, Reese bass."""
    s = Song(172)
    p = dict(
        k=["." * 16] * 2 + ["9.........6.....", "...6......7....."] * 4,
        s=["." * 16] * 2 + ["........9.......", "........9......3"] * 4,
        g=["." * 16] * 2 + ["...3..3......4.4", "..3..3......3.4."] * 4,
        h=["." * 16] * 2 + ["6464646464646464"] * 8,
        x=["..5..5....5..5.."] * 10,
        b=["3535353535353535"] * 10,
        r=["." * 16] * 2 + ["6...6...6...6..."] * 8,
        c=["." * 16] * 2 + ["8" + "." * 15] + ["." * 16] * 3 + ["6" + "." * 15] + ["." * 16] * 3,
    )
    kit = {
        **BREAK,
        "k": dict(note=36, kit=16, tune=1, len=0.3, gain=1.2),
        "s": dict(note=40, kit=16, tune=1, len=0.4, gain=1.1),
        "h": dict(note=42, tune=4, len=0.05, gain=0.3, pan=0.25),
        "b": dict(note=70, tune=5, len=0.05, gain=0.4, pan=-0.35),
        "x": dict(note=75, tune=-3, len=0.12, gain=0.35, pan=0.4),
    }
    p = ending(p, 10, "8")
    d = breakbeat(s, p, kit, drive=2.0, room=0.22, ops=[("rev", 23, 1), ("roll", 38.5, 0.5, 0.125, -1)])
    s.add("drums", d, -17.5, hall=0.1, echo_=0.05)
    kb = kicks(p) + [b + 0.0 for b in kicks(p, "s")]
    ba = seq(
        (
            "A1:3.5 r:.5 A1:1.5 A1:.5 C2:1 r:1 G1:3.5 r:.5 G1:1.5 G1:.5 B1:1 r:1 F1:3.5 r:.5 "
            "F1:1.5 F1:.5 A1:1 r:1 E1:3.5 r:.5 E1:1.5 E1:.5 G#1:.5 B1:.5 r:1 A1:3"
        ),
        8,
        100,
    )
    s.add("reese", reese(s, ba, (160, 900), 0.36), -20.5, hall=0.05, gain=duck(s, kb, 0.45, 0.1), notes=ba, program=38)
    so = seq("A4:3 G4:1 F4:1 E4:3", 0, 78) + seq(
        "A4:3 G4:1 F4:1 E4:3 D5:3 C5:1 B4:1 A4:1 G4:2 C5:3 B4:1 A4:1 G4:1 F4:2 B4:2 A4:2 G#4:4 A4:3", 8, 96
    )
    al = seq("E4:4 C4:4 D4:4 D4:4 A3:4 C4:4 E4:11", 8, 84)
    te = seq("C4:4 A3:4 B3:4 B3:4 F3:4 A3:4 B3:2 C4:2 B3:4 C4:3", 8, 84)
    vb = seq("A2:8", 0, 70) + seq("A2:8 G2:8 F2:8 E2:8 A2:3", 8, 84)
    vi = (
        gm(s, so, 40, swell=0.45)
        + 0.9 * gm(s, al, 41, swell=0.4, seed=2)
        + 0.9 * gm(s, te, 41, swell=0.4, seed=3)
        + gm(s, vb, 42, swell=0.3)
    )
    s.add("viols", fx(vi, HighShelfFilter(4500, -4)), -19.5, hall=0.5, notes=so + al + te + vb, program=48)
    lu = arp(
        [chord("A3 E4 A4 C5"), chord("G3 D4 G4 B4"), chord("F3 C4 A4 C5"), chord("E3 B3 G#4 B4")],
        "0.1.2.3.2.1.2.1.",
        0.25,
        8,
        8,
        78,
    )
    s.add(
        "lute",
        lute(
            s,
            seq("A3:.5 E4:.5 A4:.5 C5:.5 B4:.5 A4:.5 E4:1 F3:.5 C4:.5 A4:.5 C5:.5 E5:2", 0, 88) + lu,
            pan=0.35,
            seed=4,
        ),
        -24,
        hall=0.35,
        echo_=0.4,
        notes=lu,
        program=24,
    )
    lc = [(8 * k, 7.8, N(n), 80) for k, n in enumerate(("A2", "A2", "G2", "F2", "E2"))]
    lc += [(b, d_, m + (12 if b == 32 else 7), 70) for b, d_, m, _ in lc]
    s.add("low choir", choir(s, lc, "o o u o o", "bass", 7, 0.9, vib=0.6, seed=7), -26, hall=0.8, notes=lc, program=52)
    s.add("air", sweep(s, 3, 5, seed=5) + sweep(s, 8, 8, False, 6) + sweep(s, 36, 4, seed=7) * 0.6, -30, hall=0.4)
    return s, dict(hall=dict(t60=3.2, bright=0.3), echo_beats=0.75, echo_fb=0.5, target=-15, fade=0.8)


def black_water():
    """Black Water: Undertow gone darker. Bass viol in its low register, frame drums, a Phrygian shadow, D minor."""
    s = Song(172)
    lc = [chord("D3 A3 E4 F4")] * 2 + [chord("Eb3 Bb3 D4 G4"), chord("G2 D3 Bb3 F4"), chord("A2 E3 G3 C#4")]
    lu = arp(lc, "0.021.0.3.1.0.2.", 0.5, 8, 0, 84) + fin(40, 2.6, "D3 A3 F4", 88)
    lutes(s, lu, level=-22, bright=0.45, pan=0.3)
    fd = {
        "k": dict(note=41, kit=48, tune=-5, len=0.7, gain=1.3),
        "s": dict(note=45, kit=48, tune=0, len=0.35, gain=0.8, pan=0.25),
        "g": dict(note=37, kit=48, tune=-4, len=0.1, gain=0.6, pan=-0.3),
        "c": BREAK["c"],
    }
    p = P(
        2,
        8,
        k=["9.........5.....", "......8........."],
        s=["........8......4", "...4....8.....3."],
        g=["..3.3.3...3.3.3.", "..3.3...3.3.3.33"],
    )
    p["c"][10] = R
    s.add("frame drums", breakbeat(s, p, fd, drive=1.4, room=0.4, bits=14, top=9000), -19.5, hall=0.35, echo_=0.1)
    kb = kicks(p)
    viol(
        s,
        S(
            "r:4 A3:4 D3:3 F3:1 E3:1 D3:3 G3:3 F3:1 Eb3:1 D3:3 Bb3:3 A3:1 G3:1 F3:3 E3:2 F3:1 E3:1 C#3:4 D3:2.6",
            42.6,
            0,
            100,
        ),
        level=-18.5,
        top=42,
        low=0.0,
    )
    dark_pad(
        s,
        hold([chord("D2 A2 F3")], 16, 0, 66)
        + hold([chord(x) for x in ("Eb2 Bb2 G3", "G2 D3 F3", "A2 E3 G3")], 8, 16, 70)
        + fin(40, 2.6, "D2 A2 F3", 68),
        level=-25,
        cut=(180, 700),
    )
    ba = pulses(("D2", "Eb2", "G1", "A1"), 8) + fin(40, 2.6, "D2", 100)
    deep_sub(s, ba, kb)
    lo = [(b, d, N(n), 74) for b, d, n in ((16, 8, "Eb2"), (24, 8, "G2"), (32, 8, "A2"), (40, 2.6, "D2"))]
    s.add("low voices", choir(s, lo, "u u o u", "bass", 7, 0.9, vib=0.6), -28.5, hall=0.8, notes=lo, program=52)
    return s, {**SPACE, "hall": dict(t60=4.6, bright=0.3), "tone": (HighShelfFilter(3000, 3),)}


def two_viols():
    """Two Viols: a round. The second viol answers with the first one's tune over a repeating court bass, D minor."""
    s = Song(168)
    g = [chord("D3 A3 E4 F4"), chord("C3 G3 D4 E4"), chord("Bb2 F3 C4 D4"), chord("A2 E3 G3 C#4")]
    lu = arp([g[0], g[3]] + g * 2, "01.2.3.2", 0.5, 4, 0, 84) + fin(40, 2.4, "D3 A3 F4", 88)
    lutes(s, lu, level=-21.5, echo_=0.4)
    p = P(
        2,
        8,
        k=["9.........6.....", "9.....5...7....."],
        x=["....8.......8...", "....8.......8..4"],
        g=[".......3.4.....3", R],
        b="4.6.4.6.4.6.4.65",
        h=["..5...5...5...5.", "..5...5...5..55."],
        b_="2.3.2.3.2.3.2.3.",
    )
    kb = deep_kit(s, p, level=-18.5, drive=1.6, room=0.24)
    tune = "A4:2 D5:1 E5:1 E5:1.5 D5:.5 C5:1 G4:1 D5:1.5 C5:.5 Bb4:1 F4:1 A4:1 Bb4:.5 A4:.5 G4:1 E4:1"
    v1 = S("r:4 r:1 A4:1 C#5:1 E5:1 " + tune + " F5:3 E5:1 E5:2 G5:2 F5:2 D5:2 E5:2 C#5:2 D5:2.5", 42.5, 0, 96)
    v2 = (
        S("D3:4 G3:4 F3:4 E3:4", 16, 8, 70)
        + [(b, d, m - 12, v + 4) for b, d, m, v in S(tune, 16, 24, 96)]
        + fin(40, 2.5, "D4", 92)
    )
    viol(s, v1, level=-19.5, hall=0.5, pan=-0.35, top=40, low=0.25, name="first viol")
    viol(s, v2, level=-20.5, hall=0.5, pan=0.35, top=41, low=0.7, name="second viol")
    dark_pad(
        s, hold([[c[0], c[1], c[3]] for c in [g[0], g[3]] + g * 2], 4, 0, 68) + fin(40, 2.5, "D3 A3 F4", 66), level=-27
    )
    ba = [
        x
        for k, r in enumerate(("D2", "C2", "Bb1", "A1") * 2)
        for x in S(f"{r}:1.6 r:.4 {r}:.4 r:.1 {r}:1 r:.5", 4, 8 + 4 * k, 102)
    ] + fin(40, 2.5, "D2", 98)
    deep_sub(s, ba, kb)
    return s, {**SPACE, "hall": dict(t60=3.2, bright=0.4), "echo_fb": 0.45}


SONGS = (undertow, masque_in_three, vigil, sunrise, vesper_circuit, lachrimae_nightdrive, black_water, two_viols)


def main():
    names = {song.__name__.replace("_", "-"): song for song in SONGS}
    for name in sys.argv[1:] or names:
        song, mix = names[name]()
        song.mix(str(pathlib.Path(__file__).resolve().parents[1] / name), **mix)
        print(name)


if __name__ == "__main__":
    main()
