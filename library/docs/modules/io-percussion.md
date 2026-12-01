# Percussion parts and multi-part files (R-816)

A performer part can be a percussion part, and a movement with several parts exports to a MIDI file and a MusicXML score that keep the parts apart. Code: `library/theory/knowledge/percussion_map.h`, `library/realization/performer_part.h`, `library/io/midi_renderer.c`, `library/io/movement_export.c`, `library/io/musicxml_score_write.c`.

## The percussion part

`performer_part_set_percussion(part, true)` marks a part (`performer_part_percussion` reads it; a part from `performer_part_create` is not). The notes of a percussion part carry a General MIDI percussion key (35 to 81) as their `midi` number; the spelling is not used. The realization JSON writes `"percussion": true` after `program` only for such a part and reads its absence as false; the format version stays 1 and `realization.v1.schema.json` lists the member.

## The key table

`percussion_map_key(key)` gives, for each of the 47 General MIDI Level 1 percussion keys, its General MIDI name ("Acoustic Bass Drum" at 35 to "Open Triangle" at 81), the K11 drum name of R-823 (`kick` 36, `side-stick` 37, `snare` 38, `clap` 39, `floor-tom` 41, `closed-hat` 42, `pedal-hat` 44, `low-tom` 45, `open-hat` 46, `mid-tom` 47, `crash` 49, `high-tom` 50, `ride` 51, `ride-bell` 53, `tambourine` 54, `cowbell` 56; NULL for the other keys) and where a percussion staff writes it: a display step and octave and a MusicXML notehead. The kick sits on F4, the snare on C5, the closed hat on G5 with an `x` head, the open hat on G5 `circle-x`, the ride bell on F5 `diamond`, the cowbell on E5 `triangle`; a key the table does not place is C5 `normal`. `percussion_map_drum(name)` is the lookup by drum name. Source: General MIDI System Level 1, percussion key map. Keys outside 35 to 81 are NULL, and the MusicXML writer refuses a percussion note outside them.

## MIDI

`MidiRenderPart.percussion` and `MidiRenderOptions.channel_per_part` (`library/io/midi_renderer.h`):

- A percussion part plays on channel index 9 in either mode, under one program change `C9 <program>` at tick 0 after the track name. It has no sustain pedal and no rank, so it does not count against the 15 other channels.
- Without `channel_per_part` and without a percussion part every byte is as before: one channel for each voice, ranked by first sound, channel 9 skipped.
- With `channel_per_part` each part that is not percussion plays on one channel, ranked by the part's first sounding note and numbered the same way (index 9 skipped), under one program change. More than 15 such parts is `MIDI_RENDER_ERR_TOO_MANY_VOICES`. Voice groups may number up to `MIDI_RENDER_MAX_VOICE_GROUPS` (64).
- Notes of one channel and one pitch that overlap (two voices of a part striking one key, the drums included) are joined into one note from the first onset to the last end. A note that starts where another ends is its own note.

`movement_export_midi` sets `channel_per_part` when the movement has more than one part, so a one-part movement writes the same bytes as before. Each part is one track, named by the part.

## MusicXML

`MusicXmlExportPart.percussion`. For a percussion part the part list writes, in key order, one `<score-instrument id="<part id>-I<key>">` named by the key's General MIDI name for each key the part plays, then one `<midi-instrument id="<part id>-I<key>">` for each, with `<midi-channel>10</midi-channel>`, `<midi-program>` (the program plus 1) and `<midi-unpitched>` (the key plus 1). The first measure writes `<clef><sign>percussion</sign><line>2</line></clef>` and no key signature. Each note is `<unpitched>` with `<display-step>` and `<display-octave>` from the table, an `<instrument id="<part id>-I<key>"/>` before `<voice>` (the order MusicXML gives a note), and a `<notehead>` when the table's head is not `normal`; there is no `<pitch>` and no accidental. A part that is not percussion is written as before.
