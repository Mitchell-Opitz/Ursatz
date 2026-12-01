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
 * Accompaniment layers (R-822): the knight theme with `lines.layers` [block chords, arpeggio-eight arpeggio, octave-pulse bass] at seeds 1 to 3: voices 1 to 8 hold the
 * chords layer and 11 to 18 the arpeggio, each sounding in at least as many bars as the theme's own accompaniment does at that seed without `lines`, less
 * one; every arpeggio note from 43 to 72; the bass has more notes than without layers and a note of the figured bass on an original bass note's onset is that note; the
 * lines table; the melody unchanged; layers beside a voicing, two chords layers and a rhythm entry are refused.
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
    N melody[MAX_NOTES], bass[MAX_NOTES];
    size_t melody_count, bass_count;
    double end;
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
    out->end = end;
    free(request);
}

static void release(Result *result) {
    cJSON_Delete(result->plan);
    cJSON_Delete(result->document);
    composer_response_destroy(&result->response);
}

/* The bars (from 1) of the theme with a note of the inner voices from..to. */
static size_t bars_of_voices(const Result *r, int from, int to) {
    bool bars[64] = {false};
    N notes[MAX_NOTES];
    for (int v = from; v <= to; v++) {
        size_t n = trim(notes, collect(r->plan, "texture", "inner_voice", v, notes), r->end);
        for (size_t i = 0; i < n; i++) {
            bars[(int)floor(notes[i].on + 1e-9)] = true;
        }
    }
    size_t count = 0;
    for (int i = 0; i < 64; i++) {
        count += bars[i];
    }
    return count;
}

static size_t notes_of_voices(const Result *r, int from, int to) {
    size_t total = 0;
    N notes[MAX_NOTES];
    for (int v = from; v <= to; v++) {
        total += trim(notes, collect(r->plan, "texture", "inner_voice", v, notes), r->end);
    }
    return total;
}

#define LAYERS \
    "{\"layers\": [{\"pattern\": \"schoenberg.pattern.block\", \"layer\": \"chords\"}, " \
    "{\"pattern\": \"michelle.pattern.arpeggio-eight\", \"layer\": \"arpeggio\"}, \"michelle.pattern.octave-pulse\"]}"

static void test_layers(void) {
    for (unsigned seed = 1; seed <= 3; seed++) {
        Result plain, layered;
        compose(seed, NULL, &plain);
        compose(seed, LAYERS, &layered);
        size_t own = bars_of_voices(&plain, 1, 8);
        assert(own > 0);
        assert(bars_of_voices(&layered, 1, 8) + 1 >= own && bars_of_voices(&layered, 11, 18) + 1 >= own);
        assert(notes_of_voices(&layered, 1, 8) > 0 && notes_of_voices(&layered, 11, 18) > 0);
        N arpeggio[MAX_NOTES];
        for (int v = 11; v <= 18; v++) {
            size_t n = collect(layered.plan, "texture", "inner_voice", v, arpeggio);
            for (size_t i = 0; i < n; i++) {
                assert(arpeggio[i].midi >= 43 && arpeggio[i].midi <= 72);
            }
        }
        /* the figured bass has more notes, and where it sounds on the onset of an original bass note it is that note */
        assert(layered.bass_count > plain.bass_count);
        for (size_t i = 0; i < plain.bass_count; i++) {
            for (size_t j = 0; j < layered.bass_count; j++) {
                if (fabs(layered.bass[j].on - plain.bass[i].on) < 1e-9) {
                    assert(layered.bass[j].midi == plain.bass[i].midi);
                }
            }
        }
        /* the melody is unchanged (its span ids are renumbered when spans are removed, so the notes are compared) */
        assert(plain.melody_count == layered.melody_count);
        for (size_t i = 0; i < plain.melody_count; i++) {
            assert(plain.melody[i].on == layered.melody[i].on && plain.melody[i].duration == layered.melody[i].duration &&
                   plain.melody[i].midi == layered.melody[i].midi);
        }
        /* the lines table: the chords layer's voices, the arpeggio's, named by the entries */
        const cJSON *table = test_json_member(layered.plan, "lines");
        assert(cJSON_GetArraySize(table) >= 2);
        const cJSON *first = cJSON_GetArrayItem(table, 0);
        assert(test_json_member(first, "voice")->valueint == 1 && strcmp(test_json_member(first, "role")->valuestring, "chords") == 0 &&
               strcmp(test_json_member(first, "name")->valuestring, "block chords") == 0);
        bool arpeggio_row = false;
        const cJSON *row;
        cJSON_ArrayForEach(row, table) {
            if (test_json_member(row, "voice")->valueint == 11) {
                arpeggio_row = strcmp(test_json_member(row, "role")->valuestring, "accompaniment") == 0 &&
                               strcmp(test_json_member(row, "name")->valuestring, "eight-note arpeggio") == 0;
            }
        }
        assert(arpeggio_row);
        const cJSON *entry = cJSON_GetArrayItem(test_json_member(layered.document, "lines"), 0);
        const cJSON *layers = test_json_member(entry, "layers");
        assert(cJSON_GetArraySize(layers) == 3 && strcmp(test_json_member(cJSON_GetArrayItem(layers, 2), "layer")->valuestring, "bass") == 0);
        if (seed == 1) {
            char *request = request_text(1, LAYERS);
            test_write_text("api_theme_request_layers.json", request);
            test_write_text("api_theme_response_layers.json", layered.response.json);
            free(request);
        }
        release(&plain);
        release(&layered);
    }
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
    expect_refused("{\"layers\": 5}", "/lines/layers", "1 to 4");
    expect_refused("{\"layers\": []}", "/lines/layers", "1 to 4");
    expect_refused("{\"layers\": [\"michelle.pattern.run-eight\"]}", "/lines/layers/0", "not a K11 accompaniment entry");
    expect_refused("{\"layers\": [\"nobody.pattern.none\"]}", "/lines/layers/0", "not a K11 accompaniment entry");
    expect_refused("{\"layers\": [\"schoenberg.pattern.block\", {\"pattern\": \"michelle.pattern.ostinato\", \"layer\": \"chords\"}]}", "/lines/layers/1",
                   "same layer");
    expect_refused("{\"layers\": [{\"pattern\": \"schoenberg.pattern.block\", \"layer\": \"drone\"}]}", "/lines/layers/0", "chords");
    expect_refused("{\"layers\": [{\"pattern\": \"schoenberg.pattern.block\", \"x\": 1}]}", "/lines/layers/0", "pattern and layer");
    /* layers replace the accompaniment: a voicing writes a chorale */
    char *text = test_must_read_file(KNIGHT, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    cJSON_DeleteItemFromObjectCaseSensitive(request, "accompaniment");
    assert(cJSON_AddStringToObject(request, "voicing", "satb") && cJSON_AddNumberToObject(request, "seed", 1));
    cJSON *lines = cJSON_Parse(LAYERS);
    assert(cJSON_AddItemToObject(request, "lines", lines));
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), printed, NULL, &response);
    assert(status == URSATZ_ERR_REQUEST && strcmp(response.error.path, "/lines/layers") == 0 &&
           strstr(response.error.message, "layers replace the accompaniment; voicing writes a chorale") != NULL);
    composer_response_destroy(&response);
    free(printed);
}

int main(void) {
    test_layers();
    test_refusals();
    puts("test_lines_layers: all tests passed");
    return 0;
}
