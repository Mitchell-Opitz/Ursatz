#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * The passes of a game loop (R-845, docs/passes.md, API 4.17), on the knight loop of fixtures/loop with harmony below and the rock beat, at seed 1,
 * played three times (a loop of 32 bars: 96 bars in the MIDI file):
 *   - without `passes` the loop is the 32 bars, its markers at 0 and bar 32, and its response has no `passes` and no `loop.body_end`;
 *   - with count 3, dynamics mp mf f, the drums in passes 2 and 3, the harmony line in pass 3 and the melody an octave up in pass 3: the markers are at the
 *     first pass's start and the third pass's end, the last note ends there, the drums sound only in passes 2 and 3, the piano has the same notes in
 *     passes 1 and 2 and more in pass 3, the velocities are 64, 80 and 96 by pass, `loop.body_end` is the third pass's end, the response's `passes` has a row
 *     a pass, the plan of the loop has the member and re-renders to the same notes through `composer_api_export`, the ending's member is count 1 with the
 *     third pass's row, and the same request again is the same MIDI file;
 *   - the melody an octave up in pass 3 alone, every line in every pass (energy hold): at every onset the third pass has the first pass's notes but one, which is 12 semitones higher;
 *   - the refusals, each at its path.
 */

#define FIXTURE(name) COMPOSER_FIXTURE_DIR "/" name
#define WHOLE_TICKS 1920u
#define LINES_HD "{\"harmony\": {\"side\": \"below\", \"break\": [\"cadence\"]}, \"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}"
#define PASSES_THREE                                                                                                                              \
    "{\"count\": 3, \"dynamics\": [\"mp\", \"mf\", \"f\"], \"lines\": [{\"line\": \"drums\", \"plays\": [2, 3]}, "                               \
    "{\"line\": \"harmony-line\", \"plays\": [3]}, {\"line\": \"melody\", \"octave\": [0, 0, 1]}]}"
#define PASSES_MELODY "{\"count\": 3, \"energy\": \"hold\", \"lines\": [{\"line\": \"melody\", \"octave\": [0, 0, 1]}]}"

/* --- requests ------------------------------------------------------------------------------------- */

/* The api request: the knight loop with lines and `passes` (a JSON text, NULL for none), a seed, and the MIDI file. */
static char *request_text(const char *passes, unsigned seed, const char *lines) {
    char *text = test_must_read_file(FIXTURE("loop/knight-example.json"), NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    cJSON *request = cJSON_CreateObject();
    assert(piece && request);
    if (lines) {
        assert(cJSON_AddItemToObject(piece, "lines", cJSON_Parse(lines)));
    }
    if (passes) {
        cJSON *parsed = cJSON_Parse(passes);
        assert(parsed && cJSON_AddItemToObject(piece, "passes", parsed));
    }
    assert(cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", seed) &&
           cJSON_AddTrueToObject(request, "midi") && cJSON_AddTrueToObject(request, "plain_midi"));
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    return printed;
}

typedef struct {
    ComposerResponse response;
    cJSON *document;
} Run;

static UrsatzStatus run_text(const char *text, Run *run) {
    memset(run, 0, sizeof *run);
    UrsatzStatus status = composer_api_piece(test_context(), text, NULL, &run->response);
    if (status == URSATZ_OK) {
        run->document = cJSON_Parse(run->response.json);
        assert(run->document);
    }
    return status;
}

static void run_ok(const char *passes, const char *lines, Run *run) {
    char *text = request_text(passes, 1, lines);
    UrsatzStatus status = run_text(text, run);
    if (status != URSATZ_OK) {
        fprintf(stderr, "piece: %s: %s (%s)\n", test_status_name(status), run->response.error.message, run->response.error.path);
    }
    assert(status == URSATZ_OK);
    free(text);
}

static void run_destroy(Run *run) {
    cJSON_Delete(run->document);
    composer_response_destroy(&run->response);
}

static const cJSON *member(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(item);
    return item;
}

static const cJSON *loop_plan(const Run *run) { return member(member(run->document, "plans"), "loop"); }
static const cJSON *ending_plan(const Run *run) { return member(member(run->document, "plans"), "ending"); }

/* --- a MIDI file --------------------------------------------------------------------------------- */

typedef struct {
    unsigned long tick;
    int channel, pitch, velocity;
} MidiNote;

#define MAX_NOTES 8192

typedef struct {
    MidiNote notes[MAX_NOTES];
    size_t count;
    long loop_start, loop_end; /* -1 for none */
    unsigned long last;        /* the last note-on tick */
} Midi;

static unsigned long vlq(const unsigned char *data, size_t *at) {
    unsigned long value = 0;
    unsigned char byte;
    do {
        byte = data[(*at)++];
        value = (value << 7) | (byte & 0x7Fu);
    } while (byte & 0x80u);
    return value;
}

/* Every track's note-ons, in file order, and the loop markers. */
static void read_midi(const unsigned char *data, size_t size, Midi *out) {
    memset(out, 0, sizeof *out);
    out->loop_start = out->loop_end = -1;
    assert(size > 14 && memcmp(data, "MThd", 4) == 0);
    size_t at = 14;
    while (at + 8 <= size) {
        assert(memcmp(data + at, "MTrk", 4) == 0);
        size_t length = ((size_t)data[at + 4] << 24) | ((size_t)data[at + 5] << 16) | ((size_t)data[at + 6] << 8) | data[at + 7];
        size_t end = at + 8 + length;
        at += 8;
        unsigned long tick = 0;
        unsigned char running = 0;
        while (at < end) {
            tick += vlq(data, &at);
            unsigned char status = data[at];
            if (status == 0xFF) {
                at++;
                unsigned char type = data[at++];
                unsigned long meta = vlq(data, &at);
                if (type == 0x06 && meta == 9 && memcmp(data + at, "loopStart", 9) == 0) {
                    out->loop_start = (long)tick;
                } else if (type == 0x06 && meta == 7 && memcmp(data + at, "loopEnd", 7) == 0) {
                    out->loop_end = (long)tick;
                }
                at += meta;
                continue;
            }
            if (status & 0x80u) {
                running = status;
                at++;
            } else {
                status = running;
            }
            if ((status & 0xF0u) == 0xC0u || (status & 0xF0u) == 0xD0u) {
                at++;
            } else {
                int pitch = data[at];
                int velocity = data[at + 1];
                at += 2;
                if ((status & 0xF0u) == 0x90u && velocity > 0) {
                    assert(out->count < MAX_NOTES);
                    out->notes[out->count++] = (MidiNote){tick, status & 0x0F, pitch, velocity};
                    out->last = tick > out->last ? tick : out->last;
                }
            }
        }
    }
}

/* The note-ons of channel `channel` (-1: any but the drums) from whole note `from` to `to`; with `velocity` set, how many have that velocity. */
static size_t count_notes(const Midi *midi, int channel, unsigned from, unsigned to, int velocity) {
    size_t count = 0;
    for (size_t i = 0; i < midi->count; i++) {
        const MidiNote *note = &midi->notes[i];
        bool channel_ok = channel < 0 ? note->channel != 9 : note->channel == channel;
        if (channel_ok && note->tick >= (unsigned long)from * WHOLE_TICKS && note->tick < (unsigned long)to * WHOLE_TICKS &&
            (velocity == 0 || note->velocity == velocity)) {
            count++;
        }
    }
    return count;
}

static void read_response_midi(const Run *run, Midi *out) {
    assert(run->response.midi && run->response.midi_size > 0);
    read_midi(run->response.midi, run->response.midi_size, out);
}

/* --- the cases ------------------------------------------------------------------------------------ */

static void test_without_passes(void) {
    static Midi midi;
    Run run;
    run_ok(NULL, LINES_HD, &run);
    const cJSON *loop = member(run.document, "loop");
    assert(strcmp(member(loop, "start")->valuestring, "0/1") == 0 && strcmp(member(loop, "end")->valuestring, "32/1") == 0);
    assert(!cJSON_GetObjectItemCaseSensitive(loop, "body_end") && !cJSON_GetObjectItemCaseSensitive(run.document, "passes"));
    assert(!cJSON_GetObjectItemCaseSensitive(loop_plan(&run), "passes"));
    read_response_midi(&run, &midi);
    assert(midi.loop_start == 0 && midi.loop_end == (long)(32 * WHOLE_TICKS) && midi.last < 32ul * WHOLE_TICKS);
    run_destroy(&run);
}

static void test_three_passes(void) {
    static Midi midi, again, exported;
    Run run, second;
    run_ok(PASSES_THREE, LINES_HD, &run);

    /* the markers, the length */
    const cJSON *loop = member(run.document, "loop");
    assert(strcmp(member(loop, "start")->valuestring, "0/1") == 0 && strcmp(member(loop, "end")->valuestring, "96/1") == 0);
    assert(strcmp(member(loop, "body_end")->valuestring, "96/1") == 0);
    read_response_midi(&run, &midi);
    assert(midi.loop_start == 0 && midi.loop_end == (long)(96 * WHOLE_TICKS));
    assert(midi.last < 96ul * WHOLE_TICKS && midi.last >= 64ul * WHOLE_TICKS);

    /* the drums in passes 2 and 3, the harmony line in pass 3, the velocities by pass */
    assert(count_notes(&midi, 9, 0, 32, 0) == 0 && count_notes(&midi, 9, 32, 64, 0) > 0 && count_notes(&midi, 9, 64, 96, 0) > 0);
    size_t first = count_notes(&midi, -1, 0, 32, 0);
    size_t middle = count_notes(&midi, -1, 32, 64, 0);
    size_t last = count_notes(&midi, -1, 64, 96, 0);
    assert(first > 0 && first == middle && last > middle);
    assert(count_notes(&midi, -1, 0, 32, 64) == first && count_notes(&midi, -1, 32, 64, 80) == middle && count_notes(&midi, -1, 64, 96, 96) == last);
    assert(count_notes(&midi, 9, 32, 64, 80) > 0 && count_notes(&midi, 9, 64, 96, 96) > 0);

    /* the response */
    const cJSON *passes = member(run.document, "passes");
    assert((int)member(passes, "count")->valuedouble == 3 && cJSON_GetArraySize(member(passes, "rows")) == 3);
    const cJSON *rows = member(passes, "rows");
    static const char *const WORDS[] = {"mp", "mf", "f"};
    for (int p = 0; p < 3; p++) {
        const cJSON *row = cJSON_GetArrayItem(rows, p);
        assert((int)member(row, "pass")->valuedouble == p + 1 && strcmp(member(row, "dynamic")->valuestring, WORDS[p]) == 0);
        char start[16];
        snprintf(start, sizeof start, "%d/1", 32 * p);
        assert(strcmp(member(row, "start")->valuestring, start) == 0);
    }
    assert(cJSON_GetArraySize(member(cJSON_GetArrayItem(rows, 0), "rests")) == 6 && cJSON_GetArraySize(member(cJSON_GetArrayItem(rows, 2), "rests")) == 0);
    const cJSON *octave = member(cJSON_GetArrayItem(rows, 2), "octave");
    assert(cJSON_GetArraySize(octave) == 1 && strcmp(member(cJSON_GetArrayItem(octave, 0), "line")->valuestring, "melody") == 0 &&
           (int)member(cJSON_GetArrayItem(octave, 0), "by")->valuedouble == 1);

    /* the plan file is the composed loop with the member, and renders to the same notes */
    assert(cJSON_IsObject(member(loop_plan(&run), "passes")) && (int)member(member(loop_plan(&run), "passes"), "count")->valuedouble == 3);
    char *plan_text = cJSON_PrintUnformatted(loop_plan(&run));
    size_t length = strlen(plan_text) + 64;
    char *export_text = malloc(length);
    assert(export_text);
    snprintf(export_text, length, "{\"plan\":%s,\"midi\":true,\"plain_midi\":true}", plan_text);
    ComposerResponse response;
    assert(composer_api_export(test_context(), export_text, NULL, &response) == URSATZ_OK && response.midi);
    read_midi(response.midi, response.midi_size, &exported);
    assert(exported.count == midi.count);
    for (size_t i = 0; i < midi.count; i++) {
        assert(exported.notes[i].tick == midi.notes[i].tick && exported.notes[i].pitch == midi.notes[i].pitch &&
               exported.notes[i].velocity == midi.notes[i].velocity);
    }
    composer_response_destroy(&response);
    free(export_text);
    free(plan_text);

    /* the ending version: count 1, the third pass's row */
    const cJSON *ending = member(ending_plan(&run), "passes");
    assert((int)member(ending, "count")->valuedouble == 1 && cJSON_GetArraySize(member(ending, "rows")) >= 1);
    assert(strcmp(member(cJSON_GetArrayItem(member(ending, "rows"), 0), "dynamic")->valuestring, "f") == 0);

    /* the same request again is the same file */
    run_ok(PASSES_THREE, LINES_HD, &second);
    read_response_midi(&second, &again);
    assert(again.count == midi.count && second.response.midi_size == run.response.midi_size &&
           memcmp(second.response.midi, run.response.midi, run.response.midi_size) == 0);
    run_destroy(&second);
    run_destroy(&run);
}

/* At every onset the third pass has the first pass's notes but one, which is 12 semitones higher (or a unison with it split in two). */
static void test_octave(void) {
    static Midi midi;
    Run run;
    run_ok(PASSES_MELODY, LINES_HD, &run);
    read_response_midi(&run, &midi);
    size_t moved = 0;
    for (size_t i = 0; i < midi.count; i++) {
        const MidiNote *note = &midi.notes[i];
        if (note->channel == 9 || note->tick >= 32ul * WHOLE_TICKS) {
            continue;
        }
        /* the notes at the same onset, in pass 1 and 3 */
        int first[16], third[16];
        size_t first_count = 0, third_count = 0;
        bool seen = false;
        for (size_t j = 0; j < i; j++) {
            seen = seen || (midi.notes[j].tick == note->tick && midi.notes[j].channel != 9);
        }
        if (seen) {
            continue;
        }
        for (size_t j = 0; j < midi.count; j++) {
            const MidiNote *other = &midi.notes[j];
            if (other->channel == 9) {
                continue;
            }
            if (other->tick == note->tick && first_count < 16) {
                first[first_count++] = other->pitch;
            }
            if (other->tick == note->tick + 64ul * WHOLE_TICKS && third_count < 16) {
                third[third_count++] = other->pitch;
            }
        }
        /* a melody note on the same pitch as another voice is one note until it moves, so pass 3 may have one more */
        assert(third_count >= first_count && third_count <= first_count + 1);
        /* the notes of pass 1 that pass 3 does not have: at most one (the melody), whose octave above it has */
        size_t missing = 0;
        for (size_t a = 0; a < first_count; a++) {
            bool found = false;
            for (size_t b = 0; b < third_count; b++) {
                found = found || third[b] == first[a];
            }
            if (!found) {
                missing++;
                bool up = false;
                for (size_t b = 0; b < third_count; b++) {
                    up = up || third[b] == first[a] + 12;
                }
                assert(up);
            }
        }
        assert(missing <= 1);
        moved += missing;
    }
    assert(moved > 0);
    /* the second pass is the first */
    assert(count_notes(&midi, -1, 0, 32, 0) == count_notes(&midi, -1, 32, 64, 0));
    run_destroy(&run);
}

static void refused(const char *passes, const char *lines, const char *path) {
    Run run;
    char *text = request_text(passes, 1, lines);
    UrsatzStatus status = run_text(text, &run);
    if (status != URSATZ_ERR_REQUEST || strcmp(run.response.error.path, path) != 0) {
        fprintf(stderr, "passes %s: %s '%s' (%s), wanted %s\n", passes, test_status_name(status), run.response.error.message,
                run.response.error.path, path);
    }
    assert(status == URSATZ_ERR_REQUEST && strcmp(run.response.error.path, path) == 0);
    free(text);
    run_destroy(&run);
}

static void test_refusals(void) {
    refused("{\"count\": 1}", LINES_HD, "/request/passes/count");
    refused("{\"count\": 5}", LINES_HD, "/request/passes/count");
    refused("{\"count\": 3, \"dynamics\": [\"mp\", \"mf\"]}", LINES_HD, "/request/passes/dynamics");
    refused("{\"count\": 2, \"dynamics\": [\"mp\", \"loud\"]}", LINES_HD, "/request/passes/dynamics");
    refused("{\"count\": 2, \"lines\": [{\"line\": \"banana\"}]}", LINES_HD, "/request/passes/lines/0/line");
    refused("{\"count\": 2, \"lines\": [{\"line\": \"melody\", \"plays\": [3]}]}", LINES_HD, "/request/passes/lines/0/plays");
    refused("{\"count\": 3, \"lines\": [{\"line\": \"melody\", \"plays\": [1]}, {\"line\": \"bass\", \"plays\": [2, 2]}]}", LINES_HD,
            "/request/passes/lines/1/plays");
    refused("{\"count\": 3, \"lines\": [{\"line\": \"melody\", \"octave\": [0, 1]}]}", LINES_HD, "/request/passes/lines/0/octave");
    refused("{\"count\": 3, \"lines\": [{\"line\": \"melody\", \"octave\": [0, 1, 2]}]}", LINES_HD, "/request/passes/lines/0/octave");
    refused("{\"count\": 2, \"lines\": [{\"line\": \"drums\", \"octave\": [0, 1]}]}", LINES_HD, "/request/passes/lines/0/octave");
    refused("{\"count\": 2, \"extra\": 1}", LINES_HD, "/request/passes/extra");
    /* a line the loop does not have: no counter-melody was asked for */
    refused("{\"count\": 2, \"lines\": [{\"line\": \"counter-melody\", \"plays\": [2]}]}", LINES_HD, "/request/passes/lines/0/line");
    refused("{\"count\": 2, \"lines\": [{\"line\": \"inner-50\", \"plays\": [2]}]}", LINES_HD, "/request/passes/lines/0/line");

    /* a sized form has no passes to play */
    cJSON *request = cJSON_CreateObject();
    cJSON *piece = cJSON_CreateObject();
    assert(request && piece);
    assert(cJSON_AddStringToObject(piece, "schema", "ursatz-piece-request") && cJSON_AddNumberToObject(piece, "schema_version", 2) &&
           cJSON_AddStringToObject(piece, "form", "rounded-binary") && cJSON_AddStringToObject(piece, "key", "C") &&
           cJSON_AddStringToObject(piece, "mode", "major") && cJSON_AddStringToObject(piece, "meter", "4/4") &&
           cJSON_AddNullToObject(piece, "motive") && cJSON_AddNumberToObject(piece, "bars", 16) &&
           cJSON_AddItemToObject(piece, "passes", cJSON_Parse("{\"count\": 2}")));
    assert(cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", 1));
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    Run run;
    UrsatzStatus status = run_text(text, &run);
    assert(status == URSATZ_ERR_REQUEST && strcmp(run.response.error.path, "/request/passes") == 0 &&
           strstr(run.response.error.message, "passes play a game loop's body") != NULL);
    free(text);
    run_destroy(&run);
}

int main(void) {
    test_without_passes();
    test_three_passes();
    test_octave();
    test_refusals();
    return 0;
}
