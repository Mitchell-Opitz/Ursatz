#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * A motif assigned to a piece section (R-811): a free phrase of a game loop (a body section of 6 bars with no theme form) that has a motive of its own is
 * made from it, not from the piece's basic motive m0; a section with none keeps m0. And the loop row of a section filled by a blueprint answers fill
 * "blueprint" (the response is written for the schema test).
 */

#define BAR(n) ((double)(n))

static cJSON *parse_fixture(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/piece/%s", COMPOSER_FIXTURE_DIR, name);
    char *text = test_must_read_file(path, NULL);
    cJSON *document = cJSON_Parse(text);
    free(text);
    assert(document);
    return document;
}

static char *request_text(cJSON *piece, unsigned seed) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", seed));
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(text);
    return text;
}

/* The pitch classes of the first `count` melody notes that start in the whole-note interval [from, from + 1), in order of onset. */
static size_t first_pitch_classes(const cJSON *plan, double from, int *out, size_t count) {
    double onsets[64];
    int pitches[64];
    size_t found = 0;
    const cJSON *span = NULL;
    cJSON_ArrayForEach(span, cJSON_GetObjectItemCaseSensitive(plan, "melody")) {
        const cJSON *start = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(span, "span"), "start");
        double base = cJSON_GetObjectItemCaseSensitive(start, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(start, "den")->valuedouble;
        const cJSON *notes = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(span, "composer"), "payload"), "notes");
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, notes) {
            const cJSON *offset = cJSON_GetObjectItemCaseSensitive(note, "offset");
            double at = base + cJSON_GetObjectItemCaseSensitive(offset, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(offset, "den")->valuedouble;
            if (at >= from - 1e-9 && at < from + 1.0 - 1e-9 && found < 64) {
                onsets[found] = at;
                pitches[found++] = cJSON_GetObjectItemCaseSensitive(note, "midi_pitch")->valueint;
            }
        }
    }
    for (size_t i = 0; i < found; i++) {
        for (size_t j = i + 1; j < found; j++) {
            if (onsets[j] < onsets[i]) {
                double t = onsets[i];
                onsets[i] = onsets[j];
                onsets[j] = t;
                int p = pitches[i];
                pitches[i] = pitches[j];
                pitches[j] = p;
            }
        }
    }
    for (size_t i = 0; i < found && i < count; i++) {
        out[i] = pitches[i] % 12;
    }
    return found < count ? found : count;
}

/* Composes the piece at the seed; the plan of the response in *plan (the caller deletes it). */
static void compose(cJSON *piece, unsigned seed, cJSON **plan) {
    char *text = request_text(piece, seed);
    ComposerResponse response;
    UrsatzStatus status = composer_api_piece(test_context(), text, NULL, &response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "seed %u refused at '%s': %s\n", seed, response.error.path, response.error.message);
    }
    assert(status == URSATZ_OK && response.plan_json);
    *plan = cJSON_Parse(response.plan_json);
    assert(*plan);
    composer_response_destroy(&response);
    free(text);
}

/* Section b (6 bars, from bar 9) is made from its own motive G A-flat G, section c (from bar 15) from the piece's basic motive C E-flat G. */
static void test_own_motive(void) {
    for (unsigned seed = 1; seed <= 10; seed++) {
        cJSON *plan = NULL;
        compose(parse_fixture("free-own-motive.json"), seed, &plan);
        int b[3] = {-1, -1, -1};
        int c[3] = {-1, -1, -1};
        assert(first_pitch_classes(plan, BAR(8), b, 3) == 3 && first_pitch_classes(plan, BAR(14), c, 3) == 3);
        if (b[0] != 7 || b[1] != 8 || b[2] != 7 || c[0] != 0 || c[1] != 3 || c[2] != 7) {
            fprintf(stderr, "seed %u: section b starts %d %d %d, section c %d %d %d\n", seed, b[0], b[1], b[2], c[0], c[1], c[2]);
        }
        assert(b[0] == 7 && b[1] == 8 && b[2] == 7);
        assert(c[0] == 0 && c[1] == 3 && c[2] == 7);
        cJSON_Delete(plan);
    }
}

/* A section whose motive is the piece's basic motive composes from it, as it did without the motive being a sibling of m0. */
static void test_basic_motive_as_own(void) {
    cJSON *piece = parse_fixture("free-own-motive.json");
    cJSON *b = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(piece, "sections"), 1);
    cJSON *motive = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(b, "fill"), "motive");
    cJSON_ReplaceItemInObjectCaseSensitive(motive, "degrees", cJSON_CreateString("1:e 3:e 5:e 3:e 1:q 5:q"));
    cJSON *plan = NULL;
    compose(piece, 1, &plan);
    int pitch_classes[3] = {-1, -1, -1};
    assert(first_pitch_classes(plan, BAR(8), pitch_classes, 3) == 3);
    assert(pitch_classes[0] == 0 && pitch_classes[1] == 3 && pitch_classes[2] == 7);
    cJSON_Delete(plan);
}

/* A loop whose section b is filled by a blueprint answers fill "blueprint" in its row, and the response satisfies the schema (test_api_schema). */
static void test_blueprint_row(void) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/theme/blueprint-sentence.json", NULL);
    cJSON *theme = cJSON_Parse(text);
    free(text);
    assert(theme);
    cJSON *blueprint = cJSON_DetachItemFromObjectCaseSensitive(theme, "blueprint");
    cJSON_Delete(theme);
    assert(blueprint);
    cJSON_DeleteItemFromObjectCaseSensitive(blueprint, "climax");
    cJSON_DeleteItemFromObjectCaseSensitive(blueprint, "accompaniment");
    cJSON *piece = cJSON_Parse(
        "{\"schema\":\"ursatz-piece-request\",\"schema_version\":1,\"key\":\"C\",\"material\":\"major\",\"meter\":\"4/4\",\"motive\":null,\"sections\":["
        "{\"id\":\"a\",\"role\":\"body\",\"letter\":\"A\",\"bars\":8,\"fill\":{\"kind\":\"motif\",\"motive\":{\"degrees\":\"1:e 3:e 5:e 3:e 1:q 5:q\","
        "\"pickup\":\"0\",\"role\":\"melodic\"},\"into\":\"sentence\"}},"
        "{\"id\":\"b\",\"role\":\"body\",\"letter\":\"B\",\"bars\":8,\"fill\":{\"kind\":\"blueprint\",\"into\":\"sentence\"}}]}");
    assert(piece);
    cJSON *fill = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(piece, "sections"), 1), "fill");
    assert(cJSON_AddItemToObject(fill, "blueprint", blueprint));
    char *request = request_text(piece, 1);
    ComposerResponse response;
    UrsatzStatus status = composer_api_piece(test_context(), request, NULL, &response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", response.error.path, response.error.message);
    }
    assert(status == URSATZ_OK);
    cJSON *document = cJSON_Parse(response.json);
    assert(document);
    const cJSON *rows = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(document, "versions"), "loop"), "sections");
    const cJSON *row = cJSON_GetArrayItem(rows, 1);
    assert(row && strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, "b") == 0);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(row, "fill")->valuestring, "blueprint") == 0);
    test_write_text("api_piece_response_section-blueprint.json", response.json);
    cJSON_Delete(document);
    composer_response_destroy(&response);
    free(request);
}

int main(void) {
    test_own_motive();
    test_basic_motive_as_own();
    test_blueprint_row();
    return 0;
}
