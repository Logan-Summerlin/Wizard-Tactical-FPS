# Music demos

Eight 15-second sketches for the game's music: turn-of-the-millennium drum and bass with chant and court music of the
late Middle Ages and the Renaissance. They are the ones kept from four rounds of listening and are still being worked
on. The game does not load this folder; finished music goes to `content/music`.

| Demo | Rating | Style | What plays |
|---|---|---|---|
| `undertow` | 5/5 | minimal, deep drum and bass, 170 bpm, A minor | solo viol, echoing lute, sub pulses, few drums |
| `masque-in-three` | 4/5 | drum and bass in 3/4, 178 bpm, D minor | viols, lute, field drum |
| `vigil` | 4/5 | mellow drum and bass, 168 bpm, D Dorian | fiddle, hurdy-gurdy, lute, rolling break |
| `sunrise` | 4/5 | gospel piano house, 124 bpm, E flat major | piano, organ, full choir, claps |
| `vesper-circuit` | 4/5 | liquid drum and bass, 170 bpm, D Dorian | chant in fifths, lute, electric piano, rolling break |
| `lachrimae-nightdrive` | 4/5 | dark half-time drum and bass, 172 bpm, A minor | viol consort, lute, Reese bass |
| `black-water` | 4/5 | dark minimal drum and bass, 172 bpm, D minor | bass viol, lute, frame drums, low voices |
| `two-viols` | 4/5 | sparse drum and bass, 168 bpm, D minor | two viols in turn, lute, sub |

Each demo has three forms:

* `<name>.wav`: the mix, 44,100 Hz, 16 bit, stereo.
* `<name>.mid`: tempo, metre and the notes, one track an instrument, with the drum patterns on channel 10. It has no
  synthesiser sounds, effects or chopped breaks, so another program plays it with its own instruments.
* a function in [source/demos.py](source/demos.py): the composition and the mix. [source/studio.py](source/studio.py)
  has the instruments, drums, effects and the mixer.

## Rendering

Change the function, then write its WAV and MIDI file again and commit them together:

```bash
sudo apt install fluidsynth fluid-soundfont-gm
python3 -m venv /tmp/music-venv
/tmp/music-venv/bin/pip install numpy==2.5.5 scipy==1.18.1 numba==0.68.1 mido==1.3.3 soundfile==0.14.0 \
    pyloudnorm==0.2.0 pedalboard==0.9.26
/tmp/music-venv/bin/python music/demos/source/demos.py undertow        # without a name: all eight
```

With these versions and FluidSynth 2.3.4 the committed WAV files come out byte for byte.

## Rights

The sampled instruments are the FluidR3 GM soundfont (MIT licence); choir, lute, basses, pads, electric piano, bells and
hurdy-gurdy are synthesised by `studio.py`. There are no loops or recordings of other songs and no AI audio model. The
tunes are new, except for material that is centuries old: the falling motif of Dowland's *Lachrimae* (1596) in
`lachrimae-nightdrive` and `undertow`, the passamezzo antico chords in `masque-in-three`, and the Latin words.
