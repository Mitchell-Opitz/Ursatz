# The lines pass (API 4.15, R-818)

After a theme is composed, the lines pass can add lines of their own beside its melody, bass and accompaniment: inner voices of the plan, each a line with a role and a name. They are written on each made theme's plan after the composition, so the compose run and the critic hear the theme as it was composed, and the plan file, the MIDI file, the MusicXML and the realization all carry them. A request without `lines` composes and writes as it did.

## The member

`lines` is a member of the theme request: `null`, or an object of the lines to write. This page covers `harmony`, `counter_melody`, `layers` and `drums`. A member that is not one is refused at `/lines/<x>`: "lines takes harmony, counter_melody, layers and drums".

| Member | Meaning |
|---|---|
| `drums` | `null`, or `{"groove": <id of a K11 groove>}`: a groove of the theme's meter (a 4/4 groove on a 3/4 theme is refused at `/lines/drums/groove`: "the groove is 4/4; the theme is 3/4") |
| `layers` | 1 to 4 accompaniment layers: each a K11 accompaniment entry id, or `{"pattern": <id>, "layer": "chords", "bass", "arpeggio" or "pad"}` (the entry's own layer when not given); the layers are distinct. Not beside `voicing`: "layers replace the accompaniment; voicing writes a chorale" (`/lines/layers`) |
| `counter_melody` | `null`, or `{"side": "below" or "above" (default below)}` |
| `harmony` | `null`, or `{"side": "below" or "above" (default below), "prefer": "thirds" or "sixths" (default thirds), "break": [...]}`. `break` is at most 32 of `"cadence"` (the last bar of each phrase) and whole bar numbers from 1 |

## The voice blocks

The plan's inner voices are numbered by block: the accompaniment is voices 1 to 8, the arpeggio layer 11 to 18, the pad layer 21 to 28, the harmony line 31, the counter-melody 32 and the drums 41 and up. Each line written is a lane span of its voice over each melody span (the melody span's owner and span, Realized) and a row of the plan's `lines` table `{voice, role, name}`: the harmony line is `{31, "harmony-line", "harmony line"}`. An [arrangement](arrangement.md) gives the lines to parts by those roles.

## The harmony line (R-820)

For each melody note, outside the break bars, in time order: the diatonic third and sixth on the line's side that are in the key's material, in the register (below 48 to 79, above 55 to 88) and more than 2 semitones above the bass sounding then. Each has a cost: 0 for a chord tone, else 3 on a strong position (a bar's start, the middle of a 4/4 bar, the second pulse of a 6/8 bar) and 1 elsewhere; plus a quarter of the leap from the previous harmony note; plus 0.5 for the interval not preferred; plus 100 for parallel fifths or octaves with the bass. The cheapest is taken (ties: the preferred interval, then the pitch nearer the melody) unless its cost is 100 or more, or 3 or more on a strong position.

Otherwise, and in a break bar, the line holds its previous note when that is a chord tone on its side making a third, fifth or sixth with the melody above the bass; else it takes the chord tone on its side at least 3 semitones from the melody (unison, third, fifth or sixth) nearest the previous note; else it rests. In a break bar equal notes in a row join into one. The line copies the melody's rhythm, a note for a note.

## The counter-melody (R-821)

A line with a rhythm of its own that fills the gaps in the melody, written by a free-counterpoint beam search (`composer/src/counterpoint/counter_melody.c`); the species writer of [counterpoint.md](counterpoint.md) is unchanged. The rhythm, for each section that is not material: in the last bar one note to the end; a beat where the melody has two or more onsets, or one off the beat, gets one note; any other beat gets a note on each half (each third of a compound beat). The pitches, by a search that keeps the 64 cheapest paths: a rest costs 4; a pitch is in the key's material, in the register (below 50 to 72, above 64 to 86), on its side of the melody and above the bass sounding then; on a beat a chord tone making a third or sixth with the melody (a fifth costs 1 more, an octave 2 more, anything else is refused); off the beat a chord tone, or a non-chord tone approached and left by step (1 more); a second or seventh with the melody costs 1 more; leaps cost 2 for none, 0 for 1 to 2 semitones, 0.5 for 3 to 4, 1.5 for 5 to 7, 3 for 8 to 12 and larger ones are refused; a leap of 5 or more not answered by a step back costs 1 more; parallel fifths or octaves with the melody or the bass are refused; ties are broken by the seed. A rest is always possible, so the line is always written. Each note is cut at the end of its melody span; the notes are voice 32 and the lines table row is `{32, "counter-melody", "counter-melody"}`.

## Accompaniment layers (R-822)

`layers` replaces the theme's single accompaniment in its output (the compose run and the critic keep the accompaniment as composed). In each span of the theme's accompaniment (the inner voice 1 span with an accompaniment constraint, in no material section) voices 1 to 8 are cleared, and then:

- a **chords** layer is written in voices 1 to 8, an **arpeggio** layer in 11 to 18 and a **pad** layer in 21 to 28, each by the accompaniment stage's own build and judge ([accompaniment.md](accompaniment.md)): a target span of the layer's base voice with an accompaniment constraint naming the entry (registers: chords and pad 48 to 67, arpeggio 43 to 72), up to 12 draws, the first the judge does not refuse; when none is, the layer rests in that span and the report counts it in `empty`;
- a **bass** layer figures the bass lane: over each bass span inside the accompaniment span the entry's steps for the meter (a step for each beat or eighth of the bar) replace its notes: `bass` and `root` at octave 0 give the bass note itself, `chord` too, `bass_octave` an octave up, any other role the chord member nearest above the bass note; a pitch above 60 (or above the bass note when that is higher), or not below the melody then, becomes the bass note, which always stands. The first beat of a chord keeps its bass note.

The lines table names each voice written: chords `{1.., "chords", <entry name>}`, arpeggio `{11.., "accompaniment", <entry name>}`, pad `{21.., "pad", <entry name>}`, the figured bass stays the bass line; from the second voice a layer's name ends with its number. The layers are written first, so the harmony line and the counter-melody are written against the figured bass. The report has `layers`: `[{"id", "layer", "spans", "empty"}]`. `michelle.pattern.arpeggio-eight` does not take 6/8; use `michelle.pattern.compound-oom-pah` there.

## The drums (R-823)

`drums` writes a K11 drum groove (`knowledge/pattern/omt.json`: `omt.pattern.rock-beat`, `four-on-the-floor`, `half-time`, `double-time`, `dembow`, `triple-backbeat`, `compound-rock-beat`) over each section that is not material: each bar gets the groove's rows, and the section's last bar the fill rows when the groove has them. Each `x` is a note of its drum's General MIDI key at the start of its grid unit, one unit long; every hit has the one velocity (accents and dynamics are Later). Each drum is an inner voice over the section (owned by the section node), numbered from 41 in key order of the drums of the entry (rows and fill): the rock beat is kick 41, snare 42, floor tom 43, closed hat 44, high tom 45. The lines table has `{41.., "drums", <drum name>}` for each. With no arrangement the drums are written as a part `drums` (the kit, on MIDI channel 10) beside the piano ([arrangement.md](arrangement.md)); with an ensemble the slot that lists `drums` plays them. The report has `"drums": {"groove", "bars", "notes"}`.

## Lines in pieces (R-840)

A piece request takes the same `lines` member ([piece-request.md](piece-request.md)); the response's `lines` is the loop version's report. The lines are written after the version is composed and before it is performed:

- **Key runs.** The chords of a section are read for each run of harmony spans in one key, so a connecting phrase that changes key has its harmony line, counter-melody and layers written in the key of each half. The seam and the material after it are left as they are: no line is written in them.
- **The ending.** The ending version is built from the loop as it was before its lines were written, composed, and given the lines again, so its intro and body lines are the loop's and its closing section has its own.
- **Sizes and compound forms.** A form with sizes writes the lines on the version; a compound form writes them on each part with the part's own seed, and the plan the performance makes carries the parts' lines table.
- **Regenerate.** Regenerating a section of a loop with lines strips the section's line voices and the drums of the whole loop, composes the section, writes the drums over the loop and the other lines over the section. The other sections' lines are unchanged. A loop whose lines have `layers` is refused (`/request/lines/layers`): "layers replace the accompaniment, so a section with layers cannot be written again: compose the piece again, or take the layers out first". The response of a regenerate has no `lines` report.
- **Variations.** A request with lines is refused (`/request/lines`): variations of a section are made without lines.

## The report

The response has `lines`, one entry for each theme: `{"harmony": {"notes", "thirds", "sixths", "held", "chord", "rests"}}`, the melody notes and how many were answered by a third, a sixth, a held note, a chord tone, or not at all. On the knight theme at seed 1 with the defaults it is 46 notes, 22 thirds, 16 sixths and 8 rests. The counter-melody adds `"counter_melody": {"onsets", "notes", "rests"}` (on the knight at seed 1: 40 onsets, 32 notes, 8 rests).

## Example

```json
{"schema": "ursatz-theme-request", "schema_version": 2, "into": "sentence", "key": "C", "material": "major", "meter": "4/4",
 "bars": 8, "cadence": "PAC", "seed": 1, "motives": [{"id": "A", "form": "full", "degrees": "1:e 3:e 5:e 3:e 1:q 5:q"}],
 "slots": {"basic": "A"}, "lines": {"harmony": {"side": "below", "prefer": "thirds", "break": ["cadence"]}}}
```

## Measured

The prototype (`phases/P74-measure/lines_proto.py`, four theme cases at seeds 1 to 10): the share of melody notes answered by a third or sixth below was at least 0.57 and 0.76 to 0.89 on average for each case; above, at least 0.62 and 0.77 to 0.99; parallels with the bass 0. The counter-melody was written on 40 of 40 themes each side; the share of onsets that rest was at most 0.40 below (0.08 to 0.32 on average) and 0.09 above (0.01 to 0.05). The sweep `test_lines_sweep` pins the floors.
