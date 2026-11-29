# The blueprint generator (P69c, R-751, R-752)

With `development` `blueprint` the Composer writes the theme's blueprint itself, from the motif, the K8 slot expectations of the sentence and the period (R-749) and the blueprint preferences ([preferences-blueprint.md](preferences-blueprint.md)), and then realizes it through the path of a request's blueprint ([blueprints.md](blueprints.md)). The code is `composer/src/grow/grow_blueprint_generate.c`; `grow_one` (`api/api_grow.c`) runs it for each seed.

## What a request must be

`generate_refusal` in `api/api_theme.c` is NULL when the request fits: `bars` 8; `into` sentence or period; no `construction`, `hybrid`, `blueprint`, `chords`, `ideas`, `style` or `voicing`; every slot but `basic` absent or null; `slots.basic` a full motive (not a rhythm or a contour) of at most 2 bars; the material `omt.material.major` or `omt.material.natural-minor`; the meter 4/4, 3/4 or 6/8. With `development` `blueprint` and a reason, the request is refused at `/development` (`URSATZ_ERR_REQUEST`): "development blueprint writes an 8-bar sentence or period from a motif of up to 2 bars in a major or minor key in 4/4, 3/4 or 6/8: <reason>" (the reason is, for example, "the request gives chords" or "the theme has 4 bars"). Pieces are not themes and do not go through it.

## The draw of one seed

The run draws with `fill_rng_seed` of a hash of `seed + 11` and the motif (every note's pitch, onset and duration, R-789), so two motifs at one seed draw differently, in four steps; any `GROW_ERR_STUCK` lets the run try the next attempt's seed (`api_seed_attempt`: a hash of the request seed and the attempt, the first attempt the seed itself), as a stuck stage does.

1. **The blueprint, `grow_blueprint_generate`.** The theme type is `omt.theme-type.sentence` or `.period` (by the pairing); idea k covers the bars after the units before it (a unit is a bar in 8 bars).
   - *Chords.* The basic idea's bars read the basic motive's own harmony at each harmony cell (a cell takes the chord sounding at its start, one with the chord of the cell before adds nothing; a motive with no harmony is `I` in each bar; a 1-bar motive's bar 1 takes the chord sounding at its end). Every other idea with `expect.harmony` draws one alternative uniformly among those that fit the meter's cells (`restate` copies the basic idea's texts); a template's `@k` is the k-th cell of the bar, written as the meter writes an onset (`@2` in 4/4, `@3` in 6/8; 3/4 has one cell a bar, so only the one-chord alternatives fit). The bass check: a chord's bass is its root, or its third, fifth or seventh by the figure, on the key's scale (the minor key's V and V7 take the raised seventh degree); two neighbouring chords whose basses make an augmented or diminished interval fail the draw, up to 16 draws of all drawn ideas, then `GROW_ERR_STUCK` ("no blueprint chords fit the bass"). The K8 alternatives (R-785): a sentence's repetition only restates the basic idea's chords, and a period's contrasting idea has no `VII V` (its alternatives are `IV V`, `VI V` and `II6 V`). *Color* (R-784; `chords.add9`, `chords.maj7` and `chords.sus4` default 2): then each chord of a drawn bar (an idea that is not a basic-slot idea and does not restate the motif) stays plain (weight 4) or takes one of its eligible colors by `chords.add9`, `chords.maj7` and `chords.sus4`: `add9` on a major or minor triad in root position other than V, `maj7` on the major triad of I or IV (major) or III or VI (minor), `sus4` on a V or V7 that fills its bar (written `Vsus4 V@<second cell>`). When the theme has fewer than two colored chords, eligible chords take `add9`, else `maj7`, else `sus4` in bar order until it has two, whatever the weights say; a theme with fewer than two eligible chords in its drawn bars (3/4 has no suspended fourth, and a V takes no add9) takes the rest from the bars that restate the motif. The climax may lie in a colored bar: its tones are the colored chord's.
   - *Rhythms.* A bar of an idea with `expect.jobs` that is not a basic-slot idea (the repetition and the consequent basic idea restate the motif). A unit whose jobs are only `liquidation` or only `cadence` takes it. Otherwise the candidates are the unit's jobs among running, long, syncopated, variant, contrast and fragment whose weight in `jobs[<function>]` is above 0, drawn in proportion to it; none above 0 takes the unit's lowest-bit job. A running, long, syncopated or cadence bar draws a K11 rhythm cell of the meter with that job, each cell weighted 1, or 1 + `sounds.long_weak` when it holds a note of a beat or longer off the downbeat; a cell that begins with a half note is skipped when the bar before ends with one. A job with no cell in the meter is not a candidate (3/4 has no syncopated cell). The bar is written as the job `GROW_JOB_ENTRY` with the cell's entry; variant, contrast and liquidation are written as their jobs for the draw of a request's blueprint. A bar drawn from a cell is drawn again, up to 8 times, then kept, when its rhythm equals the bar before or it is all eighths after a bar of all eighths; a variant is drawn again when it equals the bar before, and a contrast also when it equals a cell named by the next bar (R-783). A period's consequent contrasting idea takes a `variant` from the antecedent's contrasting bar at its place (the basic idea's bar when it has none). *Fragment* (R-782; the default weights of the sentence's first fragment are all 0 but `fragment` 20, so a 4/4 or 6/8 sentence's bar 4 is the motif's first half bar twice, and a 3/4 one, with no segment, takes its unit's lowest-bit job) is a candidate only when the motif's first bar has a segment: its notes that start before the end of the bar's first harmony cell (half the bar in 4/4 and 6/8) with none ending after it, and the meter has two cells or more a bar (3/4 has one); the bar's rhythm is the segment, then the segment again one cell later.
2. **The checks and the draw.** `grow_blueprint_check_ideas` takes the blueprint (the basic slot is the request's), then `grow_blueprint_draw` makes every bar's rhythm as it does for a request.
3. **The climax and the sounds, `grow_blueprint_generate_marks`.**
   - *Fragments.* A fragment bar gets anchors for its two statements (R-782): the motif's pitches of the segment moved by diatonic steps of the key, the first statement by +1 and the second by +2 steps, else +2 and +3, else -1 and -2; a pair is written when each statement's first note is a tone of the chord sounding there, every later note that is not a tone of the chord sounding at it has a note after it in the statement and lies at most 2 semitones from the notes before and after it (a figure, not a leap that sticks the melody stage; R-789), and every anchor lies inside the melody's range under the climax (at most 8 anchors a bar); none fits: no anchor. The bar takes no sound.
   - *Climax.* One of the K8 climax units (bar 5 or 6 of a sentence, drawn by `climax.m6` and `climax.m7`; bar 6 of a period), on the longest note of that bar's rhythm that starts at least a beat in (else its first note); its pitch (R-781) is a tone of the chord sounding there, searched in this order, every bound also at most the melody's top (the request's `melody.range.high`, else 84): the lowest at least 8 semitones above the basic motive's highest note and at most 16 above its lowest (a tenth); else the highest from that bound down to 3 semitones above the motive's highest note; the same with 17 (an eleventh); else the lowest at least 8 above the motive's highest note up to the melody's top. None: stuck. The run's melody range narrows to the climax at the top and `max(blueprint.range, climax - the motif's lowest note)` below it, never wider than it was.
   - *Sounds.* The K8 sound places in bar order, the basic-slot ideas left out (the motif stays as written). Each draws one kind among its allowed kinds with weight above 0 against none (weight 2); suspended fourth, major seventh and leading tone at most once a theme, the ninth and the appoggiatura any number of times; a bar takes one sound, and a bar that varies another (its source `variant:<bar>`, R-783) first takes that bar's ninth or appoggiatura when its unit allows it. A sound on a chord that already has its color (`add9`, `maj7`, `sus4`) does not write the suffix again. A sound that cannot be realized is dropped. Each is written as anchors (pitches on note onsets, kept under the climax and inside the range), events and a changed chord text: **appoggiatura** a scale step above a chord tone on the bar's first note, resolving to the second note of the same chord; **ninth_downbeat** over a major or minor triad in root position held a beat or more, the chord gaining `add9` (`iadd9` in the case of its quality); **major_seventh** on the bar's longest note over I or IV (major) or III or VI (minor), the chord gaining `maj7`; **sus4_dominant** over a dominant that fills the bar: `Vsus4` for the first cell and the dominant after it, the first note the tonic, the first note of the second cell the leading tone; **leading_tone** on the bar's last note over V or V7, with the final tonic a semitone above it on the next bar's first note.
4. **The chords are read** (`api_blueprint_chords`, the reader a request's blueprint uses), the melody range is set, and the plan is built and run as a request's blueprint is.

## The default (R-756)

A theme request that names no `development` is written as a blueprint when `generate_refusal` finds nothing against it (`generate_blueprint` is then set and the brief and the explanation say `blueprint`); a request that does not fit, or one that names `melody`, `balanced` or `theme`, is composed as it was. When no blueprint could be written and composed for a request that did not ask for one (every seed stuck), `composer_api_theme` composes it again as `balanced` rather than refusing it. The GUI's form default and `ursatz listen`'s are `blueprint` (the vocabulary's `defaults.theme.development`); `listen` names no development unless `--development` is given, so a sample that does not fit is balanced. Pieces are not themes: their sections do not go through it. The snapshot tests pin `balanced` in their requests (`theme/one-motive.json`, `period-contrast.json`) and `theme-blueprint` records the default.

## Ranking

`blueprint.candidates` above 1 makes `api_grow_run` collect that many themes for each one kept (`critic.candidates` instead when `critic.rank` is on and larger) and rank them with the critic ([critic.md](critic.md#ranking-blueprint-candidates-r-755)); `api_theme.c` sets the run's critic settings to the request's, or the defaults, whenever a blueprint is generated. The kept theme's `critic` and the `rejected` candidates are in the response; with `candidates` 1 neither is.

## The echo

Each theme of the response has `blueprint`, in the form a request's `blueprint` reads: each bar's `chords`; for every bar outside the basic-slot ideas its drawn `rhythm`, with `anchors` and `events` (the onsets in beats, the pitches as note names); the `climax`. Sent back with the same motif, `development` `balanced`, the theme's `seed` and the melody range of the run (the climax at the top), it renders the same notes. Beside it each theme has `blueprint_sources` (R-783, API 4.11), 8 texts saying where each bar's rhythm came from: `motif` (the basic idea's bars), `restate` (a bar that restates the motif), `variant:<bar>` (the bar it varies), `contrast`, `fragment:<bar>`, `liquidation:<bar>` (the bar it repeats) and `cell:<K11 id>`; a request's blueprint does not read them. The brief and the explanation say `blueprint`; the vocabulary's `theme_developments` has the fourth row. `listen --development blueprint` asks for it.

## The motif strategy

`strategy` `blueprint` of the random motive and `listen --strategy blueprint` draw a two-bar motif from the same expectations: the basic idea's chords and rhythm jobs, a ninth or an appoggiatura on the downbeat. The rhythm helpers the generator and the strategy share (`composer_rhythm_cells`, `composer_rhythm_cell_notes`, `composer_rhythm_draw_cell`, `composer_rhythm_variant`, `composer_rhythm_contrast`, `composer_draw_weighted`) are in `motive_blueprint.c`. See [cli-random-motive.md](../../cli/docs/cli-random-motive.md#the-blueprint-strategy-r-753).

## Measured (P69c, gate 2)

`test_blueprint_generator_sweep` ([testing/theme-quality.md](testing/theme-quality.md#the-blueprint-generator-sweep-p69c-gate-2-of-r-757)), seeds 1 to 10, default development, `blueprint.candidates` 1:

| Fixture (key C) | Sentence | Period |
|---|---|---|
| `continuation/s77-chords` (major, 4/4) | 10 of 10 | 10 of 10 |
| `continuation/u51-chords` (minor, 4/4) | 10 of 10 | 10 of 10 |
| `rates/two-bar-3-4` (minor, 3/4) | 10 of 10 | 10 of 10 |
| `motifs/motive-d-minor-arpeggio` (minor, 4/4) | 10 of 10 | 10 of 10 |

In every composed theme the fixed items of the echoed blueprint hold, the range, climax, half-note and rhythm checks pass. Gate 3 is a `Listen Ursatz` round after the pull request merges.

## Measured (P69d, gate 2)

The same sweep with P69d's clauses ([testing/theme-quality.md](testing/theme-quality.md#the-blueprint-generator-sweep-p69c-gate-2-of-r-757)), 80 themes, default weights; before the phase (at `04f269d`) and now:

| Measure | Before | Now | Pinned |
|---|---|---|---|
| Composed (each case, of 10) | 10 | 10 | at least 8 |
| Themes holding R-775's span (16, or 17 with one top note) | 48 | 78 | at least 72 |
| Themes with no leap over an octave | 80 | 80 | at least 72 |
| Themes with two colored chords or events | 23 | 80 | all |
| Sentences with a pitch repeated in bar 5 | 29 of 40 | 2 of 40 | at most 9 |
| 4/4 and 6/8 sentences whose bar 4 is the motif's first half bar twice | 0 | 30 of 30 | all |

## Measured (P73, gate 2)

The same sweep after P73's seeds and fragment anchors (R-789: attempt seeds hashed from the request seed, the generator seeded from the motif too, fragment anchors only as figures), 80 themes; before the phase (at `a9798153`) and now:

| Measure | Before | Now | Pinned |
|---|---|---|---|
| Composed (each case, of 10) | 10 | 10 | at least 8 |
| Themes holding R-775's span | 78 | 80 | all |
| Themes with no leap over an octave | 80 | 80 | all |
| Sentences with a pitch repeated in bar 5 | 2 of 40 | 2 of 40 | at most 2 |
| Different melodies of the 80 themes | 49 | 80 | all |
| Themes composed at the seed of their request | 47 | 53 | at least 53 |
