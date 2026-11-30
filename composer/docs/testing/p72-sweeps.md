# The P72 sweeps

Gate 2 of P72 (R-814): `test_purpose_presets_sweep` and `test_combined_motifs_sweep`, the transformation presets ([transform.md](../transform.md)) and the joined motives ([combine.md](../combine.md)) composed as themes on seeds 1 to 10. Back to the [docs index](../README.md).

## The purpose presets

`fixtures/presets/<preset>.json` are four K14 transformation preset contents, the prototype's (`phases/P72-measure` of Claude Master), given inline as a theme request's `transform`:

| Preset | Mode | Tempo | Sets |
|---|---|---|---|
| `boss-minor` | minor | 168 | sus4 chords, running and syncopated contrasting jobs, the octave pulse |
| `sad` | minor | 66 | augment 2:1, register -1, appoggiaturas and long weak notes, the arpeggio wave |
| `frustrated` | dorian | 132 | rhythm-shift 1:4, the Alberti bass |
| `boss` | phrygian | 168 | sus4 chords, the octave pulse |

Eight cases, each an 8-bar theme in C with one candidate, the motive as the basic slot: `boss-minor` on the Knight and on the joined motive as sentences; `sad` on the joined motive and on the Hornet as sentences; `frustrated` on the Knight as a period and on the joined motive as a sentence; `boss` on the Knight as a period and on the joined motive as a sentence. The joined motive is the Knight then the Hornet's notes 5 to 9, made through `composer_api_combine`. A sad period of a 2-bar motive is not a case: augment 2:1 makes it 4 bars, longer than a period's basic idea (0 of 10 on the prototype).

A seed counts when the theme composes, and each case is pinned at 9 of 10. Every theme that composes has the preset's tempo (`brief.tempo.qpm`) and material (`brief.material.material`), and the development the preset gets: `blueprint` for `boss-minor`, `balanced` for `sad` (the blueprint generator does not take its augmented motive, as in [transform.md](../transform.md)) and for the church modes `frustrated` and `boss`. The echo's `transform.motives[0].chain` names `augment` for `sad` and `rhythm-shift` for `frustrated` and has no step for the others. Every melody note of a `sad` theme lies from 46 to 72: the register moves the range to 48 to 72, and the lowest note measured is 46 on every seed of both cases.

## The joined motives

Four cases, each joined through `composer_api_combine` (the Knight and the Hornet in 4/4) and composed as the basic slot of an 8-bar theme, one candidate: the Knight then the Hornet's notes 5 to 9 as a sentence in C minor; the Hornet's notes 0 to 4 then the Knight as a sentence and as a period in C major; the Knight's notes 0 to 3 then the Hornet's notes 0 to 2 as a sentence in C minor. Each is pinned at 9 of 10 composing. Every theme is made by the blueprint development and its `blueprint_sources` begin `motif`, `motif`: bars 1 and 2 are the joined motive (R-739), not a restatement.

## The counts

Measured at the build of P72 B10: every case composes 10 of 10, 80 purpose themes and 40 joined ones. Both tests are slow (about five minutes together on one core); `test_purpose_presets_sweep_smoke` and `test_combined_motifs_sweep_smoke` run the first case at seed 1 and take about three seconds each.

## Running them again

```bash
build/composer/tests/test_purpose_presets_sweep measure
build/composer/tests/test_combined_motifs_sweep measure
```

`measure` prints the counts and, for each theme, its tempo, material, development and melody range or blueprint sources.
