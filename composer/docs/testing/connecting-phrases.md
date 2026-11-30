# The connecting phrase sweep

Gate 2 of P71 (R-807): `test_connecting_phrase_sweep` ([connecting-phrases.md](../connecting-phrases.md)). Back to the [docs index](../README.md).

## The cases

`fixtures/piece/connect/<case>.json` are the files `python3 make_cases.py --connect` writes (`phases/P71-measure` of Claude Master), copied as they are: a game loop of A (8 bars, a motif sentence), T (a connecting phrase to K2), C (8 bars in K2) and R (a connecting phrase home).

| Case | From | To | Move | Smoothness | Bars |
|---|---|---|---|---|---|
| `tritone-chromatic` | C major | F# major | chromatic | smooth | 4 |
| `tritone-chromatic-abrupt` | C major | F# major | chromatic | abrupt | 4 |
| `tritone-common-tone` | C major | F# major | common-tone | smooth | 4 |
| `tritone-direct-abrupt` | C major | F# major | direct | abrupt | 4 |
| `tritone-chromatic-8` | C major | F# major | chromatic | smooth | 8 |
| `dominant-pivot` | C major | G major | pivot | smooth | 4 |
| `mediant-common-tone` | C major | E major | common-tone | smooth | 4 |
| `minor-tritone-chromatic-3-4` | A minor | Eb minor | chromatic | smooth | 4, in 3/4 |

`fixtures/piece/knight-transition.json` is Michelle's shape (the knight case with T's `accents` `["0", "3/2", "3"]`): A home, B in the subdominant as a period, T to the tritone key, C there, R home.

## What is checked

Each case on seeds 1 to 10; a seed counts when the piece composes at it. In every counted piece, for each connecting phrase: the key lane has a span that starts at its half; each bar's chord is the planner's (`connect_move_plan` from the key before it, as the row names it, to its own; the plan writes a numeral by its chord's quality, so `III` is `iii`); its last chord is V7; the next section's first chord is I. In the knight transition also: every bar of T has the melody, the bass and the top accompaniment voice (`inner-1`) striking 0, 3/2 and 3; a note of the layers is accented exactly when it starts on one of them in T; the MIDI file has as many notes at velocity 100 as there are accented notes and every other note at 64.

## The counts

Each of the eight cases is pinned at 9 of 10 composing at their own seed, the knight transition at 10. Measured at the build of P71 B13: all nine compose 10 of 10. The test takes about a minute and is slow; `test_connecting_phrase_sweep_smoke` runs seed 1 of the knight transition and `tritone-chromatic` and takes about two seconds.

## Running them again

```bash
cd phases/P71-measure && python3 make_cases.py --connect && PROG=build/cli/ursatz bash run_cases.sh cases/<case>.json 1 10
build/composer/tests/test_connecting_phrase_sweep measure
```

`measure` prints the counts and, for the transition, how many accents each line strikes in each bar of T, and pins nothing.
