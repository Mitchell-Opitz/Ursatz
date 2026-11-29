#include <ursatz_analyzer/analyzer_api.h>

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <chain/chain_result.h>
#include <theory/knowledge/knowledge_snapshot.h>

#include "model/pitch/midi_pitch.h"
#include "model/time/meter_arithmetic.h"
#include "model/time/time_signature.h"

/*
 * Pattern extraction (R-793, P73 B6): one stream's notes in a bar range, cut into the units of a grid, each unit read as a rest, a chord (two
 * or more onsets) or one note named by the role of its pitch class in the chord sounding (and its octave from the figure's lowest note); the
 * steps are the shortest period of the bar's units that the units agree with, at least 3 of 4. See analyzer/docs/extract.md.
 */

#define UNITS_MAX 16
#define NOTES_MAX 4096
#define STEP_TEXT 24

typedef struct {
    Rational onset;
    int midi;
} Note;

/* One bar, or half a 12/8 bar: where it starts, and the units of the grid it holds. */
typedef struct {
    Rational start;
} Segment;

static const char *const ROLE_WORDS[] = {"root", "third", "fifth", "seventh", "color"};

/* The pitch classes (a mask) of each role of a chord reading, colors gathered: ninth, eleventh, thirteenth, added and suspended tones. */
static void role_masks(const ChordReading *reading, unsigned masks[5]) {
    masks[0] = reading->members_by_role[CHORD_MEMBER_ROOT];
    masks[1] = reading->members_by_role[CHORD_MEMBER_THIRD];
    masks[2] = reading->members_by_role[CHORD_MEMBER_FIFTH];
    masks[3] = reading->members_by_role[CHORD_MEMBER_SEVENTH];
    masks[4] = reading->members_by_role[CHORD_MEMBER_NINTH] | reading->members_by_role[CHORD_MEMBER_ELEVENTH] |
               reading->members_by_role[CHORD_MEMBER_THIRTEENTH] | reading->members_by_role[CHORD_MEMBER_ADDED_SECOND] |
               reading->members_by_role[CHORD_MEMBER_ADDED_SIXTH] | reading->members_by_role[CHORD_MEMBER_SUSPENDED_FOURTH] |
               reading->members_by_role[CHORD_MEMBER_SUSPENDED_SECOND];
}

static int circular(int a, int b) {
    int d = pitch_class_of_midi(a - b);
    return d < 12 - d ? d : 12 - d;
}

/* The role of a pitch class in a chord: its own role when it is a member, else that of the nearest member (a tie takes the lower role). */
static int role_of(const ChordReading *reading, int pc) {
    unsigned masks[5];
    role_masks(reading, masks);
    int best = 0;
    int best_distance = 99;
    for (int role = 0; role < 5; role++) {
        for (int member = 0; member < 12; member++) {
            if ((masks[role] & (1u << member)) != 0 && circular(pc, member) < best_distance) {
                best_distance = circular(pc, member);
                best = role;
            }
        }
    }
    return best;
}

/* The chord reading sounding at `time`: the claim that holds it, else the last one before it, else the first; NULL for a reading with none. */
static const ChordReading *chord_at(const Reading *reading, Rational time) {
    const ReadingChord *found = NULL;
    for (size_t i = 0; i < reading_chord_count(reading); i++) {
        const ReadingChord *chord = reading_chord_at(reading, i);
        if (!chord->has_reading || !chord->reading.has_root) {
            continue;
        }
        if (rational_cmp(chord->start, time) <= 0 && (found == NULL || rational_cmp(chord->start, found->start) >= 0)) {
            found = chord;
        }
    }
    if (found == NULL) {
        for (size_t i = 0; i < reading_chord_count(reading); i++) {
            const ReadingChord *chord = reading_chord_at(reading, i);
            if (chord->has_reading && chord->reading.has_root) {
                return &chord->reading;
            }
        }
        return NULL;
    }
    return &found->reading;
}

static bool fits_name(const char *name) {
    if (name == NULL || name[0] == '\0') {
        return false;
    }
    for (const char *c = name; *c; c++) {
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '-')) {
            return false;
        }
    }
    return true;
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* The unit a note's onset falls in (floor of (onset - start) / unit), or -1 when it is before the segment or after its last unit. */
static long unit_of(Rational onset, Rational start, Rational unit, long units) {
    Rational position;
    Rational ratio;
    long long index;
    if (rational_sub(onset, start, &position) != RATIONAL_OK || rational_is_negative(position) ||
        rational_div(position, unit, &ratio) != RATIONAL_OK || rational_floor(ratio, &index) != RATIONAL_OK || index >= units) {
        return -1;
    }
    return (long)index;
}

static UrsatzStatus finish(UrsatzStatus status, ImportedScore *score, AnalyzerResult *result, AnalyzerPlayback *playback, Note *notes) {
    free(notes);
    analyzer_playback_destroy(playback);
    analyzer_result_destroy(result);
    imported_score_destroy(score);
    return status;
}

UrsatzStatus analyzer_extract_pattern(const char *path, const AnalyzerExtractOptions *options, const KnowledgeSnapshot *knowledge,
                                      char **entry_json, UrsatzError *error) {
    if (path == NULL || options == NULL || knowledge == NULL || entry_json == NULL) {
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "", "a file, options, knowledge and an output are required");
    }
    *entry_json = NULL;
    if (!fits_name(options->name)) {
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/name", "the name is lowercase letters, digits and hyphens");
    }
    if (options->first_bar < 1 || options->last_bar < options->first_bar) {
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "the bars are from 1 and in order: first_bar to last_bar");
    }
    static const char *const LAYERS[] = {"bass", "chords", "arpeggio", "pad"};
    if (options->layer != NULL) {
        bool known = false;
        for (size_t i = 0; i < 4; i++) {
            known = known || strcmp(options->layer, LAYERS[i]) == 0;
        }
        if (!known) {
            return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/layer", "the layer is bass, chords, arpeggio or pad");
        }
    }
    ImportedScore score;
    memset(&score, 0, sizeof score);
    UrsatzStatus status = analyzer_import_file(path, IMPORTED_FORMAT_AUTO, &score, error);
    if (status != URSATZ_OK) {
        return status;
    }
    AnalyzerOptions analysis = analyzer_options_default();
    analysis.knowledge = knowledge;
    AnalyzerResult *result = NULL;
    AnalyzerPlayback playback;
    memset(&playback, 0, sizeof playback);
    Note *notes = NULL;
    if (analyzer_analyze(&score, &analysis, &result) != URSATZ_OK) {
        return finish(ursatz_error_set(error, URSATZ_ERR_INTERNAL, path, "the file could not be analyzed"), &score, result, &playback, notes);
    }
    if (analyzer_playback_build(&score, &playback) != URSATZ_OK) {
        return finish(ursatz_error_set(error, URSATZ_ERR_INTERNAL, path, "the notes could not be read"), &score, result, &playback, notes);
    }
    const MeterMap *map = score.meter.meter_map;
    const Reading *reading = analyzer_result_reading(result);

    /* The segments: each bar of the range, a 12/8 bar as its two 6/8 halves; every bar has the same row meter. */
    Segment segments[256];
    size_t segment_count = 0;
    const char *row_meter = NULL;
    bool compound = false;
    Rational segment_length = {0, 1};
    Rational range_start = {0, 1};
    Rational range_end = {0, 1};
    unsigned top = 0;
    unsigned bottom = 0;
    for (size_t bar = options->first_bar; bar <= options->last_bar; bar++) {
        Rational start;
        Rational end;
        const MeterMapRegion *region = NULL;
        if (meter_map_measure_bounds(map, (int)bar, &start, &end) != METER_MAP_OK ||
            meter_map_region_of_measure(map, (int)bar, &region) != METER_MAP_OK) {
            return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "bar %zu is not in the file", bar), &score, result, &playback, notes);
        }
        const TimeSignature *signature = meter_map_region_time_signature(region);
        unsigned beats = time_signature_top_number(signature);
        unsigned unit_number = time_signature_bottom_number(signature);
        const char *word = NULL;
        size_t halves = 1;
        if (beats == 2 && unit_number == 4) {
            word = "2/4";
        } else if (beats == 3 && unit_number == 4) {
            word = "3/4";
        } else if (beats == 4 && unit_number == 4) {
            word = "4/4";
        } else if (beats == 6 && unit_number == 8) {
            word = "6/8";
        } else if (beats == 12 && unit_number == 8) {
            word = "6/8";
            halves = 2;
        } else {
            return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "bar %zu is in %u/%u: rows are written for 2/4, 3/4, 4/4, 6/8 and 12/8", bar, beats, unit_number),
                          &score, result, &playback, notes);
        }
        if (row_meter != NULL && strcmp(row_meter, word) != 0) {
            return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "the bars change meter at bar %zu", bar), &score, result, &playback, notes);
        }
        if (row_meter == NULL) {
            row_meter = word;
            compound = time_signature_is_compound(signature);
            top = beats / (unsigned)halves;
            bottom = unit_number;
            range_start = start;
            segment_length = rational_ratio((long long)top, (long long)bottom);
        }
        range_end = end;
        for (size_t half = 0; half < halves && segment_count < 256; half++) {
            Rational offset;
            Rational at;
            if (rational_mul_int(segment_length, (long long)half, &offset) != RATIONAL_OK || rational_add(start, offset, &at) != RATIONAL_OK) {
                return finish(ursatz_error_set(error, URSATZ_ERR_INTERNAL, path, "a time does not fit"), &score, result, &playback, notes);
            }
            segments[segment_count++].start = at;
        }
    }

    /* The notes of the stream (and staff) that start in the bars; the lowest, and the sum of their pitches. */
    notes = calloc(NOTES_MAX, sizeof(*notes));
    if (notes == NULL) {
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }
    size_t note_count = 0;
    int lowest = 128;
    double pitch_sum = 0;
    for (size_t i = 0; i < playback.note_count && i < score.count; i++) {
        const AnalyzerPlaybackNote *note = &playback.notes[i];
        if (note->part != options->part || (options->staff >= 0 && (score.source.staff == NULL || score.source.staff[i] != options->staff)) ||
            rational_cmp(note->onset, range_start) < 0 || rational_cmp(note->onset, range_end) >= 0 || note_count == NOTES_MAX) {
            continue;
        }
        notes[note_count].onset = note->onset;
        notes[note_count].midi = note->midi;
        note_count++;
        lowest = note->midi < lowest ? note->midi : lowest;
        pitch_sum += note->midi;
    }
    if (note_count == 0) {
        return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "part %zu has no note in bars %zu to %zu", options->part, options->first_bar, options->last_bar),
                      &score, result, &playback, notes);
    }

    /* The grid: an eighth when a note starts off the beat or the meter is compound, else the beat. */
    bool eighth = compound;
    Rational beat = rational_ratio(1, (long long)bottom);
    for (size_t n = 0; n < note_count && !eighth; n++) {
        for (size_t s = 0; s < segment_count && !eighth; s++) {
            Rational in_segment;
            Rational beats_in;
            long long whole;
            if (rational_sub(notes[n].onset, segments[s].start, &in_segment) == RATIONAL_OK && !rational_is_negative(in_segment) &&
                rational_cmp(in_segment, segment_length) < 0 && rational_div(in_segment, beat, &beats_in) == RATIONAL_OK) {
                eighth = rational_floor(beats_in, &whole) != RATIONAL_OK || !rational_equals(beats_in, rational_ratio(whole, 1));
            }
        }
    }
    Rational unit = eighth ? rational_ratio(1, 8) : beat;
    Rational unit_count_value;
    long long units_in = 0;
    if (rational_div(segment_length, unit, &unit_count_value) != RATIONAL_OK || rational_floor(unit_count_value, &units_in) != RATIONAL_OK ||
        units_in < 1 || units_in > UNITS_MAX) {
        return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "the bar has no grid of 1 to %d units", UNITS_MAX), &score, result, &playback, notes);
    }
    size_t units = (size_t)units_in;

    /* Each unit of each segment: rest, chord or a role step. */
    char (*cells)[UNITS_MAX][STEP_TEXT] = calloc(segment_count, sizeof(*cells));
    if (cells == NULL) {
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }
    for (size_t s = 0; s < segment_count; s++) {
        for (size_t u = 0; u < units; u++) {
            snprintf(cells[s][u], STEP_TEXT, "rest");
            size_t found = 0;
            const Note *only = NULL;
            for (size_t n = 0; n < note_count; n++) {
                if (unit_of(notes[n].onset, segments[s].start, unit, (long)units) == (long)u) {
                    found++;
                    only = &notes[n];
                }
            }
            if (found >= 2) {
                snprintf(cells[s][u], STEP_TEXT, "chord");
            } else if (found == 1) {
                const ChordReading *chord = chord_at(reading, only->onset);
                int role = chord != NULL ? role_of(chord, pitch_class_of_midi(only->midi)) : 0;
                int first = lowest + pitch_class_of_midi(only->midi - lowest);
                int octave = (only->midi - first) / 12;
                octave = octave < 0 ? 0 : (octave > 2 ? 2 : octave);
                snprintf(cells[s][u], STEP_TEXT, "%s:%d", ROLE_WORDS[role], octave);
            }
        }
    }

    /* The shortest period p of the bar's units (a divisor of it) with which at least 3 of 4 units equal the majority of their position. */
    size_t period = units;
    char steps[UNITS_MAX][STEP_TEXT];
    bool periodic = false;
    for (size_t p = 1; p <= units && !periodic; p++) {
        if (units % p != 0) {
            continue;
        }
        size_t agree = 0;
        char majority[UNITS_MAX][STEP_TEXT];
        for (size_t position = 0; position < p; position++) {
            size_t best = 0;
            size_t best_segment = 0;
            size_t best_unit = position;
            for (size_t s = 0; s < segment_count; s++) {
                for (size_t u = position; u < units; u += p) {
                    size_t same = 0;
                    for (size_t t = 0; t < segment_count; t++) {
                        for (size_t v = position; v < units; v += p) {
                            same += strcmp(cells[s][u], cells[t][v]) == 0;
                        }
                    }
                    if (same > best) {
                        best = same;
                        best_segment = s;
                        best_unit = u;
                    }
                }
            }
            snprintf(majority[position], STEP_TEXT, "%s", cells[best_segment][best_unit]);
            agree += best;
        }
        if (agree * 4 >= segment_count * units * 3) {
            periodic = true;
            period = p;
            for (size_t position = 0; position < p; position++) {
                snprintf(steps[position], STEP_TEXT, "%s", majority[position]);
            }
        }
    }
    if (!periodic) {
        period = units;
        for (size_t u = 0; u < units; u++) {
            snprintf(steps[u], STEP_TEXT, "%s", cells[0][u]);
        }
    }
    free(cells);
    bool any = false;
    for (size_t i = 0; i < period; i++) {
        any = any || strcmp(steps[i], "rest") != 0;
    }
    if (!any) {
        return finish(ursatz_error_set(error, URSATZ_ERR_REQUEST, "/bars", "the bars hold no figure: every unit is a rest"), &score, result, &playback, notes);
    }

    const char *layer = options->layer;
    if (layer == NULL) {
        layer = pitch_sum / (double)note_count < 55 ? "bass" : (eighth ? "arpeggio" : "chords");
    }
    cJSON *entry = cJSON_CreateObject();
    cJSON *content = entry ? cJSON_AddObjectToObject(entry, "content") : NULL;
    cJSON *list = content ? cJSON_AddArrayToObject(content, "steps") : NULL;
    bool ok = list != NULL;
    for (size_t i = 0; ok && i < period; i++) {
        cJSON *item = NULL;
        if (strcmp(steps[i], "rest") == 0 || strcmp(steps[i], "chord") == 0) {
            item = cJSON_CreateString(steps[i]);
        } else {
            char word[16];
            int octave = 0;
            sscanf(steps[i], "%15[a-z]:%d", word, &octave);
            item = cJSON_CreateObject();
            ok = item && cJSON_AddStringToObject(item, "role", word) && cJSON_AddNumberToObject(item, "octave", octave);
        }
        ok = ok && item && cJSON_AddItemToArray(list, item);
        if (!ok) {
            cJSON_Delete(item);
        }
    }
    cJSON *row = ok ? cJSON_Duplicate(list, true) : NULL;
    cJSON *by_meter = ok && row ? cJSON_AddObjectToObject(content, "by_meter") : NULL;
    char staff_text[32];
    snprintf(staff_text, sizeof staff_text, options->staff >= 0 ? "staff %d" : "all staves", options->staff);
    char note_text[128];
    snprintf(note_text, sizeof note_text, "bars %zu to %zu, part %zu, %s", options->first_bar, options->last_bar, options->part, staff_text);
    char id[96];
    snprintf(id, sizeof id, "user.pattern.%s", options->name);
    cJSON *citation = cJSON_CreateObject();
    cJSON *citations = entry ? cJSON_CreateArray() : NULL;
    ok = ok && by_meter && cJSON_AddItemToObject(by_meter, row_meter, row) && citation && citations &&
         cJSON_AddStringToObject(content, "grid", eighth ? "eighth" : "beat") && cJSON_AddBoolToObject(content, "compound", compound) &&
         cJSON_AddStringToObject(content, "layer", layer) && cJSON_AddStringToObject(citation, "source", "michelle") &&
         cJSON_AddStringToObject(citation, "chapter", "Extracted patterns") && cJSON_AddStringToObject(citation, "section", base_name(path)) &&
         cJSON_AddStringToObject(citation, "note", note_text) && cJSON_AddItemToArray(citations, citation);
    if (ok) {
        citation = NULL;
        ok = cJSON_AddStringToObject(entry, "id", id) && cJSON_AddStringToObject(entry, "kind", "pattern") &&
             cJSON_AddStringToObject(entry, "subtype", "accompaniment") && cJSON_AddStringToObject(entry, "name", options->name) &&
             cJSON_AddItemToObject(entry, "citations", citations);
        citations = ok ? NULL : citations;
        ok = ok && cJSON_AddStringToObject(entry, "status", "active") && cJSON_AddNumberToObject(entry, "version", 1);
    }
    if (!ok) {
        cJSON_Delete(citation);
        cJSON_Delete(citations);
        cJSON_Delete(entry);
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }
    char *text = cJSON_Print(entry);
    cJSON_Delete(entry);
    if (text == NULL) {
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }

    /* The entry must load: the knowledge loader reads it as a user file. */
    size_t length = strlen(text) + 160;
    char *document = malloc(length);
    if (document == NULL) {
        cJSON_free(text);
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }
    snprintf(document, length, "{\"schema\":\"ursatz-knowledge\",\"schema_version\":1,\"source\":\"user\",\"entries\":[%s]}", text);
    KnowledgeUserFile file = {"extracted.json", document};
    KnowledgeSnapshot *loaded = NULL;
    char message[256];
    KnowledgeStatus built = knowledge_snapshot_build(&file, 1, &loaded, message, sizeof message);
    free(document);
    if (built != KNOWLEDGE_OK) {
        cJSON_free(text);
        return finish(ursatz_error_set(error, URSATZ_ERR_INTERNAL, "", "the extracted entry does not load: %s", message), &score, result, &playback, notes);
    }
    knowledge_snapshot_destroy(loaded);
    size_t size = strlen(text);
    *entry_json = malloc(size + 2);
    if (*entry_json == NULL) {
        cJSON_free(text);
        return finish(ursatz_error_set(error, URSATZ_ERR_ALLOC, "", "out of memory"), &score, result, &playback, notes);
    }
    memcpy(*entry_json, text, size);
    (*entry_json)[size] = '\n';
    (*entry_json)[size + 1] = '\0';
    cJSON_free(text);
    return finish(URSATZ_OK, &score, result, &playback, notes);
}
