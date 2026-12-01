# The lines sweep

Gate 2 of P74 (R-826): `test_lines_sweep` ([lines.md](../lines.md), [arrangement.md](../arrangement.md)). Back to the [docs index](../README.md).

## The cases

`fixtures/lines/<case>.json` are the prototype's four theme requests (`sweep_proto.py` of `phases/P74-measure` in Claude Master, copied as it writes them, with the seed left to the test) and the band:

| Case | Theme | Meter | Groove | Layers |
|---|---|---|---|---|
| `knight` | major sentence | 4/4 | `omt.pattern.rock-beat` | block chords, eight-note arpeggio, octave pulse bass |
| `hornet` | minor period | 4/4 | `omt.pattern.rock-beat` | the same |
| `waltz` | major sentence | 3/4 | `omt.pattern.triple-backbeat` | the same |
| `compound` | minor sentence | 6/8 | `omt.pattern.compound-rock-beat` | compound oom-pah chords, octave pulse bass (`arpeggio-eight` does not take 6/8) |
| `band` | the knight at tempo 120 | 4/4 | `omt.pattern.rock-beat` | the harmony line below, broken at the cadence, and the horn band |

## What is checked

Each case on seeds 1 to 10, one candidate each; every kind of line composes on 10 of 10.

| Check | Floor |
|---|---|
| Harmony below | each theme's thirds plus sixths over its melody notes at least 0.50, each case's mean at least 0.70, no parallel fifths or octaves with the bass, every note below the melody |
| Harmony above | each theme at least 0.55, each case's mean at least 0.75, every note above |
| Counter-melody below | rests at most 0.50 of the onsets; each note on a beat a unison, third, fifth or sixth with the melody (a beat is a quarter, a dotted quarter in 6/8); no parallel fifths or octaves with the melody or the bass |
| Counter-melody above | the same, rests at most 0.15 |
| Drums | every bar but the last holds exactly the groove's hits, the last bar of a 4/4 case the fill |
| Layers | the chords layer, and the arpeggio layer where there is one, sound in at least as many bars as the theme's own accompaniment does at that seed without `lines`, less one; the figured bass has at least as many notes as the bass without `lines` and the note on the first beat of a bar is that bar's bass note without `lines` |
| Band | its MIDI file has 6 tracks (the conductor, Trumpets, Horns, Bass, Piano, Drums), program changes 56, 60, 33 and 0 on four channels, 0 on channel 10, every drum note on channel 10 and nothing else there; its MusicXML 5 score parts, the Drums part unpitched |

Two notes with a rest between them are not "in a row" for the parallels check: the counter-melody may move from an octave to an octave across a rest.

## Measured

Seeds 1 to 10, the least (and the mean) of each case; every threshold above held on every theme:

| Case | Harmony below | Harmony above | Counter below, rest share | Counter above, rest share | Drums, notes | Chord bars vs own |
|---|---|---|---|---|---|---|
| `knight` | 0.68 (0.82) | 0.98 (0.99) | 0.15 (0.23) | 0.00 (0.01) | 91 | 1.00 |
| `hornet` | 0.75 (0.88) | 0.89 (0.94) | 0.07 (0.20) | 0.00 (0.05) | 91 | 1.00 |
| `waltz` | 0.67 (0.76) | 0.96 (0.98) | 0.30 (0.32) | 0.00 (0.02) | 64 | 1.00 |
| `compound` | 0.57 (0.80) | 0.67 (0.84) | 0.03 (0.08) | 0.00 (0.01) | 64 | 1.00 |

The band composes on 10 of 10. Wall time of the tests, five at once on 4 cores: `knight` 47 s, `hornet` 1,099 s (the period theme is slow to compose), `waltz` 163 s, `compound` 123 s, `band` 13 s; `test_lines_sweep_smoke` takes 7 s. The tests are `test_lines_sweep_knight`, `_hornet`, `_waltz`, `_compound` and `_band` (slow, one process each) and `test_lines_sweep_smoke` (the knight and the band at seed 1, in the fast set).
