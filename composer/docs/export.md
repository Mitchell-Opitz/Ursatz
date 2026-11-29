# Export

A plan is written as a MIDI file or a MusicXML file. The Composer renders the plan (`render.h`), makes a work of it (`render/movement_build.h`:
one movement `m1` whose lines, one for each lane voice, are all assigned to one piano part, R-599) and hands the work to Ursatz's movement
export (`movement_export_midi`, `movement_export_musicxml`), which writes the file through the MIDI renderer and the MusicXML exporter. The
piano and its ensemble are the K12 entries `omt.instrument.piano` and `omt.instrument.solo-piano` of the call's knowledge snapshot, so every
export function takes it first (`rendered_plan_midi_bytes(knowledge, rendered, options, ...)`). Every command that writes `--midi` or `--musicxml` (`grow`, `fill`, `regenerate`,
`variations`, `harmonize`, `progression`, `counterpoint`, `develop`, `export`) shares these options. Back to the [docs index](README.md).

Notes are spelled in the key in force at their onset: a note of the key's scale takes its signature spelling
(`standard_tonality_key_signature_of`), a note that is a member of the chord sounding at its onset (the plan's harmony lane: root, third, fifth,
seventh or ninth of its Roman numeral, an applied numeral through its target; not a borrowed chord) is written as that member (C-sharp in D minor over V),
any other is placed on the line of fifths, sharp in a sharp key or none, flat in a
flat key (`pitch_spelling_from_fifths`), and its octave is the one that sounds at the MIDI
pitch (octave 4 C is 60). The key's signature count is `standard_tonality_key_fifths` of its tonic.

## Options

| Option | Effect |
| --- | --- |
| `--tempo <bpm>` | A tempo in the MIDI and the MusicXML file. Quarter notes per minute from 20 to 400, a whole number or a fraction like `195/2`. Default: none. |
| `--plain-midi` | MIDI without track names and without section markers (the file the Composer wrote before names and markers). |

In C these are `PlanExportOptions` (`export.h`): `tempo_numerator` and `tempo_denominator` (0 and 0 is no tempo),
`track_names` and `section_markers`. `plan_export_options_default()` is no tempo, names and markers on. Every export
function takes a `const PlanExportOptions *`; NULL means the default.

| (C only) `loop_markers`, `loop_start`, `loop_end` | MIDI: the markers `loopStart` and `loopEnd` ([below](#loop-markers)). The `piece` command sets them on the loop version. |

A plan stores no tempo. The tempo is an export option only, so the same plan can be written at any speed.

## MIDI

Format 1, 480 ticks per quarter note when every time lands on a whole tick there and otherwise the smallest division
that does (section starts included).

- **Tracks.** Track 0 is the conductor: tempo, time signature, key signature and markers. Track 1 is the piano, one track
  for every line: each line is a channel, numbered in the order the lines first sound (channel 9 is skipped), and each
  channel starts with a program change (the piano, program 0). A plan of more than 15 lines is refused
  (`PLAN_EXPORT_ERR_TOO_MANY_VOICES`). The notes of every channel are those of one track per line, which an export wrote before API 2.1.
- **Names.** With names on, each track starts with a Sequence/Track Name (`FF 03`) at tick 0: the conductor track is
  named for the form node (`piece` when the form has no name) and the piano track `Piano`.
- **Markers.** With markers on, every section that is not source material gets a Marker (`FF 06`) in the conductor track
  at its start: its form letter (`A`, `B`, `A'`) when it has one, else the node's name. A marker follows the tempo, time
  signature and key signature events at the same tick.
- **Tempo.** One region from tick 0. The tempo is written as whole microseconds per quarter note, rounded to the nearest
  (96 is 625000, 195/2 is 615385). A tempo that is zero in one part only, or does not fit 1 to 16777215 microseconds,
  is refused (`PLAN_EXPORT_ERR_NOT_REPRESENTABLE`).

### Loop markers

With `PlanExportOptions.loop_markers` the conductor track also carries a Marker `loopStart` at `loop_start` and a Marker
`loopEnd` at `loop_end` (whole notes from the start of the piece, as a `Rational`), after the section markers at the same tick.
A game reads them to play the intro once and then repeat the region between them without a gap. They are independent of the
names and section markers (`--plain-midi` keeps them) and are in the conductor track only. A time that no division up to the
renderer's limit holds is refused (`PLAN_EXPORT_ERR_NOT_REPRESENTABLE`). MusicXML has none.

## MusicXML

One part `piano`, named `Piano`, of two staves (one when no line is on the lower staff; a motive alone is one staff). The melody is on staff 1 and the bass on
staff 2; an inner voice is on staff 1 when the mean MIDI number of its notes is 60 or more, else on staff 2 (R-599). Each line is a voice of the part
(`<voice>` 1, 2, ...) and the General MIDI program of the part is the piano's. Every note's `xml:id` is its performer note id, `piano-n<plan note id>`
(R-601: the id the plan gave the note, which survives saving), so a score read back keeps the ids. With a tempo, the part carries `<sound tempo="96"/>` at the start.
The value is 60,000,000 divided by the whole microseconds written, so a tempo that is not a whole number of microseconds
reads back as its nearest value (140 bpm as 140.00014). Names and markers are MIDI only: Ursatz's MusicXML export has no
rehearsal marks. Each part starts with a clef written by Ursatz's export (export format 2): G on line 2 or F on line 4,
chosen from the written pitches of that part, and changed where the part's notes move to the other staff's range.

## Tests

`tests/test_export_daw.c` (a filled rounded binary at tempo 96: same notes and tempo on re-import, names, markers at the
section starts, plain bytes equal to Ursatz's renderer with no options, MusicXML tempo) and `tests/cli_export.cmake`
(`--tempo` and `--plain-midi` on `fill`, `export`, `regenerate`, `variations`, and their errors).
