#include <assert.h>
#include <math.h>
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
 * The counter-melody (R-821): the knight theme (fixtures/lines/knight.json) with `lines.counter_melody` below at seeds 1 to 3 writes voice 32 with rests
 * at most half the onsets, every note on a beat making a unison, third, fifth or sixth with the melody (mod 12), every note below the melody and above the
 * bass sounding then, and no parallel fifths or octaves with the melody or the bass; seed 1 twice gives the same notes; `above` puts every note above, with rests
 * at most 15 %; with `harmony` too both voices 31 and 32 are written and the melody is unchanged; the refusals. The request and response are written for the
 * schema test.
 */

#define KNIGHT COMPOSER_FIXTURE_DIR "/lines/knight.json"

typedef struct {
    double on, duration;
    int midi;
} N;

#define MAX_NOTES 512

static double rational(const cJSON *item) {
    return test_json_member(item, "num")->valuedouble / test_json_member(item, "den")->valuedouble;
}

/* The notes of the plan's spans of a lane (and voice, or -1 for any), in time order. */
static size_t collect(const cJSON *plan, const char *section, const char *lane, int voice, N *out) {
    size_t count = 0;
    const cJSON *span;
    cJSON_ArrayForEach(span, test_json_member(plan, section)) {
        const cJSON *composer = test_json_member(span, "composer");
        if (strcmp(test_json_member(composer, "lane")->valuestring, lane) != 0 ||
            (voice >= 0 && test_json_member(composer, "voice")->valueint != voice)) {
            continue;
        }
        double start = rational(test_json_member(test_json_member(span, "span"), "start"));
        const cJSON *note;
        cJSON_ArrayForEach(note, test_json_member(test_json_member(composer, "payload"), "notes")) {
            assert(count < MAX_NOTES);
            out[count++] = (N){start + rational(test_json_member(note, "offset")), rational(test_json_member(note, "duration")),
                               test_json_member(note, "midi_pitch")->valueint};
        }
    }
    for (size_t i = 1; i < count; i++) {
        for (size_t j = i; j > 0 && out[j - 1].on > out[j].on; j--) {
            N swap = out[j];
            out[j] = out[j - 1];
            out[j - 1] = swap;
        }
    }
    return count;
}

/* The notes that start before `end`. */
static size_t trim(N *notes, size_t count, double end) {
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on < end - 1e-9) {
            notes[kept++] = notes[i];
        }
    }
    return kept;
}

static bool sounding(const N *notes, size_t count, double at, int *midi) {
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on <= at + 1e-9 && at < notes[i].on + notes[i].duration - 1e-9) {
            *midi = notes[i].midi;
            return true;
        }
    }
    return false;
}

static int mod12(int value) {
    return ((value % 12) + 12) % 12;
}

static bool perfect(int a, int b) {
    return mod12(a - b) == 0 || mod12(a - b) == 7;
}

static char *request_text(unsigned seed, const char *lines) {
    char *text = test_must_read_file(KNIGHT, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request && cJSON_AddNumberToObject(request, "seed", seed));
    if (lines != NULL) {
        cJSON *parsed = cJSON_Parse(lines);
        assert(parsed && cJSON_AddItemToObject(request, "lines", parsed));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    return printed;
}

typedef struct {
    ComposerResponse response;
    cJSON *plan;
    cJSON *document;
    N melody[MAX_NOTES], bass[MAX_NOTES], line[MAX_NOTES], harmony[MAX_NOTES];
    size_t melody_count, bass_count, line_count, harmony_count;
} Result;

static void compose(unsigned seed, const char *lines, Result *out) {
    char *request = request_text(seed, lines);
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &out->response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "theme: %s at %s\n", out->response.error.message, out->response.error.path);
    }
    assert(status == URSATZ_OK);
    out->plan = cJSON_Parse(out->response.plan_json);
    out->document = cJSON_Parse(out->response.json);
    /* the theme is the first section of the form: the material the plan carries after it is not part of the piece */
    const cJSON *section = cJSON_GetArrayItem(test_json_member(test_json_member(out->plan, "form"), "children"), 0);
    double end = rational(test_json_member(test_json_member(section, "span"), "end"));
    out->melody_count = trim(out->melody, collect(out->plan, "melody", "melody", -1, out->melody), end);
    out->bass_count = trim(out->bass, collect(out->plan, "texture", "bass", -1, out->bass), end);
    out->line_count = trim(out->line, collect(out->plan, "texture", "inner_voice", 32, out->line), end);
    out->harmony_count = trim(out->harmony, collect(out->plan, "texture", "inner_voice", 31, out->harmony), end);
    free(request);
}

static void release(Result *result) {
    cJSON_Delete(result->plan);
    cJSON_Delete(result->document);
    composer_response_destroy(&result->response);
}

static const cJSON *report_of(const Result *result) {
    const cJSON *lines = test_json_member(result->document, "lines");
    assert(cJSON_IsArray(lines) && cJSON_GetArraySize(lines) == 1);
    return test_json_member(cJSON_GetArrayItem(lines, 0), "counter_melody");
}

static size_t number(const cJSON *report, const char *name) {
    return (size_t)test_json_member(report, name)->valueint;
}

/* On a beat of a 4/4 theme: the onset is a multiple of a quarter. */
static bool on_beat(double on) {
    return fabs(on * 4 - round(on * 4)) < 1e-9;
}

static void check_voice(const Result *r, bool below, double max_rest_share) {
    assert(r->line_count > 0);
    const cJSON *report = report_of(r);
    assert(number(report, "notes") >= r->line_count && number(report, "rests") <= number(report, "onsets") * max_rest_share + 1e-9);
    for (size_t i = 0; i < r->line_count; i++) {
        int melody, bass;
        bool has_melody = sounding(r->melody, r->melody_count, r->line[i].on, &melody);
        if (has_melody) {
            assert(below ? melody > r->line[i].midi : melody < r->line[i].midi);
        }
        if (sounding(r->bass, r->bass_count, r->line[i].on, &bass)) {
            assert(r->line[i].midi > bass);
        }
        if (has_melody && on_beat(r->line[i].on)) {
            int interval = abs(melody - r->line[i].midi) % 12;
            assert(interval == 0 || interval == 3 || interval == 4 || interval == 7 || interval == 8 || interval == 9);
        }
    }
    for (size_t i = 1; i < r->line_count; i++) {
        int m0, m1, b0, b1;
        if (sounding(r->melody, r->melody_count, r->line[i - 1].on, &m0) && sounding(r->melody, r->melody_count, r->line[i].on, &m1) && m0 != m1) {
            assert(!(perfect(m0, r->line[i - 1].midi) && perfect(m1, r->line[i].midi) && mod12(m0 - r->line[i - 1].midi) == mod12(m1 - r->line[i].midi)));
        }
        if (sounding(r->bass, r->bass_count, r->line[i - 1].on, &b0) && sounding(r->bass, r->bass_count, r->line[i].on, &b1) && b0 != b1) {
            assert(!(perfect(b0, r->line[i - 1].midi) && perfect(b1, r->line[i].midi) && mod12(b0 - r->line[i - 1].midi) == mod12(b1 - r->line[i].midi)));
        }
    }
}

static void test_below(void) {
    for (unsigned seed = 1; seed <= 3; seed++) {
        Result r;
        compose(seed, "{\"counter_melody\": {\"side\": \"below\"}}", &r);
        check_voice(&r, true, 0.5);
        const cJSON *table = test_json_member(r.plan, "lines");
        assert(cJSON_GetArraySize(table) == 1 && test_json_member(cJSON_GetArrayItem(table, 0), "voice")->valueint == 32 &&
               strcmp(test_json_member(cJSON_GetArrayItem(table, 0), "role")->valuestring, "counter-melody") == 0 &&
               strcmp(test_json_member(cJSON_GetArrayItem(table, 0), "name")->valuestring, "counter-melody") == 0);
        if (seed == 1) {
            Result again;
            compose(1, "{\"counter_melody\": {\"side\": \"below\"}}", &again);
            assert(again.line_count == r.line_count);
            for (size_t i = 0; i < r.line_count; i++) {
                assert(again.line[i].on == r.line[i].on && again.line[i].duration == r.line[i].duration && again.line[i].midi == r.line[i].midi);
            }
            char *request = request_text(1, "{\"counter_melody\": {\"side\": \"below\"}}");
            test_write_text("api_theme_request_counter_melody.json", request);
            test_write_text("api_theme_response_counter_melody.json", r.response.json);
            free(request);
            release(&again);
        }
        release(&r);
    }
}

static void test_above(void) {
    Result r;
    compose(1, "{\"counter_melody\": {\"side\": \"above\"}}", &r);
    check_voice(&r, false, 0.15);
    release(&r);
}

static void test_with_harmony(void) {
    Result plain, both;
    compose(1, NULL, &plain);
    compose(1, "{\"harmony\": {}, \"counter_melody\": {}}", &both);
    assert(both.harmony_count > 0 && both.line_count > 0);
    assert(cJSON_Compare(test_json_member(plain.plan, "melody"), test_json_member(both.plan, "melody"), true));
    assert(cJSON_GetArraySize(test_json_member(both.plan, "lines")) == 2);
    const cJSON *entry = cJSON_GetArrayItem(test_json_member(both.document, "lines"), 0);
    assert(test_json_member(entry, "harmony") != NULL && test_json_member(entry, "counter_melody") != NULL);
    release(&plain);
    release(&both);
}

static void expect_refused(const char *lines, const char *path, const char *message_part) {
    char *request = request_text(1, lines);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || strstr(response.error.message, message_part) == NULL) {
        fprintf(stderr, "%s: status %d, path '%s', message '%s'\n", lines, (int)status, response.error.path, response.error.message);
        assert(false);
    }
    composer_response_destroy(&response);
    free(request);
}

static void test_refusals(void) {
    expect_refused("{\"counter_melody\": 5}", "/lines/counter_melody", "null or");
    expect_refused("{\"counter_melody\": {\"side\": \"left\"}}", "/lines/counter_melody/side", "below");
    expect_refused("{\"counter_melody\": {\"x\": 1}}", "/lines/counter_melody/x", "takes side");
    Result none;
    compose(1, "{\"counter_melody\": null}", &none);
    assert(none.line_count == 0 && test_json_member(none.plan, "lines") == NULL);
    release(&none);
}

int main(void) {
    test_below();
    test_above();
    test_with_harmony();
    test_refusals();
    puts("test_counter_melody: all tests passed");
    return 0;
}
