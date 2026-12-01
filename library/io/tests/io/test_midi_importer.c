#include "io/midi_importer.h"
#include "io/tests/io/midi_import_split.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ursatz_test.h"
#include "model/core/provenance_reference.h"
#include "model/core/voice_reference.h"
#include "model/identity/entity_id.h"
#include "model/pitch/pitch_identity.h"
#include "model/pitch/pitch_numeric_value.h"
#include "model/pitch/pitch_spelling.h"
#include "model/pitch/tuning_system.h"
#include "model/time/duration.h"
#include "model/time/musical_time.h"
#include "model/time/temporal_anchor.h"

/*
 * MIDIImporter end-to-end tests: hand-constructed SMF type 0 fixtures
 * exercise a sequence of notes and a simultaneous chord, checking the
 * produced NoteEvent's pitch, timing, duration, and Provenance. A
 * separate test confirms clean, defined failure on a truncated file.
 */

/* Same token bytes. */
static bool same_pitch_identity(const PitchIdentity *a, const PitchIdentity *b) {
    size_t a_size = 0;
    size_t b_size = 0;
    const void *a_token = pitch_identity_token(a, &a_size);
    const void *b_token = pitch_identity_token(b, &b_size);
    return a_size == b_size && memcmp(a_token, b_token, a_size) == 0;
}

static PitchIdentity *make_expected_pitch(uint8_t midi_note) {
    EntityID *tuning_id = NULL;
    entity_id_create("midi-note-number", &tuning_id);
    TuningSystem *tuning_system = NULL;
    tuning_system_create(tuning_id, "MIDI note number", &tuning_system);

    PitchNumericValue *numeric = NULL;
    pitch_numeric_value_create(tuning_system, midi_note, 1, &numeric);

    PitchIdentity *identity = NULL;
    pitch_numeric_value_to_identity(numeric, &identity);

    pitch_numeric_value_destroy(numeric);
    tuning_system_destroy(tuning_system);
    return identity;
}

static void assert_position(const NoteEvent *note, long numerator, unsigned long denominator) {
    const TemporalAnchor *anchor = note_event_temporal_anchor(note);
    const MusicalTime *position = temporal_anchor_position(anchor);
    MusicalTime expected;
    assert(musical_time_make(numerator, (long long)denominator, &expected) == MUSICAL_TIME_OK);
    assert(musical_time_same(*position, expected));
}

static void assert_duration(const NoteEvent *note, long numerator, unsigned long denominator) {
    const Duration *duration = note_event_duration(note);
    Duration expected;
    assert(duration_make(numerator, (long long)denominator, &expected) == DURATION_OK);
    assert(duration_same(*duration, expected));
}

static void assert_pitch(const NoteEvent *note, uint8_t midi_note) {
    PitchIdentity *expected = make_expected_pitch(midi_note);
    assert(same_pitch_identity(note_event_pitch(note), expected));
    pitch_identity_destroy(expected);
}

static void assert_spelling(const NoteEvent *note, PitchLetter letter, int accidental, int octave) {
    const PitchSpelling *spelling = note_event_optional_pitch_spelling(note);
    assert(spelling != NULL);
    assert(pitch_spelling_letter(spelling) == letter);
    assert(pitch_spelling_accidental(spelling) == accidental);
    assert(pitch_spelling_octave(spelling) == octave);
}

static void test_spells_chromatic_scale_sharps_only(void) {
    /* PPQN 4: MIDI notes 60..72 (C4 through C5), one tick each, back to
       back -- covers every pitch class plus the octave boundary. */
    unsigned char track[13 * 8 + 4];
    size_t pos = 0;
    for (int note = 60; note <= 72; note++) {
        unsigned char on[4] = {0x00, 0x90, (unsigned char)note, 0x64};
        unsigned char off[4] = {0x01, 0x80, (unsigned char)note, 0x40};
        memcpy(track + pos, on, 4);
        pos += 4;
        memcpy(track + pos, off, 4);
        pos += 4;
    }
    unsigned char eot[4] = {0x00, 0xFF, 0x2F, 0x00};
    memcpy(track + pos, eot, 4);
    pos += 4;
    assert(pos == sizeof(track));

    unsigned char buf[256];
    size_t size = test_smf_type0(buf, 4, track, pos);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);
    assert(r == MIDI_IMPORT_OK);
    assert(count == 13);

    assert_spelling(events[0], PITCH_LETTER_C, 0, 4);  /* 60: C4 */
    assert_spelling(events[1], PITCH_LETTER_C, 1, 4);  /* 61: C#4 */
    assert_spelling(events[2], PITCH_LETTER_D, 0, 4);  /* 62: D4 */
    assert_spelling(events[3], PITCH_LETTER_D, 1, 4);  /* 63: D#4 */
    assert_spelling(events[4], PITCH_LETTER_E, 0, 4);  /* 64: E4 */
    assert_spelling(events[5], PITCH_LETTER_F, 0, 4);  /* 65: F4 */
    assert_spelling(events[6], PITCH_LETTER_F, 1, 4);  /* 66: F#4 */
    assert_spelling(events[7], PITCH_LETTER_G, 0, 4);  /* 67: G4 */
    assert_spelling(events[8], PITCH_LETTER_G, 1, 4);  /* 68: G#4 */
    assert_spelling(events[9], PITCH_LETTER_A, 0, 4);  /* 69: A4 */
    assert_spelling(events[10], PITCH_LETTER_A, 1, 4); /* 70: A#4 */
    assert_spelling(events[11], PITCH_LETTER_B, 0, 4); /* 71: B4 */
    assert_spelling(events[12], PITCH_LETTER_C, 0, 5); /* 72: C5 -- octave boundary */

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void assert_provenance(const NoteEvent *note) {
    const ProvenanceReference *provenance = note_event_provenance(note);
    assert(provenance_reference_state(provenance) == PROVENANCE_REFERENCE_PRESENT);
    const EntityID *target = provenance_reference_target_id(provenance);
    assert(strcmp(entity_id_value(target), "midi-importer-v1") == 0);
}

static void test_sequence_of_notes(void) {
    /* PPQN 96: note60 for one beat, then note62 for one beat, back to back. */
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64, /* delta 0,  note-on  60 */
        0x60, 0x80, 0x3C, 0x40, /* delta 96, note-off 60 */
        0x00, 0x90, 0x3E, 0x64, /* delta 0,  note-on  62 */
        0x60, 0x80, 0x3E, 0x40, /* delta 96, note-off 62 */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };

    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 96, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);

    assert(r == MIDI_IMPORT_OK);
    assert(count == 2);

    /* denominator = 4 * PPQN = 384 (whole-note fraction, tempo-independent). */
    assert_position(events[0], 0, 384);
    assert_duration(events[0], 96, 384);
    assert_pitch(events[0], 0x3C);
    assert_provenance(events[0]);
    assert(pitch_numeric_value_position_numerator(pitch_values[0]) == 0x3C);
    assert(pitch_numeric_value_position_denominator(pitch_values[0]) == 1);

    assert_position(events[1], 96, 384);
    assert_duration(events[1], 96, 384);
    assert_pitch(events[1], 0x3E);
    assert_provenance(events[1]);
    assert(pitch_numeric_value_position_numerator(pitch_values[1]) == 0x3E);
    assert(pitch_numeric_value_position_denominator(pitch_values[1]) == 1);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_simultaneous_chord(void) {
    /* PPQN 96: three notes on together at tick 0, off together at tick 96. */
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64, /* delta 0, note-on 60 */
        0x00, 0x90, 0x40, 0x64, /* delta 0, note-on 64 */
        0x00, 0x90, 0x43, 0x64, /* delta 0, note-on 67 */
        0x60, 0x80, 0x3C, 0x40, /* delta 96, note-off 60 */
        0x00, 0x80, 0x40, 0x40, /* delta 0, note-off 64 */
        0x00, 0x80, 0x43, 0x40, /* delta 0, note-off 67 */
        0x00, 0xFF, 0x2F, 0x00
    };

    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 96, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);

    assert(r == MIDI_IMPORT_OK);
    assert(count == 3);

    int seen_60 = 0, seen_64 = 0, seen_67 = 0;
    for (size_t i = 0; i < count; i++) {
        assert_position(events[i], 0, 384);
        assert_duration(events[i], 96, 384);
        assert_provenance(events[i]);

        PitchIdentity *p60 = make_expected_pitch(0x3C);
        PitchIdentity *p64 = make_expected_pitch(0x40);
        PitchIdentity *p67 = make_expected_pitch(0x43);
        if (same_pitch_identity(note_event_pitch(events[i]), p60)) {
            seen_60 = 1;
            assert(pitch_numeric_value_position_numerator(pitch_values[i]) == 0x3C);
        } else if (same_pitch_identity(note_event_pitch(events[i]), p64)) {
            seen_64 = 1;
            assert(pitch_numeric_value_position_numerator(pitch_values[i]) == 0x40);
        } else if (same_pitch_identity(note_event_pitch(events[i]), p67)) {
            seen_67 = 1;
            assert(pitch_numeric_value_position_numerator(pitch_values[i]) == 0x43);
        }
        pitch_identity_destroy(p60);
        pitch_identity_destroy(p64);
        pitch_identity_destroy(p67);
    }
    assert(seen_60 && seen_64 && seen_67);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static const char *voice_id_of(const NoteEvent *note) {
    const VoiceReference *voice = note_event_optional_voice(note);
    assert(voice != NULL);
    return entity_id_value(voice_reference_target_id(voice));
}

static const NoteEvent *find_by_pitch(NoteEvent **events, size_t count, uint8_t midi_note) {
    for (size_t i = 0; i < count; i++) {
        PitchIdentity *expected = make_expected_pitch(midi_note);
        bool match = same_pitch_identity(note_event_pitch(events[i]), expected);
        pitch_identity_destroy(expected);
        if (match) {
            return events[i];
        }
    }
    assert(0 && "pitch not found");
    return NULL;
}

static void test_single_track_overlap_gets_interval_graph_colored_voices(void) {
    /* PPQN 96, one track/channel: note 60 [0,192), note 64 [96,288)
       overlaps it (needs a second voice slot), note 67 [200,300) starts
       after 60 has finished but while 64 is still sounding -- must reuse
       60's freed slot rather than opening a third one. */
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64, /* delta 0,   note-on  60 (t=0)   */
        0x60, 0x90, 0x40, 0x64, /* delta 96,  note-on  64 (t=96)  */
        0x60, 0x80, 0x3C, 0x40, /* delta 96,  note-off 60 (t=192) */
        0x08, 0x90, 0x43, 0x64, /* delta 8,   note-on  67 (t=200) */
        0x58, 0x80, 0x40, 0x40, /* delta 88,  note-off 64 (t=288) */
        0x0C, 0x80, 0x43, 0x40, /* delta 12,  note-off 67 (t=300) */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 96, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);
    assert(r == MIDI_IMPORT_OK);
    assert(count == 3);

    const NoteEvent *note60 = find_by_pitch(events, count, 0x3C);
    const NoteEvent *note64 = find_by_pitch(events, count, 0x40);
    const NoteEvent *note67 = find_by_pitch(events, count, 0x43);

    const char *voice60 = voice_id_of(note60);
    const char *voice64 = voice_id_of(note64);
    const char *voice67 = voice_id_of(note67);

    assert(strcmp(voice60, voice64) != 0);
    assert(strcmp(voice60, voice67) == 0);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_multi_channel_import_gets_voices_by_track(void) {
    /* PPQN 96, one track, two channels: note 60 on channel 0 and note 64 on channel 1 overlap. Every import gets voices by track
       (R-386): the channels inside one track share that track's slots, so the two notes get slots 0 and 1 of track 0. */
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64, /* delta 0,  channel 0 note-on  60 */
        0x00, 0x91, 0x40, 0x64, /* delta 0,  channel 1 note-on  64 */
        0x60, 0x80, 0x3C, 0x40, /* delta 96, channel 0 note-off 60 */
        0x00, 0x81, 0x40, 0x40, /* delta 0,  channel 1 note-off 64 */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 96, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);
    assert(r == MIDI_IMPORT_OK);
    assert(count == 2);

    const char *voice_60 = voice_id_of(find_by_pitch(events, count, 0x3C));
    const char *voice_64 = voice_id_of(find_by_pitch(events, count, 0x40));
    assert(strcmp(voice_60, voice_64) != 0);
    assert(strcmp(voice_60, "midi-voice-0-0") == 0 && strcmp(voice_64, "midi-voice-0-1") == 0);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_multi_track_single_channel_gets_per_track_voices(void) {
    /* PPQN 96, type-1, two note-bearing tracks on the same channel --
       a two-staff piano piece with RH (track 0) and LH (track 1). Each
       track's two notes overlap within itself (needs 2 voice slots per
       track), and RH/LH also overlap each other across tracks. Before
       per-track voice assignment this was skipped entirely (single_track
       was false), leaving every note's optional_voice == NULL. */
    unsigned char rh_track[] = {
        0x00, 0x90, 0x48, 0x64, /* delta 0,  RH note-on  72 (t=0)   */
        0x30, 0x90, 0x4C, 0x64, /* delta 48, RH note-on  76 (t=48)  */
        0x30, 0x80, 0x48, 0x40, /* delta 48, RH note-off 72 (t=96)  */
        0x30, 0x80, 0x4C, 0x40, /* delta 48, RH note-off 76 (t=144) */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char lh_track[] = {
        0x00, 0x90, 0x30, 0x64, /* delta 0,  LH note-on  48 (t=0)   */
        0x30, 0x90, 0x34, 0x64, /* delta 48, LH note-on  52 (t=48)  */
        0x30, 0x80, 0x30, 0x40, /* delta 48, LH note-off 48 (t=96)  */
        0x30, 0x80, 0x34, 0x40, /* delta 48, LH note-off 52 (t=144) */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char buf[256];
    const unsigned char *tracks[2] = {rh_track, lh_track};
    const size_t sizes[2] = {sizeof(rh_track), sizeof(lh_track)};
    size_t size = test_smf(buf, 1, 96, tracks, sizes, 2);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, NULL);
    assert(r == MIDI_IMPORT_OK);
    assert(count == 4);

    const NoteEvent *rh72 = find_by_pitch(events, count, 0x48);
    const NoteEvent *rh76 = find_by_pitch(events, count, 0x4C);
    const NoteEvent *lh48 = find_by_pitch(events, count, 0x30);
    const NoteEvent *lh52 = find_by_pitch(events, count, 0x34);

    const char *voice_rh72 = voice_id_of(rh72);
    const char *voice_rh76 = voice_id_of(rh76);
    const char *voice_lh48 = voice_id_of(lh48);
    const char *voice_lh52 = voice_id_of(lh52);

    /* Within each track, the overlap forces two distinct voice slots. */
    assert(strcmp(voice_rh72, voice_rh76) != 0);
    assert(strcmp(voice_lh48, voice_lh52) != 0);

    /* Across tracks, RH and LH never share a voice (even where both
       tracks independently land on local slot 0), since that would
       recreate the overlapping-notes bug this fix addresses. */
    assert(strcmp(voice_rh72, voice_lh48) != 0);
    assert(strcmp(voice_rh72, voice_lh52) != 0);
    assert(strcmp(voice_rh76, voice_lh48) != 0);
    assert(strcmp(voice_rh76, voice_lh52) != 0);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_two_tracks_on_one_channel_each_get_voices_by_track(void) {
    /* PPQN 96, type 1: a conductor track, then track 1 with C4 then D4 on channel 0 and track 2 with a C3 held through both on
       channel 1. Voices are by track (R-386): the notes of track 1 share slot 0 (they do not overlap), the C3 is slot 0 of track 2. */
    unsigned char conductor[] = {0x00, 0xFF, 0x2F, 0x00};
    unsigned char melody[] = {
        0x00, 0x90, 0x3C, 0x64, /* delta 0,   channel 0 note-on  60 */
        0x60, 0x80, 0x3C, 0x40, /* delta 96,  channel 0 note-off 60 */
        0x00, 0x90, 0x3E, 0x64, /* delta 0,   channel 0 note-on  62 */
        0x60, 0x80, 0x3E, 0x40, /* delta 96,  channel 0 note-off 62 */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char bass[] = {
        0x00, 0x91, 0x30, 0x64, /* delta 0,   channel 1 note-on  48 */
        0x81, 0x40, 0x81, 0x30, 0x40, /* delta 192, channel 1 note-off 48 */
        0x00, 0xFF, 0x2F, 0x00  /* end of track */
    };
    unsigned char buf[256];
    const unsigned char *tracks[3] = {conductor, melody, bass};
    const size_t sizes[3] = {sizeof(conductor), sizeof(melody), sizeof(bass)};
    size_t pos = test_smf(buf, 1, 96, tracks, sizes, 3);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    assert(test_midi_import_parts(buf, pos, &events, &pitch_values, &count, NULL, NULL) == MIDI_IMPORT_OK);
    assert(count == 3);
    assert(strcmp(voice_id_of(find_by_pitch(events, count, 0x3C)), "midi-voice-1-0") == 0);
    assert(strcmp(voice_id_of(find_by_pitch(events, count, 0x3E)), "midi-voice-1-0") == 0);
    assert(strcmp(voice_id_of(find_by_pitch(events, count, 0x30)), "midi-voice-2-0") == 0);

    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_rejects_truncated_file(void) {
    unsigned char buf[8];
    memcpy(buf, "MThd", 4);
    /* claims length 6 but buffer ends here -- truncated. */
    unsigned char len[4] = {0, 0, 0, 6};
    memcpy(buf + 4, len, 4);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(buf, sizeof(buf), &events, &pitch_values, &count, NULL, NULL);

    assert(r == MIDI_IMPORT_ERR_TRUNCATED);
    assert(events == NULL);
    assert(pitch_values == NULL);
}

static void test_rejects_null_buffer(void) {
    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiImportResult r = test_midi_import_parts(NULL, 0, &events, &pitch_values, &count, NULL, NULL);
    assert(r == MIDI_IMPORT_ERR_NULL_BUFFER);
}

/* --- meter (midi_importer_import_complete) --- */

static const unsigned char TS_6_8[] = {0x00, 0xFF, 0x58, 0x04, 0x06, 0x03, 0x18, 0x08};
static const unsigned char TS_3_4[] = {0x00, 0xFF, 0x58, 0x04, 0x03, 0x02, 0x18, 0x08};

static void free_import(NoteEvent **events, PitchNumericValue **pitch_values, size_t count) {
    for (size_t i = 0; i < count; i++) {
        note_event_destroy(events[i]);
        pitch_numeric_value_destroy(pitch_values[i]);
    }
    free(events);
    free(pitch_values);
}

static void test_import_with_meter_defaults_to_four_four_without_a_time_signature(void) {
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64, /* note-on at tick 0 */
        0x83, 0x60, 0x80, 0x3C, 0x40 /* delta 480: note-off at tick 480 */
    };
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiMeterImport meter = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, &meter, NULL) == MIDI_IMPORT_OK);
    assert(count == 1);
    assert(meter_map_is_defaulted(meter.meter_map));
    assert(meter_map_region_count(meter.meter_map) == 1);
    const MeterMapRegion *region = meter_map_region(meter.meter_map, 0);
    assert(time_signature_top_number(meter_map_region_time_signature(region)) == 4);
    assert(time_signature_bottom_number(meter_map_region_time_signature(region)) == 4);
    assert(meter.conflict_count == 0);

    MusicalTime quarter;
    assert(musical_time_make(1, 4, &quarter) == MUSICAL_TIME_OK);
    assert(musical_time_same(meter.end_time, quarter));

    midi_meter_import_destroy(&meter);
    free_import(events, pitch_values, count);
}

static void test_import_reads_time_signature(void) {
    unsigned char track[sizeof(TS_6_8) + 4 + 5 + 4];
    size_t n = 0;
    memcpy(track + n, TS_6_8, sizeof(TS_6_8));
    n += sizeof(TS_6_8);
    const unsigned char notes[] = {0x00, 0x90, 0x3C, 0x64, 0x81, 0x70, 0x80, 0x3C, 0x40}; /* off at tick 240 */
    memcpy(track + n, notes, sizeof(notes));
    n += sizeof(notes);
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, n);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiMeterImport meter = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, &meter, NULL) == MIDI_IMPORT_OK);
    assert(count == 1);
    assert(note_event_duration(events[0]) != NULL);

    assert(!meter_map_is_defaulted(meter.meter_map));
    const MeterMapRegion *region = meter_map_region(meter.meter_map, 0);
    assert(time_signature_top_number(meter_map_region_time_signature(region)) == 6);
    assert(time_signature_bottom_number(meter_map_region_time_signature(region)) == 8);
    assert(!meter_map_region_is_defaulted(region));

    midi_meter_import_destroy(&meter);
    free_import(events, pitch_values, count);
}

static void test_import_with_meter_reports_conflicting_time_signatures(void) {
    unsigned char track[sizeof(TS_6_8) + sizeof(TS_3_4)];
    memcpy(track, TS_6_8, sizeof(TS_6_8));
    memcpy(track + sizeof(TS_6_8), TS_3_4, sizeof(TS_3_4));
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiMeterImport meter = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, &meter, NULL) == MIDI_IMPORT_OK);
    assert(count == 0);
    assert(meter.conflict_count == 1 && meter.conflict_ticks[0] == 0);
    const MeterMapRegion *region = meter_map_region(meter.meter_map, 0);
    assert(time_signature_top_number(meter_map_region_time_signature(region)) == 3); /* last wins */

    midi_meter_import_destroy(&meter);
    free(events);
    free(pitch_values);
}

static void test_import_with_meter_rejects_bad_input_without_writing_outputs(void) {
    unsigned char buf[8] = {'M', 'T', 'h', 'd', 0, 0, 0, 6};
    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 7;
    MidiMeterImport meter = {0};
    assert(test_midi_import_parts(buf, sizeof(buf), &events, &pitch_values, &count, &meter, NULL) ==
           MIDI_IMPORT_ERR_TRUNCATED);
    assert(events == NULL && pitch_values == NULL && count == 7 && meter.meter_map == NULL);
    midi_meter_import_destroy(NULL);
}

/* --- tempo (midi_importer_import_complete) --- */

static const unsigned char TEMPO_500000[] = {0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20};
static const unsigned char TEMPO_1000000[] = {0x00, 0xFF, 0x51, 0x03, 0x0F, 0x42, 0x40};

static unsigned long first_region_tempo(const MidiTempoImport *tempo) {
    return tempo_map_region_microseconds_per_quarter(tempo_map_region(tempo->tempo_map, 0));
}

static void test_import_with_tempo_defaults_without_a_set_tempo(void) {
    unsigned char track[] = {0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x40};
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, &tempo) == MIDI_IMPORT_OK);
    assert(count == 1);
    assert(tempo_map_is_defaulted(tempo.tempo_map));
    assert(tempo_map_region_count(tempo.tempo_map) == 1);
    assert(first_region_tempo(&tempo) == 500000);
    assert(tempo.conflict_count == 0);

    midi_tempo_import_destroy(&tempo);
    free_import(events, pitch_values, count);
}

static void test_import_with_tempo_reads_tempo_at_tick_zero_over_the_default(void) {
    unsigned char track[sizeof(TEMPO_1000000) + 9];
    memcpy(track, TEMPO_1000000, sizeof(TEMPO_1000000));
    const unsigned char notes[] = {0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x40};
    memcpy(track + sizeof(TEMPO_1000000), notes, sizeof(notes));
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, &tempo) == MIDI_IMPORT_OK);
    assert(!tempo_map_is_defaulted(tempo.tempo_map));
    assert(tempo_map_region_count(tempo.tempo_map) == 1);
    assert(first_region_tempo(&tempo) == 1000000);

    midi_tempo_import_destroy(&tempo);
    free_import(events, pitch_values, count);
}

static void test_import_with_tempo_late_first_tempo_keeps_a_defaulted_start(void) {
    /* A tempo event at tick 480 (a quarter note): the default covers [0, 1/4). */
    unsigned char track[] = {0x83, 0x60, 0xFF, 0x51, 0x03, 0x0F, 0x42, 0x40};
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, &tempo) == MIDI_IMPORT_OK);
    assert(tempo_map_region_count(tempo.tempo_map) == 2);
    assert(tempo_map_region_is_defaulted(tempo_map_region(tempo.tempo_map, 0)));
    assert(first_region_tempo(&tempo) == 500000);
    assert(tempo_map_region_microseconds_per_quarter(tempo_map_region(tempo.tempo_map, 1)) == 1000000);
    assert(!tempo_map_is_defaulted(tempo.tempo_map));

    midi_tempo_import_destroy(&tempo);
    free(events);
    free(pitch_values);
}

static void test_import_tempo_leaves_note_times_unchanged(void) {
    unsigned char track[sizeof(TEMPO_1000000) + 18];
    size_t n = 0;
    memcpy(track + n, TEMPO_1000000, sizeof(TEMPO_1000000));
    n += sizeof(TEMPO_1000000);
    const unsigned char notes[] = {0x00, 0x90, 0x3C, 0x64, 0x81, 0x70, 0x80, 0x3C, 0x40,
                                   0x00, 0x90, 0x40, 0x64, 0x83, 0x60, 0x80, 0x40, 0x40};
    memcpy(track + n, notes, sizeof(notes));
    n += sizeof(notes);
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, n);

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, &tempo) == MIDI_IMPORT_OK);
    assert(count == 2);

    /* The note's own times are whole-note fractions of ticks, whatever the tempo says. */
    assert_position(events[1], 240, 1920);
    assert_duration(events[1], 480, 1920);

    midi_tempo_import_destroy(&tempo);
    free_import(events, pitch_values, count);
}

static void test_import_with_tempo_reports_conflicting_tempos(void) {
    unsigned char track[sizeof(TEMPO_500000) + sizeof(TEMPO_1000000)];
    memcpy(track, TEMPO_500000, sizeof(TEMPO_500000));
    memcpy(track + sizeof(TEMPO_500000), TEMPO_1000000, sizeof(TEMPO_1000000));
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));

    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 0;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, size, &events, &pitch_values, &count, NULL, &tempo) == MIDI_IMPORT_OK);
    assert(tempo.conflict_count == 1 && tempo.conflict_ticks[0] == 0);
    assert(first_region_tempo(&tempo) == 1000000); /* last wins */

    midi_tempo_import_destroy(&tempo);
    free(events);
    free(pitch_values);
}

static void test_import_with_tempo_rejects_bad_input_without_writing_outputs(void) {
    unsigned char buf[8] = {'M', 'T', 'h', 'd', 0, 0, 0, 6};
    NoteEvent **events = NULL;
    PitchNumericValue **pitch_values = NULL;
    size_t count = 7;
    MidiTempoImport tempo = {0};
    assert(test_midi_import_parts(buf, sizeof(buf), &events, &pitch_values, &count, NULL, &tempo) ==
           MIDI_IMPORT_ERR_TRUNCATED);
    assert(events == NULL && pitch_values == NULL && count == 7 && tempo.tempo_map == NULL);
    midi_tempo_import_destroy(NULL);
}

/* --- the sustain pedal (R-836) --- */

/* The tick a note of the import stops sounding at division 480 (time is ticks / 1920 of a whole note); -1 when it is not a whole number of ticks. */
static long sounding_ticks(const MidiImport *import, size_t index) {
    MusicalTime time = import->note_sounding[index];
    long long ticks = time.value.num * 1920 / time.value.den;
    return ticks * time.value.den == time.value.num * 1920 ? (long)ticks : -1;
}

/*
 * C4 on channel 0 from tick 0 to 480 with the pedal down at tick 240 and up at tick 960 sounds to 960; D4 on channel 1 (no pedal events there)
 * from 100 to 400 sounds to its end; E4 on channel 0 from 1000 to 1200, after the release, keeps its end. A file with no controller 64 has no
 * note_sounding. A pedal never lifted holds every note to the end of the last note.
 */
static void test_import_gives_the_sounding_end_under_the_pedal(void) {
    unsigned char track[] = {
        0x00, 0x90, 0x3C, 0x64,       /* tick 0: C4 on, channel 0 */
        0x64, 0x91, 0x3E, 0x64,       /* tick 100: D4 on, channel 1 */
        0x81, 0x0C, 0xB0, 0x40, 0x7F, /* tick 240: pedal down, channel 0 */
        0x81, 0x20, 0x81, 0x3E, 0x40, /* tick 400: D4 off */
        0x50, 0x80, 0x3C, 0x40,       /* tick 480: C4 off */
        0x83, 0x60, 0xB0, 0x40, 0x00, /* tick 960: pedal up */
        0x28, 0x90, 0x40, 0x64,       /* tick 1000: E4 on, channel 0 */
        0x81, 0x48, 0x80, 0x40, 0x40  /* tick 1200: E4 off */
    };
    unsigned char buf[128];
    size_t size = test_smf_type0(buf, 480, track, sizeof(track));
    MidiImport import;
    assert(midi_importer_import_complete(buf, size, &import) == MIDI_IMPORT_OK);
    assert(import.count == 3 && import.note_sounding != NULL);
    assert(import.note_channels[0] == 0 && import.note_channels[1] == 1 && import.note_channels[2] == 0);
    assert(sounding_ticks(&import, 0) == 960);  /* held by the pedal to its release */
    assert(sounding_ticks(&import, 1) == 400);  /* another channel: its own end */
    assert(sounding_ticks(&import, 2) == 1200); /* after the release: its own end */
    midi_import_destroy(&import);
    assert(import.note_sounding == NULL);

    /* no controller 64: no note_sounding */
    unsigned char plain[] = {0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x40};
    size = test_smf_type0(buf, 480, plain, sizeof(plain));
    assert(midi_importer_import_complete(buf, size, &import) == MIDI_IMPORT_OK);
    assert(import.count == 1 && import.note_sounding == NULL);
    midi_import_destroy(&import);

    /* a pedal that is never lifted holds a note to the end of the last note, here tick 700 */
    unsigned char held[] = {
        0x00, 0x90, 0x3C, 0x64,       /* tick 0: C4 on */
        0x64, 0xB0, 0x40, 0x7F,       /* tick 100: pedal down */
        0x82, 0x7C, 0x80, 0x3C, 0x40, /* tick 480: C4 off */
        0x78, 0x90, 0x40, 0x64,       /* tick 600: E4 on */
        0x64, 0x80, 0x40, 0x40        /* tick 700: E4 off */
    };
    size = test_smf_type0(buf, 480, held, sizeof(held));
    assert(midi_importer_import_complete(buf, size, &import) == MIDI_IMPORT_OK);
    assert(import.count == 2 && import.note_sounding != NULL);
    assert(sounding_ticks(&import, 0) == 700 && sounding_ticks(&import, 1) == 700);
    midi_import_destroy(&import);
}

int main(void) {
    test_import_gives_the_sounding_end_under_the_pedal();
    test_sequence_of_notes();
    test_simultaneous_chord();
    test_spells_chromatic_scale_sharps_only();
    test_single_track_overlap_gets_interval_graph_colored_voices();
    test_multi_track_single_channel_gets_per_track_voices();
    test_multi_channel_import_gets_voices_by_track();
    test_two_tracks_on_one_channel_each_get_voices_by_track();
    test_rejects_truncated_file();
    test_rejects_null_buffer();
    test_import_with_meter_defaults_to_four_four_without_a_time_signature();
    test_import_reads_time_signature();
    test_import_with_meter_reports_conflicting_time_signatures();
    test_import_with_meter_rejects_bad_input_without_writing_outputs();
    test_import_with_tempo_defaults_without_a_set_tempo();
    test_import_with_tempo_reads_tempo_at_tick_zero_over_the_default();
    test_import_with_tempo_late_first_tempo_keeps_a_defaulted_start();
    test_import_tempo_leaves_note_times_unchanged();
    test_import_with_tempo_reports_conflicting_tempos();
    test_import_with_tempo_rejects_bad_input_without_writing_outputs();
    printf("test_midi_importer: ok\n");
    return 0;
}
