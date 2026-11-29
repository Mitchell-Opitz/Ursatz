# Extracting an accompaniment pattern

`analyzer_extract_pattern` (R-793, P73 B6) reads a figure out of a passage and returns it as a K11 accompaniment entry, `user.pattern.<name>`, that the Composer writes under a theme ([accompaniment.md](../../composer/docs/accompaniment.md#patterns-as-knowledge)). Back to the [docs index](README.md).

```c
AnalyzerExtractOptions options = {.part = 0, .staff = 1, .first_bar = 2, .last_bar = 5, .name = "field-left-hand", .layer = NULL};
char *entry_json = NULL;
UrsatzStatus status = analyzer_extract_pattern("field-1.musicxml", &options, knowledge, &entry_json, &error);
/* the caller frees entry_json */
```

`part` is the stream of the score (a MIDI track and channel, a MusicXML part, from 0); `staff` is the MusicXML staff number of the notes to read (1 and up as the file numbers them), -1 for every staff; the bars count from 1 and are the file's measure numbers. `name` is lowercase letters, digits and hyphens; `layer` is `bass`, `chords`, `arpeggio` or `pad`, or NULL to guess it.

## The algorithm

1. The file is imported and analyzed; the chords come from the Analyzer's reading (`reading_chord_at`, each `ChordReading` with its members by role).
2. The notes are those of the stream (and staff) whose onset is in the bars. The grid is an eighth when any onset is off the beat or the meter is compound, else the beat. A 12/8 bar is read as two 6/8 halves; rows are written for 2/4, 3/4, 4/4 and 6/8, and a bar of another meter is refused.
3. Each unit of each bar: no onset is `rest`; two or more are `chord`; one is `{"role": r, "octave": k}`, where `r` is the role of the note's pitch class in the chord sounding (`root`, `third`, `fifth`, `seventh`, or `color` for a ninth, an added or a suspended tone; a note off the chord takes the role of the nearest chord tone) and `k` (0 to 2) counts the octaves above the first pitch of that class at or above the figure's lowest note.
4. The steps are the shortest period `p` (a divisor of the bar's units, at most 16) with which at least 3 of 4 units equal the majority of their position over all the bars; with none, the first bar. `steps` and the `by_meter` row of the file's meter hold the same list.
5. The layer is the one given, else `bass` when the mean pitch is under 55, `arpeggio` on an eighth grid, else `chords`. `compound` is true when the meter is.
6. The entry has the id, `kind` `pattern`, `subtype` `accompaniment`, a citation (`michelle`, chapter *Extracted patterns*, the file name, the bars, part and staff) and is loaded with the knowledge loader before it is returned.

## Limits

One stream and one figure: a texture of several parts is not one entry, and a figure that changes inside the bars is read by its majority. A sustained note is a rest on the units it covers (only onsets count). A role names a chord member, so the entry sounds as the passage did over chords the Composer writes, whatever their key.
