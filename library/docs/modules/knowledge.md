# knowledge

[Docs index](../README.md): the Ursatz docs by topic.

Path `library/theory/knowledge/`. The knowledge snapshot: every entry of `knowledge/` as the build embedded it, plus a user's own files, read once into an immutable `KnowledgeSnapshot`. The entry format, the kinds and how to add an entry are in [knowledge/README.md](../../../knowledge/README.md).

## Provides

`KnowledgeSnapshot`, `KnowledgeEntry`, `Relation` (K6), `Instrument`, `EnsembleTemplate` and `EnsembleSlot` (K12), `VocabularyEntry` (K4), `FormalFunction` (K7), `ThemeType` (K8), `VoicingEntry` (K3, `voicing_entry.h`), `PatternEntry` (K11, `pattern_entry.h`), `SchemaEntry` (K5, `schema_entry.h`; see [schemas.md](schemas.md)) and `RuleEntry` (K13). The loaders of the kinds that have a file of their own (`knowledge_vocabulary.c`, `knowledge_rule.c`) read into the snapshot's slot through `knowledge_internal.h`, which only this folder includes. `PitchMaterial` and `ChordType` are `model/pitch`.

## The moves of a tonal relation (K6, R-795)

A tonal relation entry may list `reached_by`: 1 to 5 distinct words from `pivot`, `direct`, `chromatic`, `common-tone` and `enharmonic`, in the order the entry prefers them. `read_tonal` reads them as `Relation.tonal.moves` (`RelationMove`, at most `RELATION_MOVES_MAX`) with `move_count`, 0 when the entry gives none. `relation_move_name` and `relation_move_from_name` convert between the enum and the words. Anything else in `reached_by` is refused with `content.reached_by`. `omt.relation.tritone` (six semitones, same material) lists `chromatic`, `common-tone` and `direct`.

## The instrument kind (K12, R-603)

`theory/knowledge/instrument.h` holds what a performer part needs from an instrument entry. The entry's `content` becomes an `Instrument`:

| Field | Meaning |
|---|---|
| `family` | `keyboard`, `strings`, `woodwinds`, `brass`, `percussion`, `voice` or `plucked` |
| `transposition` | sounding minus written, in semitones (-36 to 36) |
| `clefs`, `staff_count` | the default clef of staff 1, 2 and so on; the staff count is how many there are (1 to `INSTRUMENT_STAVES_MAX`) |
| `lowest`, `highest`, `has_range` | the sounding range, MIDI numbers 0 to 127; `instrument_in_range` tests a note against it. A General MIDI entry (id `general-midi.…`) keeps no range: `has_range` is false, `lowest` and `highest` are 0 and 127, and every MIDI number is in range. Every other entry needs one (R-547 adds real ranges later) |
| `has_comfortable_range`, `comfortable_lowest`, `comfortable_highest` | an optional range inside the full one |
| `general_midi_program` | 0 to 127, numbered from 0 |
| `sustain_pedal` | true when the entry lists the sustain pedal |
| `percussion` | true for a drum kit (R-816): its clef is `percussion` (`INSTRUMENT_CLEF_PERCUSSION`) and its notes are General MIDI percussion keys on channel 10 |

An ensemble entry becomes an `EnsembleTemplate`: slots in order, each with the id of an instrument entry, a part name unique in the template, a player count of at least 1 and optional `roles` (1 to 12 distinct names of the twelve line roles of `library/realization/line.c`: `roles[]`, `role_count`), the lines the slot plays when an arrangement uses the template (R-819).

```c
const Instrument *piano = knowledge_snapshot_instrument(snapshot, "omt.instrument.piano");
const EnsembleTemplate *solo = knowledge_snapshot_ensemble(snapshot, "omt.instrument.solo-piano");
```

Both lookups return NULL for an id that is absent or of another kind or subtype. Every field the loader reads is checked; a bad one refuses the build with `KNOWLEDGE_ERR_FIELD` and `<file>: <id>: content.<field>: <problem>`. An ensemble slot whose instrument is not an instrument entry of the snapshot (embedded or user) refuses it too. `omt.json` holds the piano and a solo-piano ensemble. `general-midi.json` (P74, R-817) holds nine instruments with no range, each by its General MIDI program (numbered from 0): `trumpet` 56, `trombone` 57, `french-horn` 60, `electric-bass` 33, `strings` 48, `flute` 73, `clarinet` 71, `square-lead` 80 and `percussion` (the Drum kit, program 0, `percussion` true, clef `percussion`); and the ensemble `general-midi.instrument.horn-band`: Trumpets (2, melody), Horns (2, harmony-line and counter-melody), Bass (1, bass), Piano (1, `omt.instrument.piano`, chords and accompaniment), Strings (1, pad) and Drums (1, drums). `tools/ci/check-knowledge.py` requires a range for every entry whose id does not start `general-midi.`, a percussion clef exactly when `percussion` is true, and slot roles from the twelve names. Instrument ranges from her printed tables come in a later phase (R-547). A keyboard instrument may carry `keyboard` (P75, R-828): `hand_span` (5 to 24 semitones), `notes_per_hand` (1 to 10) and `hand_crossing`, read into `has_keyboard`, `hand_span`, `notes_per_hand` and `hand_crossing`; the piano has 12, 5 and true (source `ursatz`). Another family with `keyboard` is refused at `content.keyboard`.

## The modal fields, chord constructions and voicings (P69 B1)

A `PitchMaterial` carries `primary_degrees`, `avoided_degrees` (the numerals of `primary_chords` and `chords_to_avoid` read as degrees; the case and the `o` are checked against the stacked triad by `check-knowledge.py` and not kept), `characteristic_degrees` and `cadence` (an id, or NULL), each count 0 when the entry gives none. A numeral with an alteration (`bII`) or a degree above the step count refuses the build with `content.primary_chords` or `content.chords_to_avoid`. A cadence-kind `VocabularyCadence` gains `material` (linked once every entry is read), `approach_count`, `approach_degrees[3]` and `arrival_degree`: the dorian cadence is degree 4 then 1 of `omt.material.dorian`.

A `ChordType` gains `construction` (`ChordConstruction`, tertian when the entry gives none); `knowledge_snapshot_chord_type_count` and `_at` list the chord types in id order.

`voicing_entry.h` holds a `VoicingEntry`: `members` (a role and 0 to 35 semitones, rising from the root at 0) and `fits`, the chord types it sounds (`const ChordType *`, linked once every entry is read; a fit that is no chord type refuses the build with `content.fits`). Members that do not rise refuse it with `content.members`. `knowledge_snapshot_voicing`, `_voicing_count` and `_voicing_at` find them; no application reads them before P69 B9, so they have rows in `tools/ci/reach-allow.txt`.

## The vocabulary kind (K4, R-707)

`theory/knowledge/vocabulary_entry.h` holds a `VocabularyEntry`: the names a C enum stands for, as an entry a person can read and cite. The kind has five subtypes, and every entry has a `code`, the text the C table uses (`"perfect-authentic"`, `"escape-tone"`, `"melody and accompaniment"`, `"tonic"`):

| Subtype | Entries | Fields besides `code` |
|---|---|---|
| `cadence-kind` | the rows of `harmony_cadence_kinds.c` but `authentic-unspecified` (9) | `label`, `abbreviation`, `core`, `strength`, `conclusive` (the row's own) |
| `embellishment` | the ten `NonChordTone` names | `approach`, `leave`, `direction`, `metric` |
| `texture` | the six `StandardTexture` names | `category`, the code of a texture entry (`standard_texture_category`) |
| `progression-type` | prolongational, cadential, phrase model, sequential (4) | none; examples are chord lists for readers and the check |
| `function` | the three `HarmonicFunction` names | none |

```c
const VocabularyEntry *tone = knowledge_snapshot_vocabulary(snapshot, "omt.vocabulary.suspension");
```

The lookup returns NULL for an id that is absent or of another kind. An unknown subtype, a code that is not lowercase words, a missing or bad field of the subtype, or a texture whose category is no texture entry's code refuses the build with `KNOWLEDGE_ERR_FIELD` and `<file>: <id>: <field>: <problem>`. The enums stay the identity at run time: the test `vocabulary_entries` pins each C table to its entries both ways, so the two cannot drift. Readers of the entries in grow (the progression types through the formal functions) come with P67 B6.

## The formal function and theme type kinds (K7 and K8, R-708)

`theory/knowledge/form_entry.h` holds what a theme is made of. A `FormalFunction` (kind `function`, subtype `formal-function`) says what an idea, a subphrase or a phrase does in a theme and what its harmony and surface follow from that:

| Field | Meaning |
|---|---|
| `core`, `level` | initiating, medial, concluding and so on; `idea`, `subphrase` or `phrase` |
| `harmony` | one to four progression-type entries, in order of preference |
| `harmonic_rhythm`, `rhythmic_activity` | `any`, `faster` or `slower` against the idea before |
| `keeps_motive_harmony` | `motive_harmony` is `keep` (the harmony holds the motive's chords) or `free` |
| `cadence` | `none`, `weak`, `strong` or `any` (any when the entry says nothing) |
| `contrast_against`, `aspects` | for a contrasting idea: the function it contrasts against and, per dimension of R-709 (rhythm, contour, register, density), the least distance |

A `ThemeType` (kind `theme-type`) is a beginning and an ending (functions of subphrase or phrase level) and 2 to 6 ideas, each with its idea-level function, the slot its motive is drawn for, its half, its units (eighths of the theme) and its cadence (`none`, `first` on an antecedent's contrasting idea, `final` on the last idea). The entries are the nine pairings of the Composer's theme shape table: the sentence, the period and seven hybrids.

```c
const ThemeType *type = knowledge_snapshot_theme_type_of(snapshot, "presentation", "continuation"); /* the sentence */
const FormalFunction *fragment = type->ideas[2].function;
```

A harmony id that is no progression-type entry, a contrast target that is no formal function, a beginning or ending of idea level or an idea of any other level refuses the build with `KNOWLEDGE_ERR_FIELD` and `<file>: <id>: <field>: <problem>`. Grow does not read the entries until P67 B5 and B6; the test `test_theme_shape_entries` pins the Composer's table to them.

An `ArrangementRole` (subtype `arrangement-role`, R-841) says which lines of a game loop rest in a section role (`intro`, `body`, `turnaround`, `ending`; core or auxiliary) and the pass (1 to 4) each line role enters in; `knowledge_snapshot_arrangement_role(snapshot, code)`, `_count` and `_at` read them (`knowledge_arrangement.c`). The four `ursatz.json` entries are the default arrangement; a role word is one of the twelve line roles, each once, and a role or pass outside them refuses the build.

### Slot expectations (K8, P69c B1, R-749)

An idea of the sentence and the period carries an optional `expect` object (`ThemeTypeIdea.expect`, `present` false for the seven hybrids, which have none). Each list is per unit of the idea, so its length is the idea's `units`:

| Field | Meaning |
|---|---|
| `jobs` | one list of one to five words per unit: `motif`, `variant`, `contrast`, `running`, `long`, `syncopated`, `liquidation`, `cadence`, `fragment` (bits `THEME_JOB_*`; the first listed word of a unit is its lowest bit, not its place in the file) |
| `harmony` | one to six alternatives: `chords` (one text per unit, the own-harmony syntax, "IV V@2") or `restate` (the basic idea's texts), each with a `type`, one of the idea function's `harmony` entries |
| `climax` | the units that may hold the line's highest note (bit k: unit k) |
| `sounds` | per unit, the kinds it may take: `ninth_downbeat`, `sus4_dominant`, `appoggiatura`, `major_seventh`, `leading_tone` (bits `THEME_SOUND_*`) |

A `jobs` or `chords` list whose length is not the idea's `units`, a unit at or past `units`, an unknown or repeated word, or a harmony type that is not in the idea function's `harmony` list refuses the build with the entry id and the idea name; `tools/ci/check-knowledge.py` makes the same checks. The Composer reads the expectations from P69c B3 (`composer/docs/blueprint-generator.md`).

## The rule kind (K13, R-717)

`theory/knowledge/rule_entry.h` holds a `RuleEntry`: a judgment of a candidate, or a limit on it, as an entry a person can read, cite and change. The kind has three subtypes:

- `constraint`: a declared limit (R-539). It has a `stage` (motive, harmony, melody, texture or counterpoint), `waivable` and the `setting` that waives it. The repository holds the seven melody rules of Fux (`knowledge/rule/fux.json`, setting `melody.waive`) and the five voicing checks of the texture stage (`knowledge/rule/omt.json`, stage `texture`, setting `texture.waive`: `omt.rule.voicing-parallel-fifths`, `-parallel-octaves`, `-direct-perfects`, `-seventh-resolves`, `-leading-tone-resolves`, P73 B9).
- `evaluator`: a weighted judgment in her words (`knowledge/rule/michelle.json`, source `michelle`). It has a `default_weight` from 0 to 20 and up to four `parameters`, each a `Rational` (an integer, or a string `n/d` with a positive denominator).
- `observation`: a plain-word note on what was heard. It is never scored and never refuses. `knowledge/rule/ursatz.json` (source `ursatz`, P75, R-830) holds the five playability observations of scope `performer-part`: `out_of_range`, `hand_stretch`, `hand_crowd`, `hand_crossing` and `shared_key`.

Every rule has a `code`, a `scope` (note, line, line-pair, sonority, progression, phrase, section, movement, performer-part or set), a `message` and a `function`. The message is a template: a placeholder is `{name}` with a name from `bar`, `beat`, `first`, `last`, `count`, `value`, `limit`, `planned`, `heard`, `idea`, `against`, `aspect` and `amount`. The function is the name of the C function that checks the rule. It is data here and a table in the application that owns the function, and a test of that application pins the two together both ways (the Composer's `test_critic_rules`).

```c
const RuleEntry *rule = knowledge_snapshot_rule(snapshot, "michelle.rule.rhythmic-monotony");
/* rule->subtype == RULE_EVALUATOR, rule->default_weight == 1, parameter "run" == 3 */
```

The lookup returns NULL for an id that is absent or of another kind. An unknown subtype, a bad code, scope or function, a message longer than 200 characters or with a placeholder outside the list, a weight outside 0 to 20, a parameter that is neither an integer nor `n/d`, or a constraint without its stage, `waivable` or setting refuses the build with `KNOWLEDGE_ERR_FIELD` and `<file>: <id>: <field>: <problem>`. The test `rule_entries` pins the 31 entries and the refusals; `tools/ci/check-knowledge.py` repeats the code, placeholder and parameter rules over the files.

## The preset kind (K14, R-809)

A `preset` entry of subtype `transformation` holds what a motif's variant is made for: `operations` (0 to 4 steps of the variant registry), `mode`, `tempo`, `register`, `preferences` and `accompaniment`, every member optional (`knowledge/json-schema/preset.transformation.schema.json`). The loader keeps it by its common fields, as it keeps the kinds with no typed struct: `knowledge_snapshot_entry_json` gives the entry and the Composer reads its `content` (`api_read_transform`, [transform.md](../../../composer/docs/transform.md)). Her entries are `user.preset.<slug>`; a fixture is `tests/fixtures/knowledge/valid/preset/michelle.json`.

## The pattern kind and the sus types (K11, P69b B1, R-744, R-745)

A `pattern` entry has one of three subtypes: `rhythm`, `accompaniment` and `groove` (R-823). `pattern_entry.h` holds the `PatternEntry` the loader (`knowledge_pattern.c`) fills: `kind` (`PATTERN_KIND_RHYTHM`, `_ACCOMPANIMENT` or `_GROOVE`, which replaced the `is_rhythm` flag) says which member is set. A `groove` is one bar of drum rows: `meter` (2/4, 3/4, 4/4 or 6/8), `grid` (`eighth` or `sixteenth`), `rows` (a drum name of the [percussion map](io-percussion.md), `kick`, `snare`, `closed-hat` and the rest, to a text of `x` and `.` with one character for each grid unit of a bar: 8 in 4/4 on the eighth grid, 6 in 3/4 and 6/8, 4 in 2/4, twice as many on the sixteenth grid), an optional `fill` (the rows of a section's last bar) and `character`; at most 8 distinct drums across the rows and the fill. `PatternEntry.groove` holds the meter, the grid, the length of a row and the rows sorted by General MIDI key (`knowledge_snapshot_groove` finds a groove by id). Every pattern lookup that takes accompaniment entries skips grooves.

| Subtype | Content | Becomes |
|---|---|---|
| `rhythm` | `meter` (`2/4`, `3/4`, `4/4`, `6/8`), `rhythm` (one bar as a note-list text: `x:e x:e x:q`, `r` for a rest), `jobs` (1 to 3 of `running`, `long`, `syncopated`, `cadence`) | `PatternRhythm`: the meter, the rhythm text and the `PATTERN_JOB_*` bits |
| `accompaniment` | `grid` (`beat` or `eighth`), `steps` (1 to 16), optional `by_meter` (a step list for a meter that has its own), `compound` (default true), `planing` (default false), `layer` (`bass`, `chords`, `arpeggio` or `pad`; default `chords`), `character` (1 to 4 of `lyrical`, `driving`, `dance`, `calm`, `bright`, `dark`) and `pedal` (`chord` or `none`, default `none`; P75, R-829) | `PatternAccompaniment`: `beat_grid`, `compound`, `planing`, `layer`, `character`, `pedal`, the steps and one step list per `by_meter` key |

A step is `rest`, `chord` (every voice of the chord), `{"member": 0 to 7}` (one member of the voicing), `{"bass_octave": 1}` (the bass note an octave up) or, since P73 (R-792), `{"role": root|third|fifth|seventh|color|bass, "octave": 0 to 2, "or": [1 to 3 roles]}` (the chord's member of that role, with the roles to try when the chord lacks it or the note leaves its window), read as `PatternStep` (`PATTERN_STEP_REST`, `_CHORD`, `_MEMBER`, `_BASS_OCTAVE`, `_ROLE`; `role`, `octave`, `or_count` and `or`). A bad role step is refused with `content.steps: a role step is not {"role": root, third, fifth, seventh, color or bass}`, a bad layer or character with `content.layer` or `content.character`. The loader checks the rhythm's tokens (`x` or `r`, a colon, a duration letter with up to two dots or a 3, an optional tie) and that the durations fill one bar of the meter; the Composer's note-list reader reads the text. A rhythm that does not fill its bar is refused with `<file>: <id>: content.rhythm: <why>`; a bad grid, step, member or `by_meter` key with the same form.

```c
const PatternEntry *cell = knowledge_snapshot_pattern(snapshot, "michelle.pattern.run-groups");
/* cell->is_rhythm, cell->rhythm.jobs == PATTERN_JOB_RUNNING, cell->rhythm.rhythm == "x:e x:e x:q x:e x:e x:q" */
```

`knowledge_snapshot_pattern`, `_pattern_count` and `_pattern_at` (id order) are defined in `knowledge_pattern.c`; the lookup returns NULL for an id that is absent or of another kind. `knowledge/pattern/` holds the four Schoenberg accompaniment patterns, the five reference ones, seven drum grooves from Open Music Theory (`omt.json`: `rock-beat` and `four-on-the-floor` with a fill, `half-time`, `double-time`, `dembow`, `triple-backbeat`, `compound-rock-beat`), `michelle.pattern.planed-chords` (the one figure with `planing`: each later chord keeps the first chord's voicing shape, R-763) and 23 rhythm cells.

`ChordMemberRole` gains `CHORD_MEMBER_SUSPENDED_SECOND` (`"suspended-second"` in an entry), and `omt.json` the chord types `omt.chord-type.sus2` (root, second, fifth) and `sus4` (root, fourth, fifth). `knowledge_snapshot_chord_type_of` finds them by their masks, so the chord reading names a bare second-and-fifth or fourth-and-fifth sonority `sus2` or `sus4`. The chord reading's `members_by_role` keeps its ten roles: a suspended-second member is not in it.

The `form` kind (K9, subtype `loop`) has no loader of its own: the snapshot keeps it by its common fields (id, kind, subtype, name, status, version, hash) and `knowledge_snapshot_entry_json` gives its content. `knowledge/json-schema/form.loop.schema.json` is the shape of that content (a meter and 1 to 32 sections without fills); the workshop checks the sections with the plan codec and offers the forms (`workshop/docs/knowledge.md`).
