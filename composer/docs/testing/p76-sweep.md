# The game loop sweep

Gate 2 of P76 (R-851): `test_loop_sweep` ([lines.md](../lines.md), [passes.md](../passes.md)). Back to the [docs index](../README.md).

## The cases

The ten loops of `composer/tests/fixtures/loop/`: the P71 connecting phrase loops (dominant-pivot, mediant-common-tone, tritone-chromatic and its 8-bar, abrupt and common-tone forms, tritone-direct-abrupt, minor-tritone-chromatic-3-4), the knight example and the loop and ending case.

| Test | Cases |
|---|---|
| `test_loop_sweep_lines` | each loop at seeds 1 to 5 with `hd` (harmony below, breaking at the cadences, and the groove of the meter) and with `cl` (harmony above, a counter-melody below, the octave-pulse and arpeggio-eight layers over a block accompaniment), each also composed without lines (100 compose pairs) |
| `test_loop_sweep_regenerate` | knight-example, tritone-chromatic and minor-tritone-chromatic-3-4 section `c`, loop-and-ending section `a`, each with `hd` and `hc` (harmony below, counter-melody above) at seeds 1 to 3, regenerated at seed + 100 with the lanes all and melody (48), and one regenerate with layers |
| `test_loop_sweep_passes` | each loop with `hd` at seed 1 and `passes` of count 2 (rise, fall, hold), 3 (and peak 2) and 4 (and peak 3): 110 shapes |
| `test_loop_sweep_smoke` | the knight loop with `hd` and passes of count 3 (rise) at seed 1 (fast) |

All three sweeps are labeled `slow`.

## What is checked

| Check | Floor |
|---|---|
| Compose | every case composes |
| Melody, bass | the melody of the sections is the same with and without lines; so is the bass of every `hd` |
| Harmony | voice 31 sounds under at least 90 % of the melody notes (of the section, for a regenerate); every harmony note is in the material of its key, the minor's raised sixth and seventh allowed, those of the second half of a connecting phrase too |
| Drums | a drum note in every full bar of every section (`hd`) |
| Counter-melody, layers | a counter-melody note in every section and at least one layer note (`cl`) |
| Seam | no line note in the seam or the material |
| Ending | the ending version's intro and body inner voices 11 to 48 are the loop's |
| Regenerate | the line voices (11 to 28, 31, 32 and 41 to 48) outside the section are as they were; the ending's lines are the regenerated loop's; a section with layers is refused with R-840's text |
| Passes | `holds`; the response's loop and the MIDI file's loop markers span the intro and the passes (the loop's own length, `count` times); no note after the end; the intensity rows rise, fall or hold as the energy says, a `peak` row above every other |

## Measured

| Part | Result |
|---|---|
| lines | 100 of 100 compose, melody equal in 100, bass in 50 of 50, voice 31 under the melody at least 0.917 (mean 0.983), every harmony note in key, drums in every one of 1,240 bars, counter-melody in every section (50 of 50), at least 114 layer notes, the ending's lines equal in 100 |
| regenerate | 48 of 48 compose, the other lines equal in 48, harmony under at least 0.915, drums in every bar of the section in 24 of 24, the ending's lines equal in 48 |
| passes | 110 of 110 hold, span the passes and have the shape of their energy |

Wall time, four cores, one test at a time: lines 91 s, regenerate 26 s, passes 54 s, smoke 1 s. The full suite with the slow set: 1,285 tests, 2,994 s with `-j4`.
