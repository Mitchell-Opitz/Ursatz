# GUI API

The public Analyzer entries the GUI calls: import with tempo, playback timing and score export. Back to the [docs index](README.md).

What the GUI asks the library for today, as public Analyzer headers (R-218): import with tempo, playback timing and
score export. Each gives the output the GUI's own code gave at its pin (`src/service/analysis_service.c`). Storage of pieces, titles and composers stays a GUI edge.

## Import with tempo

No new entry. `analyzer_import_file` (`<ursatz_analyzer/analyzer_api.h>`, the library's `imported_score_import_file` underneath) fills `ImportedScore.tempo_map` from
the one library parse of a MIDI file: its set-tempo events, or one defaulted region when it has none. A MusicXML import
has no tempo map; its tempo is in `ImportedSource` (`tempo_declared`, `initial_quarters_per_minute`, `tempo_markings`).

## Playback timing

`<ursatz_analyzer/analyzer_api.h>`

```c
ImportedScore notes;
AnalyzerPlayback playback;
char *json = NULL;
if (analyzer_import_file(path, IMPORTED_FORMAT_AUTO, &notes, NULL, 0) == URSATZ_OK &&
    analyzer_playback_build(&notes, &playback) == URSATZ_OK) {
    if (analyzer_playback_to_json(&playback, &notes, &json) == URSATZ_OK) {
        /* send json, then free(json) */
    }
    analyzer_playback_destroy(&playback);
}
imported_score_destroy(&notes);
```

| Field | Meaning |
| --- | --- |
| `tempo_source` | `"file"` (the MIDI file's set-tempo events), `"score"` (a MusicXML tempo and metronome marks), `"default"` (none given: 120 from 0). |
| `tempo` | `AnalyzerTempoRegion` list, in time order, the first at 0. `quarters_per_minute` is rounded to thousandths. |
| `notes` | One `AnalyzerPlaybackNote` per imported note: `index`, `onset` and `length` in whole notes (a note of a MIDI file held by the sustain pedal, controller 64, has the length of its sound: it lasts until the pedal lifts, R-836), `midi` clamped to 0 to 127, `part`, and `velocity` (R-798): the note-on velocity of a MIDI import, written in the JSON only when it is not 64 (a MusicXML import has none and every note is 64). |
| `end` | The latest onset plus the written length (the pedal does not move it). |

A MusicXML metronome mark at the position of an earlier region replaces it. When a notation reading with a value scale
was applied (`imported_reading_apply`), every region's tempo is multiplied by the scale (a scale of 2 doubles it) so the
piece sounds as fast as before; a MIDI file's region positions are scaled too, a score's marks were scaled with its
notes.

The JSON is `{"ok":true,"tempo_source":s,"tempo":[{"at":[n,d],"qpm":q}],"parts":[{"index":i,"name":s,"program":n,"percussion":true}],
"end":[n,d],"notes":[{"i":i,"on":[n,d],"len":[n,d],"pitch":m,"part":p}]}`. `parts` lists the parts that have a note; the
name is the MusicXML part name, empty for a MIDI file. `program` is the General MIDI program the import read (0 when
unknown); `percussion` is there, true, for a MIDI part on the percussion channel (its program is 0).

| `UrsatzStatus` | Meaning |
| --- | --- |
| `URSATZ_ERR_REQUEST` | A NULL argument, or a MIDI import with no tempo map. |
| `URSATZ_ERR_INTERNAL` | A tempo region the library cannot read, or a time that does not fit. |
| `URSATZ_ERR_ALLOC` | Out of memory. |

## Score export

`<ursatz_analyzer/analyzer_api.h>`: `analyzer_score_export_musicxml(&notes, &metadata, &xml, &error)` writes the imported notes as MusicXML
3.1 (free with `free()`): parts with their General MIDI programs, staves, the source's own meter, key signatures in
part 0, times quantized to notated values. Tempo markings and dynamics are not written. The title and the composer are not in an
import: the caller gives them in `AnalyzerScoreMetadata {title, composer}` (NULL, or an empty member, writes nothing) and the score
carries them in its own `<work>` and `<identification>`. `URSATZ_ERR_INTERNAL` when the library cannot write the score.

### Note ids and defaulted meter

`analyzer_score_note_xml_ids(&notes, &ids, &count)` gives the base `xml:id` of each note in `ImportedScore` order, as
the Ursatz library formats it (`musicxml_export_note_xml_id`, cut to 63 characters as the export cuts it). Free with
`analyzer_score_note_xml_ids_destroy(ids, count)`. A tied note's segments carry the base id plus a fragment suffix
(`_a` to `_z`, then `_26` and on), so a caller matches a note as the base id or the base id and a suffix. The id rule
lives in the library; the GUI keeps no copy of it.

`analyzer_imported_meter_defaulted(&notes)` is true when the import's meter was not read from the source (a MIDI file
with no time signature); the GUI shows the meter as inferred then.

## Tests

`test_playback` and `test_score_export` compare the five reference pieces (MIDI) and `tests/fixtures/scores/pickup.musicxml`
and `field-5.musicxml` against `tests/snapshots/gui/<stem>.playback.json` and `.musicxml`
(`cmake --build build --target update-goldens` rewrites them). Their `_smoke` runs (Bach 114 and pickup) and valgrind runs are quick.
