#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_analyzer_internal/input_pipeline.h>
#include <ursatz_analyzer/analyzer_api.h>
#include <io/imported_score.h>

#include "test_support.h"
#include "ursatz_test.h"

/*
 * The playback timing of an import (playback.h): the tempo regions and notes the GUI asked the library for.
 *   - the five reference pieces (MIDI) and tests/fixtures/scores/pickup.musicxml, field-5.musicxml (score tempo) give the
 *     JSON of tests/snapshots/gui/<stem>.playback.json byte for byte; with
 *     URSATZ_UPDATE_GOLDENS=1 the files are rewritten (and the run exits 2),
 *   - the numbers behind the JSON hold: tempo from 0 in time order, MIDI numbers 0 to 127, the end the latest note end,
 *   - each part holds the program the import read, and a channel 10 part is marked percussion (R-825),
 *   - a value scale of 2 multiplies the tempo regions by 2 (and a MIDI file's region positions), as the GUI did,
 *   - the argument errors.
 *
 *   test_playback          the six files and the cases
 *   test_playback smoke    Bach 114, pickup and the cases (the valgrind run)
 */

static const struct {
    const char *dir; /* "midi" or "musicxml" */
    const char *file;
    const char *stem;
    bool smoke;
} FILES[] = {
    {"midi", "Bach 114.mid", "bach-114", true},          {"midi", "Mozart 545.mid", "mozart-545", false},
    {"midi", "Clementi 36.mid", "clementi-36", false},   {"midi", "Field 1.mid", "field-1", false},
    {"midi", "Field 5.mid", "field-5", false},           {"musicxml", "pickup.musicxml", "pickup", true},
    {"musicxml", "field-5.musicxml", "field-5-musicxml", false},
};

static void file_path(size_t i, char *path, size_t size) {
    if (strcmp(FILES[i].dir, "midi") == 0) {
        snprintf(path, size, "%s/framework-v1-corpus/%s", URSATZ_FIXTURES_DIR, FILES[i].file);
    } else {
        snprintf(path, size, "%s/%s", URSATZ_MUSICXML_DIR, FILES[i].file);
    }
}

static bool import_file(size_t i, ImportedScore *notes) {
    char path[512];
    file_path(i, path, sizeof(path));
    return imported_score_import_file(path, IMPORTED_FORMAT_AUTO, notes, NULL) == IMPORTED_SCORE_OK;
}

static void check_snapshot(size_t i, const char *json, bool update) {
    char path[512];
    snprintf(path, sizeof(path), "%s/gui/%s.playback.json", URSATZ_SNAPSHOT_DIR, FILES[i].stem);
    if (update) {
        CHECKF(test_write_file(path, json, strlen(json)), "%s: cannot write %s", FILES[i].stem, path);
        return;
    }
    char *expected = test_read_file(path, NULL);
    CHECKF(expected != NULL, "%s: missing %s (run with URSATZ_UPDATE_GOLDENS=1 to create it)", FILES[i].stem, path);
    if (expected) {
        CHECKF(strcmp(expected, json) == 0, "%s: playback JSON differs from %s", FILES[i].stem, path);
    }
    free(expected);
}

static void check_numbers(const char *stem, const ImportedScore *notes, const AnalyzerPlayback *playback) {
    CHECKF(playback->tempo_source != NULL, "%s: no tempo source", stem);
    CHECKF(playback->tempo_count >= 1, "%s: no tempo region", stem);
    CHECKF(playback->note_count == notes->count, "%s: %zu playback notes for %zu imported", stem, playback->note_count,
           notes->count);
    if (playback->tempo_count > 0) {
        CHECKF(rational_is_zero(playback->tempo[0].at), "%s: the first tempo region is not at 0", stem);
    }
    for (size_t i = 1; i < playback->tempo_count; i++) {
        CHECKF(rational_cmp(playback->tempo[i - 1].at, playback->tempo[i].at) < 0, "%s: tempo region %zu out of order",
               stem, i);
    }
    for (size_t i = 0; i < playback->tempo_count; i++) {
        CHECKF(playback->tempo[i].quarters_per_minute > 0.0, "%s: tempo region %zu is not positive", stem, i);
    }
    Rational latest = rational_ratio(0, 1);
    for (size_t i = 0; i < playback->note_count; i++) {
        const AnalyzerPlaybackNote *note = &playback->notes[i];
        Rational note_end;
        CHECKF(note->index == i, "%s: note %zu has index %zu", stem, i, note->index);
        CHECKF(note->midi >= 0 && note->midi <= 127, "%s: note %zu has MIDI number %d", stem, i, note->midi);
        CHECKF(note->part == notes->streams[i], "%s: note %zu has part %zu", stem, i, note->part);
        if (rational_add(note->onset, note->length, &note_end) == RATIONAL_OK && rational_cmp(note_end, latest) > 0) {
            latest = note_end;
        }
    }
    CHECKF(rational_equals(playback->end, latest), "%s: end is %lld/%lld, latest note end %lld/%lld", stem,
           playback->end.num, playback->end.den, latest.num, latest.den);
}

/* The velocity of a note-on reaches the playback (R-798): a file with a note at velocity 100 and one at 64 writes "velocity": 100 for
   the first and no member for the second. */
static void check_velocity(void) {
    static const unsigned char SMF[] = {
        0x4D, 0x54, 0x68, 0x64, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x01, 0x01, 0xE0, /* format 0, one track, 480 */
        0x4D, 0x54, 0x72, 0x6B, 0x00, 0x00, 0x00, 0x16,                                   /* the track, 22 bytes */
        0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x00,                             /* C4 at velocity 100 for a quarter */
        0x00, 0x90, 0x3E, 0x40, 0x83, 0x60, 0x80, 0x3E, 0x00,                             /* D4 at velocity 64 for a quarter */
        0x00, 0xFF, 0x2F, 0x00};
    ImportedScore notes;
    CHECKF(imported_score_import_buffer(SMF, sizeof(SMF), IMPORTED_FORMAT_MIDI, &notes, NULL) == IMPORTED_SCORE_OK, "velocity: cannot import");
    AnalyzerPlayback playback;
    char *json = NULL;
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_OK && playback.note_count == 2, "velocity: build");
    CHECKF(playback.notes[0].velocity == 100 && playback.notes[1].velocity == 64, "velocity: %d and %d", playback.notes[0].velocity,
           playback.notes[1].velocity);
    CHECKF(analyzer_playback_to_json(&playback, &notes, &json) == URSATZ_OK && json != NULL, "velocity: json");
    if (json) {
        const char *loud = strstr(json, "\"velocity\":100");
        CHECKF(loud != NULL && strstr(loud + 1, "\"velocity\"") == NULL, "velocity: %s", json);
    }
    free(json);
    analyzer_playback_destroy(&playback);
    imported_score_destroy(&notes);
}

/* A note under the sustain pedal (R-836) plays until the pedal lifts: C4 written from tick 0 to 480 with the pedal down at 240 and up at 960 has the length of
   960 ticks (1/2 whole note at 480 ticks per quarter), `end` stays the written end (1/4), and a file without the pedal plays its written length. */
static void check_sustain(void) {
    static const unsigned char SMF[] = {
        0x4D, 0x54, 0x68, 0x64, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x01, 0x01, 0xE0, /* format 0, one track, 480 */
        0x4D, 0x54, 0x72, 0x6B, 0x00, 0x00, 0x00, 0x17,                                   /* the track, 23 bytes */
        0x00, 0x90, 0x3C, 0x64,                                                           /* C4 on at tick 0 */
        0x81, 0x70, 0xB0, 0x40, 0x7F,                                                     /* tick 240: pedal down */
        0x81, 0x70, 0x80, 0x3C, 0x00,                                                     /* tick 480: C4 off */
        0x83, 0x60, 0xB0, 0x40, 0x00,                                                     /* tick 960: pedal up */
        0x00, 0xFF, 0x2F, 0x00};
    ImportedScore notes;
    CHECKF(imported_score_import_buffer(SMF, sizeof(SMF), IMPORTED_FORMAT_MIDI, &notes, NULL) == IMPORTED_SCORE_OK, "sustain: cannot import");
    CHECKF(notes.sounding != NULL, "sustain: the import has no sounding ends");
    AnalyzerPlayback playback;
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_OK && playback.note_count == 1, "sustain: build");
    CHECKF(rational_equals(playback.notes[0].length, rational_ratio(1, 2)), "sustain: length %lld/%lld", playback.notes[0].length.num,
           playback.notes[0].length.den);
    CHECKF(rational_equals(playback.end, rational_ratio(1, 4)), "sustain: end %lld/%lld", playback.end.num, playback.end.den);
    analyzer_playback_destroy(&playback);
    imported_score_destroy(&notes);

    /* the same file without its controller events plays the written length */
    static const unsigned char PLAIN[] = {
        0x4D, 0x54, 0x68, 0x64, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x01, 0x01, 0xE0,
        0x4D, 0x54, 0x72, 0x6B, 0x00, 0x00, 0x00, 0x0D,
        0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x00, 0x00, 0xFF, 0x2F, 0x00};
    CHECKF(imported_score_import_buffer(PLAIN, sizeof(PLAIN), IMPORTED_FORMAT_MIDI, &notes, NULL) == IMPORTED_SCORE_OK, "sustain: cannot import the plain file");
    CHECKF(notes.sounding == NULL, "sustain: the plain file has sounding ends");
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_OK && playback.note_count == 1, "sustain: build the plain file");
    CHECKF(rational_equals(playback.notes[0].length, rational_ratio(1, 4)), "sustain: the plain length %lld/%lld", playback.notes[0].length.num,
           playback.notes[0].length.den);
    analyzer_playback_destroy(&playback);
    imported_score_destroy(&notes);
}

/* The program and the percussion of each part (R-825): a file with the programs 56 and 73 on two channels and a note on channel 10 writes the programs
   56 and 73 and 0 for the drums, and "percussion": true on the drum part alone. */
static void check_programs(void) {
    static const unsigned char SMF[] = {
        0x4D, 0x54, 0x68, 0x64, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x01, 0x01, 0xE0, /* format 0, one track, 480 */
        0x4D, 0x54, 0x72, 0x6B, 0x00, 0x00, 0x00, 0x25,                                   /* the track, 37 bytes */
        0x00, 0xC0, 0x38,                                                                 /* channel 1: program 56 */
        0x00, 0xC1, 0x49,                                                                 /* channel 2: program 73 */
        0x00, 0x90, 0x3C, 0x64, 0x83, 0x60, 0x80, 0x3C, 0x00,                             /* C4 on channel 1 */
        0x00, 0x91, 0x40, 0x64, 0x83, 0x60, 0x81, 0x40, 0x00,                             /* E4 on channel 2 */
        0x00, 0x99, 0x24, 0x64, 0x83, 0x60, 0x89, 0x24, 0x00,                             /* key 36 on channel 10 */
        0x00, 0xFF, 0x2F, 0x00};
    ImportedScore notes;
    CHECKF(imported_score_import_buffer(SMF, sizeof(SMF), IMPORTED_FORMAT_MIDI, &notes, NULL) == IMPORTED_SCORE_OK, "programs: cannot import");
    AnalyzerPlayback playback;
    char *json = NULL;
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_OK && playback.note_count == 3, "programs: build");
    CHECKF(analyzer_playback_to_json(&playback, &notes, &json) == URSATZ_OK && json != NULL, "programs: json");
    if (json) {
        cJSON *document = cJSON_Parse(json);
        const cJSON *parts = cJSON_GetObjectItemCaseSensitive(document, "parts");
        CHECKF(cJSON_GetArraySize(parts) == 3, "programs: %d parts", cJSON_GetArraySize(parts));
        bool seen[128] = {false};
        int drums = 0;
        const cJSON *part = NULL;
        cJSON_ArrayForEach(part, parts) {
            const cJSON *program = cJSON_GetObjectItemCaseSensitive(part, "program");
            const cJSON *percussion = cJSON_GetObjectItemCaseSensitive(part, "percussion");
            int number = cJSON_IsNumber(program) ? (int)program->valuedouble : -1;
            CHECKF(number >= 0 && number <= 127, "programs: program %d", number);
            if (number >= 0 && number <= 127) {
                seen[number] = true;
            }
            if (percussion) {
                CHECKF(cJSON_IsTrue(percussion) && number == 0, "programs: the drum part is program %d", number);
                drums++;
            }
        }
        CHECKF(seen[56] && seen[73] && seen[0] && drums == 1, "programs: 56 %d, 73 %d, 0 %d, %d drum parts", seen[56], seen[73], seen[0], drums);
        cJSON_Delete(document);
    }
    free(json);
    analyzer_playback_destroy(&playback);
    imported_score_destroy(&notes);
}

static double round_to_milli(double value) {
    return floor(value * 1000.0 + 0.5) / 1000.0;
}

/* A value scale of 2 multiplies the tempo of every region by 2; a MIDI file's region positions too. */
static void check_scale(void) {
    ImportedScore notes;
    if (!import_file(0, &notes)) {
        CHECKF(false, "scale: cannot import %s", FILES[0].file);
        return;
    }
    AnalyzerPlayback before, after;
    CHECKF(analyzer_playback_build(&notes, &before) == URSATZ_OK, "scale: build before");
    ImportedReading reading = imported_reading_none();
    reading.scale = rational_ratio(2, 1);
    CHECKF(imported_reading_apply(&notes, &reading) == IMPORTED_READING_OK, "scale: apply");
    CHECKF(analyzer_playback_build(&notes, &after) == URSATZ_OK, "scale: build after");
    CHECKF(after.tempo_count == before.tempo_count, "scale: %zu regions after, %zu before", after.tempo_count,
           before.tempo_count);
    for (size_t i = 0; i < before.tempo_count && i < after.tempo_count; i++) {
        Rational doubled;
        CHECKF(after.tempo[i].quarters_per_minute == round_to_milli(before.tempo[i].quarters_per_minute * 2.0),
               "scale: region %zu tempo %f after, %f before", i, after.tempo[i].quarters_per_minute,
               before.tempo[i].quarters_per_minute);
        CHECKF(rational_mul_int(before.tempo[i].at, 2, &doubled) == RATIONAL_OK &&
                   rational_equals(after.tempo[i].at, doubled),
               "scale: region %zu position not doubled", i);
    }
    CHECKF(rational_cmp(after.end, before.end) > 0, "scale: the end did not move");
    analyzer_playback_destroy(&before);
    analyzer_playback_destroy(&after);
    imported_score_destroy(&notes);
}

static void check_arguments(void) {
    ImportedScore notes;
    AnalyzerPlayback playback;
    char *json = (char *)1;
    CHECKF(analyzer_playback_build(NULL, &playback) == URSATZ_ERR_REQUEST, "NULL notes");
    CHECKF(analyzer_playback_build(&notes, NULL) == URSATZ_ERR_REQUEST, "NULL out");
    CHECKF(analyzer_playback_to_json(NULL, &notes, &json) == URSATZ_ERR_REQUEST && json == NULL, "NULL playback");
    if (!import_file(0, &notes)) {
        CHECKF(false, "arguments: cannot import %s", FILES[0].file);
        return;
    }
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_OK, "build");
    CHECKF(analyzer_playback_to_json(&playback, NULL, &json) == URSATZ_ERR_REQUEST && json == NULL, "NULL notes (json)");
    CHECKF(analyzer_playback_to_json(&playback, &notes, NULL) == URSATZ_ERR_REQUEST, "NULL out (json)");
    analyzer_playback_destroy(&playback);
    TempoMap *map = notes.tempo_map;
    notes.tempo_map = NULL;
    CHECKF(analyzer_playback_build(&notes, &playback) == URSATZ_ERR_REQUEST, "MIDI import with no tempo map");
    notes.tempo_map = map;
    analyzer_playback_destroy(&playback);
    analyzer_playback_destroy(NULL);
    imported_score_destroy(&notes);
}

int main(int argc, char **argv) {
    bool smoke = argc > 1 && strcmp(argv[1], "smoke") == 0;
    bool update = test_update_goldens();

    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        if (smoke && !FILES[i].smoke) {
            continue;
        }
        ImportedScore notes;
        if (!import_file(i, &notes)) {
            CHECKF(false, "%s: cannot import", FILES[i].file);
            continue;
        }
        AnalyzerPlayback playback;
        char *json = NULL;
        UrsatzStatus status = analyzer_playback_build(&notes, &playback);
        CHECKF(status == URSATZ_OK, "%s: build status %d", FILES[i].stem, (int)status);
        if (status == URSATZ_OK) {
            check_numbers(FILES[i].stem, &notes, &playback);
            status = analyzer_playback_to_json(&playback, &notes, &json);
            CHECKF(status == URSATZ_OK && json != NULL, "%s: json status %d", FILES[i].stem, (int)status);
            if (json) {
                check_snapshot(i, json, update);
                printf("%s: %zu tempo regions (%s), %zu notes\n", FILES[i].stem, playback.tempo_count,
                       playback.tempo_source, playback.note_count);
            }
        }
        free(json);
        analyzer_playback_destroy(&playback);
        imported_score_destroy(&notes);
    }
    check_scale();
    check_velocity();
    check_sustain();
    check_programs();
    check_arguments();
    const char *name = smoke ? "test_playback_smoke" : "test_playback";
    return update ? test_goldens_updated(name) : test_finish(name);
}
