# The piano playability sweep

Gate 2 of P75 (R-838): `test_piano_sweep` ([keyboard.md](../keyboard.md)). Back to the [docs index](../README.md).

## The cases

Each case is composed through the API twice, with `keyboard {}` and without it (the plan with `keyboard {}` is the other plan and its `keyboard` member), and the plan is rendered three times from a clone with `plan_set_keyboard`: without `keyboard`, with `{fit, chords}` and with `{fit, pattern}`. A theme case is composed without `keyboard` in the slow test only.

| Test | Cases |
|---|---|
| `test_piano_sweep_pieces` | the 36 piece requests of the measure corpus: rounded binary, ternary of 12 bars and minuet, each in block, arpeggiated, alberti and oom-pah, tempo 96, seeds 1 to 3 |
| `test_piano_sweep_k11` | the same three forms with `michelle.pattern.arpeggio-eight`, `.arpeggio-wave`, `.octave-pulse` and `.planed-chords`, seed 1 (12 cases) |
| `test_piano_sweep_themes` | one theme request in 4/4 C major (the motif `3:q 2:e 1:e 2:q 3:q \| 5:h 4:q 3:q`, a period) with each of the ten patterns, seeds 1 and 2 (20 cases) |
| `test_piano_sweep_smoke` | the rounded binary in block chords and the theme in block chords at seed 1 (fast) |

## What is checked

For each case and both keyboard renders:

| Check | Floor |
|---|---|
| Playability | the playability check of the piano part finds nothing |
| Melody | every melody note (by its performer note id) has the pitch, the onset and the duration it has without `keyboard` |
| Bass | every bass note has its pitch and onset, or has left on a key a melody note sounds |
| Changes | at most 25 % of the notes change (staff, duration or pitch) or leave, at most 20 % of the inner notes move (their pitch changes), at most 8 % leave |
| Pedal | `chords`: one marking for each chord span of the render, less the ones R-832 skips (a chord that starts before the last marking ended, an empty one after clipping to the end of the piece). `pattern`: none for alberti, oom-pah, octave-pulse, ostinato and compound-oom-pah; one for each chord that starts inside the accompaniment for block, arpeggiated, arpeggio-eight, arpeggio-wave and planed-chords |
| Files | a case with a marking has controller 64 at 127 in its MIDI file and `<pedal` in its MusicXML, a case with none has neither |

The floors are the prototype's worst with margin: changed 0.1652, moved 0.1000 and left 0.0357 (the pedal none and chords), recorded in `phases/P75-measure/floors.txt` of Claude Master.

## Measured

Each case's notes counted for both keyboard renders; the worst share of a case, with the case and the pedal mode it is at:

| Test | Cases | Notes | Changed | Moved | Left | Markings | Worst changed | Worst moved | Worst left |
|---|---|---|---|---|---|---|---|---|---|
| pieces | 36 | 22,094 | 761 | 126 | 8 | 1,362 | 0.1250 (`ter-block-1` chords) | 0.1000 (`ter-block-2` chords) | 0.0061 (`rb-oom-pah-1` chords) |
| k11 | 12 | 6,606 | 198 | 26 | 8 | 602 | 0.1027 (`ter-planed-chords-1` chords) | 0.0438 (the same) | 0.0085 (`rb-octave-pulse-1` chords) |
| themes | 20 | 3,986 | 104 | 30 | 0 | 270 | 0.0511 (`t-block-1` chords) | 0.0250 (`t-ostinato-2` chords) | 0 |
| smoke | 2 | 766 | 54 | 10 | 2 | 60 | 0.0813 (`rb-block-1` chords) | 0.0215 (`t-block-1` chords) | 0.0041 (`rb-block-1` chords) |

Wall time of each test alone on 4 cores: `pieces` 36.7 s, `k11` 10.9 s, `themes` 189.6 s (a theme takes about 5 s to compose), smoke 5.6 s. The tests are slow (`-L slow`, timeout 1,800 s) except the smoke test. `test_piano_sweep pieces|k11|themes|smoke` prints the measures.
