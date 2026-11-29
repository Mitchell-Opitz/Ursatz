# Theme quality: the settings that follow the formal functions

Measured 2026-11-22 for P67 (R-543, gate 2). The four settings of the formal functions turn each idea's harmony, surface and contrast by the function the knowledge entries (K7 and K8) give it: `development.functions.harmony`, `development.functions.surface`, `development.functions.contrast` and `melody.cadence_long`. Every one is off by default, so every plan and every composed file is as it was without them. See [grow-harmony.md](../grow-harmony.md), [grow-continuation.md](../grow-continuation.md), [grow-contrast.md](../grow-contrast.md) and [melody-fill.md](../melody-fill.md).

## The sweep test

`test_theme_functions_sweep` (slow, about 140 s; `test_theme_functions_sweep_smoke` runs seed 1 of every case) grows the four harmony fixtures (`continuation/s77-chords.json`, `continuation/u51-chords.json`, `rates/two-bar-3-4.json` and `motifs/motive-d-minor-arpeggio.json`) as 8-bar sentences and periods, development `balanced`, seeds 1 to 10, through `api_grow_run` with all of `functions` and `melody.cadence_long` on. It asserts:

- at least 8 of 10 seeds compose in each case (R-317); measured, 10 of 10 in all eight;
- a predominant between the last tonic before the final dominant and that dominant, in the response's `chords` of every composed theme;
- the last melody note starts on the theme's last downbeat and ends at its end, and an antecedent's contrasting idea ends the same way;
- in every period, both contrasting ideas at least 1/2 unlike the basic idea in rhythm and in contour (the response's `contrasts`);
- in every 4/4 sentence, two chords in each fragment bar.

`test_theme_functions` holds the cases of each setting alone (harmony: 8 of 8 seeds in six cases; surface; the held cadence; the contrast target).

## The theme measure

`ursatz listen --what themes` batches (20 themes each from seed 500, sentence and period, major and minor, 4/4 and 3/4, taste none), measured by `theme_props.py`, with the four settings on against the baseline (`edc4b5dc`):

| Measure | Baseline | Four settings on |
|---|---|---|
| Themes composed (8 batches) | 126 of 160 | 121 of 160 (every batch at 84% to 106% of its baseline count) |
| Predominant before the final dominant | 24 of 126 | 121 of 121 |
| Final note longer than the mean | 18 of 126 | 121 of 121 |
| Contrasting idea with the basic idea's rhythm over their common length | 64 of 64 | 0 of 59 |
| Consequent's contrasting idea with the consequent basic idea's rhythm | 64 of 64 | 0 of 59 |
| Contrasting idea's mean rhythm and contour distance from the basic idea | 0.00 and 0.58 | 0.97 and 0.98 |
| Final note over the theme's mean note value | 1.77 | 3.21 |
| Chords in a 4/4 sentence's fragment bar | 1.00 | 2.00 |

The listening round of gate 3 (`Listen Ursatz`: themes rated at 3.5 or more, the contrast heard) follows the merge.

## What the contrasts measure

The response's `contrasts` measure the motives the ideas are made from, which is what the draw holds to the target, not the melody the melody stage writes from them: with every setting on, the stage moves notes to the chords and holds the last note, and one contrasting idea of 80 (the 3/4 motif, seed 3) had a contour distance of 0.2 between its melody and the basic idea's while its motive's was above 1/2.

## The blueprint generator sweep (P69c, gate 2 of R-757)

`test_blueprint_generator_sweep` (slow; `test_blueprint_generator_sweep_smoke` runs seed 1 of the u51 and two-bar-3-4 cases) composes the four motif fixtures (`continuation/s77-chords`, `continuation/u51-chords`, `rates/two-bar-3-4`, `motifs/motive-d-minor-arpeggio`) as the theme request `listen --motif` sends (key C, the fixture's mode, its meter, the motif's degrees, pickup, harmony and features in the basic slot), as a sentence and as a period (`first_cadence` HC), seeds 1 to 10, with no `development` (so the default, a blueprint) and `blueprint.candidates` 1 (ranking three would triple each request), through `composer_api_theme`. A seed counts as composed when the theme has the blueprint the Composer wrote; each case's count is pinned in the test and may only rise. Of every theme that composes, read from its plan and its echoed blueprint:

- every fixed item of the echoed blueprint holds: its chords at their beats, its rhythms note for note, each anchor's pitch, each event's note (a non-chord tone that steps on), the climax (its pitch, no other note reaching it) (`support/test_blueprint_check.c`, shared with `test_reference_skeletons`);
- the melody keeps to the range (at most 24 semitones); how many themes span at most 16 semitones, or 17 with a single top note (R-775), and how many have no leap over an octave are counted over all the cases (below);
- the climax is the highest note and lies in bar 5 or 6 of a sentence, bar 6 of a period;
- no note of exactly a half note follows a half note after the second bar;
- a 4/4 or 6/8 sentence's bar 4 is the motif's first half bar twice (the fragment job, R-782) and a 3/4 sentence's (it has no segment) does not have bar 0's rhythm; a period's bar 2, when the generator drew it as a contrast (the test regenerates the blueprint from the theme's seed), is at most 1/2 as similar to bar 0 as `similarity_rhythm_score` measures.
- the theme has two or more colors: colored chords (`add9`, `maj7`, `sus` in a bar's `chords`) and events (R-784);
- its MusicXML (`musicxml` asked for) gives every note whose alter differs from the key signature, or from an earlier note of its letter and octave on its staff in the measure, an `<accidental>` (R-786; a scan of the `<note>` elements in the test).

P69d pins (counted over the 80 themes; each may only improve): at least 72 hold the span, at least 72 have no leap over an octave, and at most 9 of the 40 sentences repeat a pitch in bar 5 (the liquidation). Measured 2026-11-29 (B12): span 78, leaps 80, repeats 2; every case composes 10 of 10; the slow test takes about 280 s at `-j4`, the smoke 7 s.

P73 pins (R-789; the same 80 themes): the span, leaps and repeats pins rise to the measured 80, 80 and at most 2 of 40; the themes' melodies (onsets and pitches) are all different (80 of 80, `distinct`), and at least 53 of the 80 compose at the seed of their request (`themes[0].seed` equals it, `own_seed`; 47 before the phase). Measured: every case composes 10 of 10; the slow test takes about 300 s at `-j4`, the smoke 18 s.

Measured (2026-11-26): every case composes on 10 of the 10 seeds. A request is a few seconds, and more for a motif whose seeds stick at the melody stage (s77 as a sentence at seed 1 and the arpeggio as a period take about half a minute); the slow test took 661 s in the full suite at `-j4`, the smoke 6.5 s. The measure showed three things the generator now answers: an anchor in the climax's bar before the climax (and the climax's own note) leaves the melody stage no line to it, so no sound is placed there; a variant or a contrast can begin with a half note (a join of the motif's first two notes), so after a bar that may end with one a cell job is preferred; a motif that dips under the default low of 60 needs the melody range to reach its lowest note.
