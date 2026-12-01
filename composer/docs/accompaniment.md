# Accompaniment

`accompaniment` (`<ursatz_composer/accompaniment.h>`) is a Fill operator for the inner voice lanes. It reads a
harmony lane, a bass lane and a melody lane that are already written and writes an accompaniment under the melody and
over the bass, in the inner voices 1 to 3 (R-065). Patterns are Composer vocabulary: the library names none (R-063).
It is the texture stage of [grow](grow.md), and it applies to any plan that has the targets below. Back to the [docs index](README.md).

## The target

A Constrained inner voice span, voice 1, with an `accompaniment` constraint ([plan-format.md](../../library/docs/modules/plan-format.md)) on the
span or on its owner, over the time of a harmony target: the chord spans under it tile it exactly (so it is whole
bars), its bass and melody are written (Given or Realized, none open), and it lies in one key and one meter.

The other voices the pattern needs, 2 and 3, are Constrained spans over the same time, or are not there at all. One
candidate writes every voice: a voice the pattern needs and has no span is added as a Realized span of the same owner;
a voice the pattern does not use and has an open span is written empty (a span with no notes, which the plan
allows only for an inner voice). Any other span in voice 2 or 3 over the time makes the target one the operator does
not apply to.

A returning section may be given its accompaniment by a setting (R-518): a return of the variation `setting` keeps the returned section's harmony, bass and melody, drops its inner voices, and opens new targets of this shape over the harmony targets, voice 1 carrying an `accompaniment` constraint of the pattern the return names. The texture stage writes them as for any other target. See [piece.md](piece.md).

## The constraint

| Member | Meaning |
| --- | --- |
| `pattern` | `block`, `arpeggiated`, `alberti`, `oom-pah`, `motive`, `entry` or `any`. |
| `pattern_id` | With `entry` only, and required for it: the id of a K11 accompaniment entry that is not one of the four (`michelle.pattern.arpeggio-wave`). Written to the plan only when set. |
| `motive_node` | With `motive` only, and required for it: the name of the material node holding the accompaniment motive. |
| `texture` | A `standard-texture` name the written parts are to be heard as (`homophony`, `homorhythm`, `melody and accompaniment`), or none. |
| `low`, `high` | The MIDI pitches the accompaniment keeps to; 48 and 67 when absent. |

Times inside the operator are `Rational` positions in whole notes from the start of the target. The beat is the meter's
(1 over the beat unit, 3/8 in a compound meter), so a meter whose beat unit does not divide 128 (the old whole note grid) is accepted.

## The patterns

All sit on the meter's beat: a quarter in 2/4, 3/4 and 4/4, the dotted quarter in 6/8 (a compound meter), and the
eighth for the figures. A chord is written on every beat from the harmony lane's numeral in the key. The figure of the
first four is read from a K11 pattern entry (below); the table says what each writes.

| Pattern | Voices | What is written |
| --- | --- | --- |
| `block` | 1 to 3 | The chord on each beat, held to the next: one chord tone for each voice, voice 1 the top. |
| `arpeggiated` | 1 | The chord's tones, low, middle, high, middle, one for each eighth, the figure restarting on every bar. |
| `alberti` | 1 | Low, high, middle, high, one for each eighth, restarting on every bar. A simple meter only: it is refused in 6/8, and `any` leaves it out. |
| `oom-pah` | 1 to 3 | A rest on the strong beats (the first of a bar, and the third of four) where the bass sounds, and the chord, as the block writes it, on the others. |
| `motive` | 1 | A saved accompaniment motive, restated on each chord (below). |

The figures run on the eighths of the bar, not of the chord, so a bar of 3/4 ends in the middle of a figure
(`low high middle high low high`).

### Patterns as knowledge

The figure of a pattern is data, a K11 `pattern` entry of the subtype `accompaniment` (R-745, [knowledge](../../knowledge/README.md)), looked up in the
snapshot the stage holds. The four above are `schoenberg.pattern.block`, `.arpeggiated`, `.alberti` and `.oom-pah`; the request names
(`block`, ...) map to them, and the notes written are byte-identical to what the code wrote before the entries (45 themes pinned by
`test_accompaniment_patterns`). Any other accompaniment entry is the pattern `entry`, named by `pattern_id`. `any` never picks one.

An entry has a `grid` (`beat`: a step is a beat; `eighth`: a step is an eighth), `steps`, a `by_meter` row for a meter that has its own steps
(keys `2/4`, `3/4`, `4/4`, `6/8`; a meter with none takes `steps`), and `compound` (false: the pattern is not written in a compound meter, as
the Alberti bass is not). The steps are read in turn, by the unit's index modulo their count:

| Step | Writes |
| --- | --- |
| `rest` | Nothing for the unit, and no draw from the run's rng: a beat whose units are all rests is not voiced. |
| `chord` | Every voiced note, held for the unit (voice 1 the top). |
| `{"member": k}` | The k-th note of the beat's voicing, low to high, in voice 1. A voicing of two notes alternates low and high by the unit's index, one of a single note repeats it; a member past the top is the top. |
| `{"bass_octave": 1}` | The bass note sounding then, plus 12, in voice 1. A note that leaves the beat's window (below) is a rest. |
| `{"role": r, "octave": k, "or": [r2, ...]}` | The chord's member of the role `r` (`root`, `third`, `fifth`, `seventh`, `color`, `bass`) in voice 1: the k-th pitch (0 to 2, default 0) of that pitch class at or above the low of the beat's window. A role the chord lacks (a triad's seventh, the color of a plain chord) takes the first of `or` it has, else the root. |

The window of a beat is the register (the plan's `low` and `high`; else the entry's `layer`: `bass` 36 to 60, `arpeggio` 43 to 72, `chords` and `pad` 48 to 67, the default), above the bass note sounding and below the melody. A `role` or `bass_octave` note that leaves it takes the first `or` role whose pitch is inside, else it is a rest: the judge no longer has to refuse the whole candidate for one note (R-792, P73). An entry may also give `character` (1 to 4 of `lyrical`, `driving`, `dance`, `calm`, `bright`, `dark`), which names its sound and changes no note. Role steps name what a note means in its chord, so one figure is written over any chord.

The unit's index counts from the bar line; on an `eighth` grid a chord that starts off the meter's cells counts from its own start. The
voicing search, its slack for the first beat and the order of the rng draws are code and do not change with the entry. A plan in a meter
the entry has no row for takes its default steps (the odd-meter rule of the old oom-pah is gone: no request makes one).

The five reference patterns are in `knowledge/pattern/michelle.json`, from the themes Michelle rated 4 or more:

| Id | Writes |
| --- | --- |
| `michelle.pattern.arpeggio-eight` | A rest, then low, middle, high, middle, low, middle, low over the eight eighths of 4/4; in 3/4 its first six steps. Simple meters. |
| `michelle.pattern.arpeggio-wave` | A rest, then low, middle, high, middle, low, middle, high in 4/4; in 3/4 its first six steps. Simple meters. |
| `michelle.pattern.compound-oom-pah` | In 6/8, the chord on the third and sixth eighth only. |
| `michelle.pattern.octave-pulse` | The bass an octave up on every off-beat eighth, in the `bass` layer (36 to 60); a bass note whose octave leaves the window rests. |
| `michelle.pattern.ostinato` | Low, rest, low, low, middle, rest, low, rest in 4/4; in 3/4 its first six steps. Simple meters. |

A theme request names an entry by its id in `accompaniment.pattern` ([theme-request.md](theme-request.md)); an id the snapshot lacks, a rhythm
cell, or an entry that is not written in the theme's meter is refused. The vocabulary's `accompaniment_patterns` lists the ids. An entry
that the snapshot does not hold, or that is a rhythm cell, in a plan leaves its target open (the operator does not apply).

### Extracted patterns in a theme

A pattern read out of a piece (`ursatz extract`, [extract.md](../../cli/docs/extract.md); the Analyzer's [extraction](../../analyzer/docs/extract.md)) is an accompaniment entry of hers, `user.pattern.<name>`, with role steps and a layer; kept in the data folder it is named by `accompaniment.pattern` of a theme request like any entry. Two are pinned (`composer/tests/fixtures/patterns`, `test_extracted_accompaniment`): John Field's Nocturne 1 left hand (`user.pattern.field-1-left-hand`: root, third, fifth and the root again an octave up, as the 6/8 row of its 12/8 bars, layer `arpeggio`) under a 6/8 theme on a blueprint-strategy motif, and the bass of `ref-1-megaman` (`user.pattern.megaman-bass`: the root, then the root an octave up on the off-beat eighth, layer `bass`) under the u51 theme; each composes on seeds 1 to 5 of 5.

### Chords of any length in beats

Each chord is cut into beats from its own start, the last cut at the chord's end, so a chord of 3 beats, or of 1,
has its own beats. A figure (`arpeggiated`, `alberti`) on a chord that starts on one of the meter's cells runs on the
eighths of the bar as above; on one that starts between cells (after a lead) it starts again with the chord, and a
cut figure keeps its first notes. The motive is restated from each chord's start and cut at its end. Voicing writes
one voicing per chord, of any length.

### The motive pattern

The pattern `motive` reads the Given melody span of the node named by `motive_node` (a motive of the accompaniment
role) and restates it on each chord span, in voice 1; voices 2 and 3 are written empty.

- The motive's rhythm starts at the chord's start and repeats every motive length, cut at the chord's end.
- Each statement starts on the chord tone nearest the motive's first pitch (a tie takes the lower). Each next note moves
  the way the motive does, by the number of chord-tone steps whose distance is nearest the motive's interval (a tie takes
  the fewer steps; an interval of 0 repeats the tone, and so does a move with no tone left in its direction).
- The tones are the chord's tones inside `low` to `high`, above the bass and below the melody sounding with the
  statement. A statement with no such tone is silent, as a beat of the other patterns is.
- In the last bar of the section the target is in (of the target, when it is in no section) the motive is liquidated:
  only the notes that start in its first beat sound, and the last of them is held to the chord's end.

`any` never chooses `motive`; it is written only when named, with a motive in the plan. The motive is not varied by the
registry operations yet.

`any` chooses among the patterns the meter allows and the texture asked for allows: a homophonic texture (`homophony`,
`melody and accompaniment`) every pattern, `homorhythm` the block only. A texture that is not homophonic has no
accompaniment, and the operator does not apply. With no texture, `any` tries every pattern. A pattern named is
written whatever the texture. The operator proposes four candidates (`AccompanimentParams.candidates`), taking the
patterns in turn from one drawn from the run's seed, so each is proposed before one is proposed twice, and every other
choice (which of the voicings that move equally little, the first voicing) also comes from the seed.

## Layers in `lines` (R-822)

The theme request's `lines.layers` ([lines.md](lines.md#accompaniment-layers-r-822)) writes up to four K11 accompaniment entries as layers (chords, arpeggio, pad and a figured bass) in place of the single pattern. The stage is the same: `accomp_read_at` reads a target of any base voice (the accompaniment is base 1, the arpeggio layer 11, the pad layer 21) and `accomp_write_layer` writes one layer from its entry. A single `accompaniment.pattern` is written as before (P73, R-792).

## Voicing

Each beat is voiced on its own, between the bass and the melody: a note has to be above every bass note sounding while
it sounds and below every melody note sounding while it sounds, and inside `low` to `high`. That gives the beat a
window. In it the chord is voiced in the position closest to the one before (the fewest semitones moved, voice by
voice from the top); the first is the one nearest the middle of the window. A voicing:

- is three chord tones when the window has room for three, two notes apart at least (a third is always in it; the
  root may be left out, the bass sounding it; a tone may be doubled; each of the root, third and fifth left out costs
  12 semitones, so a voicing of all three is chosen when there is one);
- is two notes, or one, when the bass and the melody close the window in. The chord is then thinner for that beat;
- is a rest when the window holds no chord tone: the accompaniment is silent for the beat.

The last case is not rare. The bass operator reaches MIDI 60, and a melody can be there too, so a bar of a unison
leaves nothing between them; in a grown theme in C major the last bar can be that.

## The checker

`accompaniment_checker`, for the candidates of this operator (others go to `harmony_phrase_checker`):

- Hard: every note a chord tone of the harmony sounding at its start; inside `low` to `high`; above the bass and below
  the melody at every moment it sounds. A candidate that breaks one is rejected, and the operator proposes none
  that does.
- Soft, the score being the share that hold: the candidate moves fewer than 3 semitones per voice per chord change on
  average; and, when the constraint names a texture, `standard-texture` hears that texture, or the texture whose
  category it is, in every measure of the span.

### How the texture is heard

The melody, the bass and the candidate are given to `standard_texture_analyze` (the library's analysis adapter, with its
default configuration) as three tracks: the melody the first, the bass the second, the accompaniment the third, its
voices the voices of the track, so a block chord is three voices that attack together and a figure is one. The analysis
cuts the span into measures and classifies each: the span is heard as asked when every measure is heard as the
texture asked for or as a texture of the category asked for. (`homophony` is a category: `homorhythm` and
`melody and accompaniment` are heard as it.) The analysis gives no measure the single answer `homophony`, so asking for
it means one of the two.

The library at this pin has no Ursatz-Analyzer texture stage, so the input is built here from the lanes.

## Growing with an accompaniment

`GrowRequest.has_accompaniment` and `GrowRequest.accompaniment` ask for one ([grow.md](grow.md)); `grow --accompaniment`
and `--texture` ([cli-grow.md](../../cli/docs/cli-grow.md)) set them. `grow-theme` opens, for every harmony target, a Constrained inner
voice span over the same time: voice 1 with the constraint, and voices 2 and 3 for a block, an oom-pah and `any`. With
`GrowRequest.accompaniment_motive` (an accompaniment-role motive of at most a bar, not with a voicing) the request makes
the accompaniment: the motive is the material node `acc`, in the last bar of the material, the constraint is pattern
`motive` naming it, and only voice 1 is opened; `texture`, `low` and `high` come from `accompaniment` when
`has_accompaniment` is set. The
texture stage runs after the melody and writes them. An accompaniment is written for each harmony target and not for
the whole theme, so the first chord of a target is voiced from the middle of the window and not from the last chord of
the one before.

## Measured

`tests/test_grow_accompaniment.c` grows 100 themes (C major 4/4 and D minor 3/4, the five patterns, seeds 1 to 10):
every one is complete and every note holds the hard rules, worked out in the test from the lanes.

Run as `test_grow_accompaniment heard`, it grows 20 themes with `any` and the texture `melody and accompaniment`
(seeds 1 to 10 in both) and asks `standard-texture` to hear the whole theme. The numbers are its baselines at `243bd316`
(R-698): the test fails below 7 themes or 125 measures and passes when a number holds or improves; the target, every
measure of every theme, is printed and does not gate.

| | Heard as melody and accompaniment |
| --- | --- |
| Themes, in every measure | 7 of 20 (35.0%) |
| Measures | 125 of 160 (78.1%) |

Of the 28 measures that were not heard when this was first measured (132 of 160), 25 were heard as homorhythm and 3 as monophony. The monophony is a bar with no room for the
accompaniment, bass and melody both on MIDI 60 (above). The homorhythm is the classification: the adapter reads voices
that attack together at 75% of the attack times or more as rhythmically unified, and a melody that moves with the
accompaniment's beat is read so. The operator asks the analysis of each target, and where none of its four candidates is
heard as asked (the first two bars of seed 9 in C major are such a target) it keeps the smoothest of them. It is not
tuned to the analysis's answer.
