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
 * The harmony line (R-818, R-820): the knight theme (fixtures/lines/knight.json) at seed 1 with `lines.harmony` below has a note of voice 31 for at
 * least 80 % of the melody notes, each below its melody note and more than 2 semitones above the bass then, none in parallel fifths or octaves with
 * the bass, the thirds and sixths over the notes at least 0.5, and the plan's melody, bass and voices 1 to 8 are those of the request without `lines`;
 * `above` puts every note above; `prefer sixths` gives more sixths than thirds; `break` [2] leaves no third or sixth in bar 2 and joins equal notes there;
 * `cadence` breaks the last bar; the plan's lines table; every refusal of the member. The requests and responses are written for the schema test.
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
    N melody[MAX_NOTES], bass[MAX_NOTES], line[MAX_NOTES];
    size_t melody_count, bass_count, line_count;
} Result;

static void compose(const char *lines, Result *out) {
    char *request = request_text(1, lines);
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
    out->line_count = trim(out->line, collect(out->plan, "texture", "inner_voice", 31, out->line), end);
    free(request);
}

static void release(Result *result) {
    cJSON_Delete(result->plan);
    cJSON_Delete(result->document);
    composer_response_destroy(&result->response);
}

/* The span entries of the plan's texture of the bass and the voices 1 to 8, as one array to compare. */
static cJSON *base_texture(const cJSON *plan) {
    cJSON *kept = cJSON_CreateArray();
    const cJSON *span;
    cJSON_ArrayForEach(span, test_json_member(plan, "texture")) {
        int voice = test_json_member(test_json_member(span, "composer"), "voice")->valueint;
        if (voice >= 0 && voice <= 8) {
            cJSON_AddItemToArray(kept, cJSON_Duplicate(span, true));
        }
    }
    return kept;
}

static const cJSON *report_of(const Result *result) {
    const cJSON *lines = test_json_member(result->document, "lines");
    assert(cJSON_IsArray(lines) && cJSON_GetArraySize(lines) == 1);
    return test_json_member(test_json_member(cJSON_GetArrayItem(lines, 0), "harmony"), "notes") ? test_json_member(cJSON_GetArrayItem(lines, 0), "harmony") : NULL;
}

static size_t number(const cJSON *report, const char *name) {
    return (size_t)test_json_member(report, name)->valueint;
}

static size_t melody_in_bar(const Result *result, int bar) {
    size_t n = 0;
    for (size_t i = 0; i < result->melody_count; i++) {
        n += result->melody[i].on >= bar - 1 - 1e-9 && result->melody[i].on < bar - 1e-9;
    }
    return n;
}

static void test_below(void) {
    Result plain, lined;
    compose(NULL, &plain);
    compose("{\"harmony\": {\"side\": \"below\"}}", &lined);
    /* the melody, the bass and voices 1 to 8 are those of the request without lines */
    assert(cJSON_Compare(test_json_member(plain.plan, "melody"), test_json_member(lined.plan, "melody"), true));
    cJSON *a = base_texture(plain.plan), *b = base_texture(lined.plan);
    assert(cJSON_GetArraySize(a) > 0 && cJSON_Compare(a, b, true));
    cJSON_Delete(a);
    cJSON_Delete(b);
    assert(plain.line_count == 0 && lined.line_count > 0);
    assert(lined.melody_count > 20 && lined.line_count * 10 >= lined.melody_count * 8);
    for (size_t i = 0; i < lined.line_count; i++) {
        int melody, bass;
        assert(sounding(lined.melody, lined.melody_count, lined.line[i].on, &melody) && melody > lined.line[i].midi);
        if (sounding(lined.bass, lined.bass_count, lined.line[i].on, &bass)) {
            assert(lined.line[i].midi > bass + 2);
        }
    }
    for (size_t i = 1; i < lined.line_count; i++) {
        int b0, b1;
        if (sounding(lined.bass, lined.bass_count, lined.line[i - 1].on, &b0) && sounding(lined.bass, lined.bass_count, lined.line[i].on, &b1) && b0 != b1) {
            assert(!(perfect(b0, lined.line[i - 1].midi) && perfect(b1, lined.line[i].midi) && mod12(b0 - lined.line[i - 1].midi) == mod12(b1 - lined.line[i].midi)));
        }
    }
    const cJSON *report = report_of(&lined);
    size_t notes = number(report, "notes");
    assert(notes == lined.melody_count && (number(report, "thirds") + number(report, "sixths")) * 2 >= notes);
    assert(number(report, "thirds") + number(report, "sixths") + number(report, "held") + number(report, "chord") + number(report, "rests") == notes);
    /* the plan's lines table */
    const cJSON *table = test_json_member(lined.plan, "lines");
    assert(cJSON_GetArraySize(table) == 1);
    const cJSON *row = cJSON_GetArrayItem(table, 0);
    assert(test_json_member(row, "voice")->valueint == 31 && strcmp(test_json_member(row, "role")->valuestring, "harmony-line") == 0 &&
           strcmp(test_json_member(row, "name")->valuestring, "harmony line") == 0);
    assert(test_json_member(plain.plan, "lines") == NULL);
    char *request = request_text(1, "{\"harmony\": {\"side\": \"below\"}}");
    test_write_text("api_theme_request_harmony.json", request);
    test_write_text("api_theme_response_harmony.json", lined.response.json);
    free(request);
    release(&plain);
    release(&lined);
}

static void test_above(void) {
    Result above;
    compose("{\"harmony\": {\"side\": \"above\"}}", &above);
    assert(above.line_count > 0);
    for (size_t i = 0; i < above.line_count; i++) {
        int melody;
        assert(sounding(above.melody, above.melody_count, above.line[i].on, &melody) && melody < above.line[i].midi);
    }
    const cJSON *report = report_of(&above);
    assert((number(report, "thirds") + number(report, "sixths")) * 20 >= number(report, "notes") * 11); /* at least 0.55 */
    release(&above);
}

static void test_prefer_sixths(void) {
    Result thirds, sixths;
    compose("{\"harmony\": {\"prefer\": \"thirds\"}}", &thirds);
    compose("{\"harmony\": {\"prefer\": \"sixths\"}}", &sixths);
    const cJSON *t = report_of(&thirds), *s = report_of(&sixths);
    assert(number(s, "sixths") > number(s, "thirds") && number(t, "thirds") >= number(t, "sixths") && number(s, "sixths") > number(t, "sixths"));
    release(&thirds);
    release(&sixths);
}

static void test_breaks(void) {
    Result plain, broken, cadence;
    compose("{\"harmony\": {}}", &plain);
    compose("{\"harmony\": {\"break\": [2]}}", &broken);
    compose("{\"harmony\": {\"break\": [\"cadence\"]}}", &cadence);
    size_t bar2 = melody_in_bar(&broken, 2);
    const cJSON *p = report_of(&plain), *b = report_of(&broken);
    assert(bar2 > 0 && number(b, "held") + number(b, "chord") + number(b, "rests") >= bar2);
    assert(number(b, "thirds") + number(b, "sixths") + bar2 <= number(p, "thirds") + number(p, "sixths") + number(p, "held") + number(p, "chord") + number(p, "rests") +
                                                                   0 + (number(b, "notes") - number(p, "notes")));
    /* in bar 2 no two notes in a row are equal and meet (they joined) */
    for (size_t i = 1; i < broken.line_count; i++) {
        bool in_bar_2 = broken.line[i].on >= 1 - 1e-9 && broken.line[i].on < 2 - 1e-9;
        bool meets = fabs(broken.line[i - 1].on + broken.line[i - 1].duration - broken.line[i].on) < 1e-9;
        assert(!(in_bar_2 && meets && broken.line[i - 1].midi == broken.line[i].midi));
    }
    /* the cadence breaks the last bar of each phrase: the last bar of the theme is answered by no third or sixth */
    const cJSON *c = report_of(&cadence);
    size_t last = melody_in_bar(&cadence, 8);
    assert(last > 0 && number(c, "held") + number(c, "chord") + number(c, "rests") >= last);
    assert(number(c, "thirds") + number(c, "sixths") < number(p, "thirds") + number(p, "sixths"));
    release(&plain);
    release(&broken);
    release(&cadence);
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
    expect_refused("5", "/lines", "an object");
    expect_refused("{\"harmony\": 5}", "/lines/harmony", "null or");
    expect_refused("{\"harmony\": {\"side\": \"left\"}}", "/lines/harmony/side", "below");
    expect_refused("{\"harmony\": {\"prefer\": \"fourths\"}}", "/lines/harmony/prefer", "thirds");
    expect_refused("{\"harmony\": {\"break\": [\"x\"]}}", "/lines/harmony/break/0", "cadence");
    expect_refused("{\"harmony\": {\"break\": [0]}}", "/lines/harmony/break/0", "from 1");
    expect_refused("{\"harmony\": {\"break\": [1.5]}}", "/lines/harmony/break/0", "from 1");
    expect_refused("{\"harmony\": {\"break\": 3}}", "/lines/harmony/break", "list");
    expect_refused("{\"harmony\": {\"x\": 1}}", "/lines/harmony/x", "side, prefer and break");
    expect_refused("{\"echo\": {}}", "/lines/echo", "lines takes harmony, counter_melody, layers and drums");
    char many[512] = "{\"harmony\": {\"break\": [1";
    for (int i = 2; i <= 33; i++) {
        snprintf(many + strlen(many), sizeof(many) - strlen(many), ",%d", i);
    }
    strcat(many, "]}}");
    expect_refused(many, "/lines/harmony/break", "at most 32");
    /* a null harmony and an empty lines write nothing */
    Result none;
    compose("{\"harmony\": null}", &none);
    assert(none.line_count == 0 && test_json_member(none.plan, "lines") == NULL);
    release(&none);
}

int main(void) {
    test_below();
    test_above();
    test_prefer_sixths();
    test_breaks();
    test_refusals();
    puts("test_harmony_line: all tests passed");
    return 0;
}
