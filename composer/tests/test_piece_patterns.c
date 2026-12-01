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
 * K11 accompaniment entries in piece requests and a section's own accompaniment (R-834, API 4.16):
 *   - a rounded binary with `accompaniment {"pattern": "michelle.pattern.arpeggio-eight"}` composes at seed 1, and the accompaniment constraint of
 *     every section of its plan is the entry;
 *   - a ternary piece of 12 bars in block chords whose overlay B takes `michelle.pattern.arpeggio-wave`: B's section and the inner voice spans
 *     inside it name the entry, A's and A return's are block;
 *   - a game loop whose body section `a` takes alberti: its plan section has it, the sections without one have none;
 *   - the refusals: `motive` in a section, a section accompaniment beside accents, beside the piece's voicing, on a returning overlay,
 *     an unknown id, and an accompaniment that is no object.
 */

#define ARPEGGIO_EIGHT "michelle.pattern.arpeggio-eight"
#define ARPEGGIO_WAVE "michelle.pattern.arpeggio-wave"

/* The piece request `body` (JSON text) wrapped for the API at seed 1; composed into *response, whose status is returned. */
static UrsatzStatus compose(const char *body, ComposerResponse *response) {
    cJSON *piece = cJSON_Parse(body);
    assert(piece != NULL);
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", 1) &&
           cJSON_AddFalseToObject(request, "check"));
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(text != NULL);
    UrsatzStatus status = composer_api_piece(test_context(), text, NULL, response);
    free(text);
    return status;
}

/* The accompaniment constraint of a plan node (a member `composer.constraints` of kind accompaniment), or NULL. */
static const cJSON *accompaniment_of(const cJSON *node) {
    const cJSON *constraints = test_json_member(test_json_member(node, "composer"), "constraints");
    const cJSON *constraint;
    cJSON_ArrayForEach(constraint, constraints) {
        const cJSON *kind = test_json_member(constraint, "kind");
        if (cJSON_IsString(kind) && strcmp(kind->valuestring, "accompaniment") == 0) {
            return constraint;
        }
    }
    return NULL;
}

/* The accompaniment constraint of the form's section labelled `label`, or NULL. */
static const cJSON *section_accompaniment(const cJSON *plan, const char *label) {
    const cJSON *section;
    cJSON_ArrayForEach(section, test_json_member(test_json_member(plan, "form"), "children")) {
        const cJSON *found = test_json_member(section, "label");
        if (cJSON_IsString(found) && strcmp(found->valuestring, label) == 0) {
            return accompaniment_of(section);
        }
    }
    return NULL;
}

static bool is_entry(const cJSON *constraint, const char *id) {
    const cJSON *pattern = constraint ? test_json_member(constraint, "pattern") : NULL;
    const cJSON *found = constraint ? test_json_member(constraint, "pattern_id") : NULL;
    return cJSON_IsString(pattern) && strcmp(pattern->valuestring, "entry") == 0 && cJSON_IsString(found) && strcmp(found->valuestring, id) == 0;
}

static bool is_word(const cJSON *constraint, const char *word) {
    const cJSON *pattern = constraint ? test_json_member(constraint, "pattern") : NULL;
    return cJSON_IsString(pattern) && strcmp(pattern->valuestring, word) == 0;
}

/* How many inner voice spans of the plan's texture carry the entry `id`. */
static size_t texture_spans_with(const cJSON *plan, const char *id) {
    size_t count = 0;
    const cJSON *span;
    cJSON_ArrayForEach(span, test_json_member(plan, "texture")) {
        count += is_entry(accompaniment_of(span), id) ? 1 : 0;
    }
    return count;
}

static cJSON *composed_plan(const char *body) {
    ComposerResponse response;
    UrsatzStatus status = compose(body, &response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "%s\n  %s: %s\n", body, response.error.path, response.error.message);
    }
    assert(status == URSATZ_OK && response.plan_json != NULL);
    cJSON *plan = cJSON_Parse(response.plan_json);
    assert(plan != NULL);
    composer_response_destroy(&response);
    return plan;
}

static void test_piece_pattern(void) {
    cJSON *plan = composed_plan("{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"rounded-binary\",\"key\":\"C\",\"material\":\"major\","
                                "\"meter\":\"4/4\",\"tempo\":96,\"accompaniment\":{\"pattern\":\"" ARPEGGIO_EIGHT "\"}}");
    size_t sections = 0;
    const cJSON *section;
    cJSON_ArrayForEach(section, test_json_member(test_json_member(plan, "form"), "children")) {
        const cJSON *constraint = accompaniment_of(section);
        if (constraint != NULL) {
            assert(is_entry(constraint, ARPEGGIO_EIGHT));
            sections++;
        }
    }
    assert(sections >= 2 && texture_spans_with(plan, ARPEGGIO_EIGHT) > 0);
    cJSON_Delete(plan);
}

static void test_overlay_pattern(void) {
    cJSON *plan = composed_plan("{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"ternary\",\"key\":\"C\",\"material\":\"major\","
                                "\"meter\":\"4/4\",\"tempo\":96,\"bars\":12,\"accompaniment\":{\"pattern\":\"block\"},"
                                "\"sections\":[{\"name\":\"B\",\"accompaniment\":{\"pattern\":\"" ARPEGGIO_WAVE "\"}}]}");
    assert(is_entry(section_accompaniment(plan, "B"), ARPEGGIO_WAVE));
    assert(is_word(section_accompaniment(plan, "A"), "block"));
    assert(texture_spans_with(plan, ARPEGGIO_WAVE) > 0);
    cJSON_Delete(plan);
}

/* The game loop of the fixture with the body section `a` given `accompaniment` (JSON text; NULL for none) and `extra` members added to it or the piece. */
static char *loop_body(const char *accompaniment, const char *section_member, const char *piece_member) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/piece/loop-and-ending.json", NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    assert(piece);
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "style", cJSON_CreateNull());
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "mode", cJSON_CreateString("major"));
    cJSON *section;
    cJSON_ArrayForEach(section, cJSON_GetObjectItemCaseSensitive(piece, "sections")) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(section, "id")->valuestring, "a") != 0) {
            continue;
        }
        if (accompaniment != NULL) {
            cJSON *parsed = cJSON_Parse(accompaniment);
            assert(parsed && cJSON_AddItemToObject(section, "accompaniment", parsed));
        }
        if (section_member != NULL) {
            cJSON *parsed = cJSON_Parse(section_member);
            assert(parsed && parsed->child);
            cJSON_AddItemToObject(section, parsed->child->string, cJSON_Duplicate(parsed->child, true));
            cJSON_Delete(parsed);
        }
    }
    if (piece_member != NULL) {
        cJSON *parsed = cJSON_Parse(piece_member);
        assert(parsed && parsed->child);
        cJSON_DeleteItemFromObjectCaseSensitive(piece, parsed->child->string);
        cJSON_AddItemToObject(piece, parsed->child->string, cJSON_Duplicate(parsed->child, true));
        cJSON_Delete(parsed);
    }
    char *printed = cJSON_PrintUnformatted(piece);
    cJSON_Delete(piece);
    assert(printed);
    return printed;
}

static void test_loop_pattern(void) {
    char *body = loop_body("{\"pattern\":\"alberti\"}", NULL, NULL);
    cJSON *plan = composed_plan(body);
    free(body);
    size_t albertis = 0, others = 0;
    const cJSON *section;
    cJSON_ArrayForEach(section, test_json_member(test_json_member(plan, "form"), "children")) {
        const cJSON *constraint = accompaniment_of(section);
        if (constraint == NULL) {
            others++;
        } else {
            assert(is_word(constraint, "alberti"));
            albertis++;
        }
    }
    assert(albertis == 1 && others >= 1); /* the body section has it; the piece gave no accompaniment of its own */
    cJSON_Delete(plan);

    /* a K11 entry on the section */
    body = loop_body("{\"pattern\":\"" ARPEGGIO_EIGHT "\"}", NULL, NULL);
    plan = composed_plan(body);
    free(body);
    assert(texture_spans_with(plan, ARPEGGIO_EIGHT) > 0);
    cJSON_Delete(plan);
}

static void expect_refused(const char *body, const char *path, const char *message) {
    ComposerResponse response;
    UrsatzStatus status = compose(body, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || strstr(response.error.message, message) == NULL) {
        fprintf(stderr, "%s\n  status %d, path '%s', message '%s'\n  expected '%s': '%s'\n", body, (int)status, response.error.path,
                response.error.message, path, message);
        assert(false);
    }
    composer_response_destroy(&response);
}

static char *ternary_with(const char *sections) {
    static char text[1024];
    snprintf(text, sizeof(text),
             "{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"ternary\",\"key\":\"C\",\"material\":\"major\",\"meter\":\"4/4\","
             "\"tempo\":96,\"bars\":12,\"sections\":%s}",
             sections);
    return text;
}

static void test_refusals(void) {
    /* a section's accompaniment is no motif */
    expect_refused(ternary_with("[{\"name\":\"B\",\"accompaniment\":{\"pattern\":\"motive\"}}]"), "/request/sections/0/accompaniment",
                   "cannot be a motif");
    char *body = loop_body("{\"pattern\":\"motive\"}", NULL, NULL);
    expect_refused(body, "/request/sections/1/accompaniment", "cannot be a motif");
    free(body);
    /* an unknown id, a value that is no object, and a pattern that is no text */
    expect_refused(ternary_with("[{\"name\":\"B\",\"accompaniment\":{\"pattern\":\"michelle.pattern.nosuch\"}}]"), "/request/sections/0/accompaniment",
                   "not an accompaniment pattern");
    expect_refused(ternary_with("[{\"name\":\"B\",\"accompaniment\":\"alberti\"}]"), "/request/sections/0/accompaniment", "must be null or");
    expect_refused(ternary_with("[{\"name\":\"B\",\"accompaniment\":{\"pattern\":4}}]"), "/request/sections/0/accompaniment/pattern", "must be a string");
    /* an overlay on a section that returns another */
    expect_refused(ternary_with("[{\"name\":\"A return\",\"accompaniment\":{\"pattern\":\"alberti\"}}]"), "/request/sections/0/fill",
                   "returns 'A'");
    /* beside accents: an accented section is written in hits */
    body = loop_body("{\"pattern\":\"alberti\"}", "{\"accents\":[\"0\",\"3/2\",\"3\"]}", NULL);
    expect_refused(body, "/request/sections/1/accompaniment", "accented section is written in hits");
    free(body);
    /* beside the piece's voicing */
    body = loop_body("{\"pattern\":\"alberti\"}", NULL, "{\"voicing\":\"satb\"}");
    expect_refused(body, "/request/sections/1/accompaniment", "voicing writes the inner voices");
    free(body);
}

int main(void) {
    test_piece_pattern();
    test_overlay_pattern();
    test_loop_pattern();
    test_refusals();
    puts("test_piece_patterns: all tests passed");
    return 0;
}
