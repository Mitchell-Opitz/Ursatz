#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <plan/plan.h>
#include <plan/plan_json.h>
#include <plan/plan_lanes.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * Preferences in a piece request (R-801): the request's `preferences` take the settings a theme takes (melody, development, harmony, texture), a section's own
 * `preferences` the melody and development groups for that section alone. A request without them is as it was, the groups of a theme that a piece has no use for
 * (candidates, critic, blueprint) are refused, and the response echoes what was given and nothing else.
 */

static unsigned SEED = 2;

static cJSON *loop_request(void) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/piece/loop-and-ending.json", NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    assert(piece);
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "style", cJSON_CreateNull());
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "mode", cJSON_CreateString("major"));
    return piece;
}

static cJSON *section_named(cJSON *piece, const char *id) {
    cJSON *section = NULL;
    cJSON_ArrayForEach(section, cJSON_GetObjectItemCaseSensitive(piece, "sections")) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(section, "id")->valuestring, id) == 0) {
            return section;
        }
    }
    assert(false);
    return NULL;
}

/* Gives the member of a JSON text, parsed. */
static cJSON *json_of(const char *text) {
    cJSON *parsed = cJSON_Parse(text);
    assert(parsed);
    return parsed;
}

typedef struct {
    UrsatzStatus status;
    char path[128];
    char message[512];
    cJSON *document;
    Plan *plan;
    char *plan_json;
} Run;

static Run compose(cJSON *piece) {
    Run run;
    memset(&run, 0, sizeof(run));
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", SEED));
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    memset(&response, 0, sizeof(response));
    run.status = composer_api_piece(test_context(), text, NULL, &response);
    free(text);
    if (run.status == URSATZ_OK) {
        PlanJsonError error;
        run.document = cJSON_Parse(response.json);
        assert(run.document && response.plan_json != NULL);
        run.plan_json = strdup(response.plan_json);
        assert(run.plan_json);
        assert(plan_from_json(test_knowledge(), response.plan_json, composer_plan_read_hooks(), &run.plan, &error) == PLAN_OK);
    } else {
        snprintf(run.path, sizeof(run.path), "%s", response.error.path);
        snprintf(run.message, sizeof(run.message), "%s", response.error.message);
    }
    composer_response_destroy(&response);
    return run;
}

static void release(Run *run) {
    cJSON_Delete(run->document);
    plan_destroy(run->plan);
    free(run->plan_json);
}

/* What the melody of a section is: its notes' pitches, onsets and lengths, as one number. */
static unsigned long melody_signature(const Plan *plan, const char *id) {
    NodeId section = plan_section_named(plan, id);
    assert(section != PLAN_NODE_NONE);
    PlanSpan span = plan_node_span(plan, section);
    LaneSpanId ids[256];
    size_t spans = plan_lane_find(plan, PLAN_LANE_MELODY, 0, span, ids, 256);
    unsigned long signature = 14695981039346656037UL;
    for (size_t i = 0; i < spans && i < 256; i++) {
        PlanSpan lane_span = plan_lane_span_span(plan, ids[i]);
        const PlanLanePayload *payload = plan_lane_span_payload(plan, ids[i]);
        for (size_t n = 0; n < payload->notes.note_count; n++) {
            const PlanNote *note = &payload->notes.notes[n];
            long long numbers[5] = {note->midi, lane_span.start.num + 0LL, lane_span.start.den + 0LL, note->offset.num * 1000LL / note->offset.den,
                                    note->duration.num * 1000LL / note->duration.den};
            for (size_t k = 0; k < 5; k++) {
                signature = (signature ^ (unsigned long)numbers[k]) * 1099511628211UL;
            }
        }
    }
    return signature;
}

static const cJSON *row_of(const cJSON *document, const char *id) {
    const cJSON *sections = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(document, "versions"), "loop"), "sections");
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, sections) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, id) == 0) {
            return row;
        }
    }
    assert(false);
    return NULL;
}

static void test_piece_settings(void) {
    Run plain = compose(loop_request());
    assert(plain.status == URSATZ_OK);
    assert(cJSON_GetObjectItemCaseSensitive(plain.document, "preferences") == NULL);

    /* A waived rule composes, and the response says what was given. */
    cJSON *waived = loop_request();
    cJSON_AddItemToObject(waived, "preferences", json_of("{\"melody\": {\"waive\": [\"parallel-fifths\"]}}"));
    Run run = compose(waived);
    assert(run.status == URSATZ_OK);
    const cJSON *echoed = cJSON_GetObjectItemCaseSensitive(run.document, "preferences");
    assert(echoed && cJSON_GetObjectItemCaseSensitive(echoed, "melody"));
    release(&run);

    /* A range that is a setting of the melody stage reaches the notes. */
    cJSON *high = loop_request();
    cJSON_AddItemToObject(high, "preferences", json_of("{\"melody\": {\"range\": {\"low\": 72, \"high\": 96}}}"));
    run = compose(high);
    assert(run.status == URSATZ_OK);
    assert(melody_signature(run.plan, "a") != melody_signature(plain.plan, "a"));
    release(&run);

    /* Settings left at the defaults are no settings: the plan is the one a request without them gets. */
    cJSON *defaults = loop_request();
    cJSON_AddItemToObject(defaults, "preferences", cJSON_CreateObject());
    run = compose(defaults);
    assert(run.status == URSATZ_OK);
    assert(strcmp(run.plan_json, plain.plan_json) == 0);
    release(&run);
    release(&plain);
}

static void test_section_settings(void) {
    Run plain = compose(loop_request());
    assert(plain.status == URSATZ_OK);

    cJSON *piece = loop_request();
    cJSON_AddItemToObject(section_named(piece, "a"), "preferences", json_of("{\"development\": {\"continuation\": {\"liquidate\": true}}}"));
    Run run = compose(piece);
    assert(run.status == URSATZ_OK);
    assert(strcmp(run.plan_json, plain.plan_json) != 0);
    assert(melody_signature(run.plan, "a") != melody_signature(plain.plan, "a"));
    const cJSON *row = row_of(run.document, "a");
    const cJSON *own = cJSON_GetObjectItemCaseSensitive(row, "preferences");
    assert(own && cJSON_GetObjectItemCaseSensitive(own, "development"));
    assert(cJSON_GetObjectItemCaseSensitive(own, "harmony") == NULL);
    assert(cJSON_GetObjectItemCaseSensitive(row_of(run.document, "b"), "preferences") == NULL);
    release(&run);

    /* A melody setting of one section moves that section's notes, and none before it. */
    piece = loop_request();
    cJSON_AddItemToObject(section_named(piece, "b"), "preferences", json_of("{\"melody\": {\"range\": {\"low\": 72, \"high\": 96}}}"));
    run = compose(piece);
    assert(run.status == URSATZ_OK);
    assert(melody_signature(run.plan, "b") != melody_signature(plain.plan, "b"));
    assert(melody_signature(run.plan, "a") == melody_signature(plain.plan, "a")); /* a section before it is as it was */
    release(&run);
    release(&plain);
}

static void expect_refused(cJSON *piece, const char *path, const char *message) {
    Run run = compose(piece);
    assert(run.status != URSATZ_OK);
    if (strcmp(run.path, path) != 0 || strstr(run.message, message) == NULL) {
        fprintf(stderr, "wanted %s '%s', got %s '%s'\n", path, message, run.path, run.message);
        assert(false);
    }
}

static void test_refusals(void) {
    cJSON *piece = loop_request();
    cJSON_AddItemToObject(piece, "preferences", json_of("{\"candidates\": {\"pool\": 3}}"));
    expect_refused(piece, "/request/preferences/candidates", "a piece composes one candidate: candidates is a theme setting");

    piece = loop_request();
    cJSON_AddItemToObject(piece, "preferences", json_of("{\"critic\": {}}"));
    expect_refused(piece, "/request/preferences/critic", "critic is a theme setting");

    piece = loop_request();
    cJSON_AddItemToObject(piece, "preferences", json_of("{\"blueprint\": {}}"));
    expect_refused(piece, "/request/preferences/blueprint", "blueprint is a theme setting");

    piece = loop_request();
    cJSON_AddItemToObject(piece, "preferences", json_of("{\"melody\": {\"keep\": 0}}"));
    Run run = compose(piece);
    assert(run.status != URSATZ_OK && strncmp(run.path, "/request/preferences/melody", 27) == 0);

    piece = loop_request();
    cJSON_AddItemToObject(section_named(piece, "a"), "preferences", json_of("{\"harmony\": {\"color\": {\"share\": \"1/2\"}}}"));
    expect_refused(piece, "/request/sections/1/preferences/harmony", "a section takes melody and development settings; give harmony to the piece");

    piece = loop_request();
    cJSON_AddItemToObject(section_named(piece, "a"), "preferences", json_of("{\"critic\": {}}"));
    expect_refused(piece, "/request/sections/1/preferences/critic", "critic is a theme setting");

    piece = loop_request();
    cJSON_AddItemToObject(section_named(piece, "a"), "preferences", json_of("{\"melody\": {\"keep\": 0}}"));
    run = compose(piece);
    assert(run.status != URSATZ_OK && strncmp(run.path, "/request/sections/1/preferences/melody", 38) == 0);
}

int main(int argc, char **argv) {
    if (argc > 1) {
        SEED = (unsigned)atoi(argv[1]);
    }
    test_refusals();
    test_piece_settings();
    test_section_settings();
    printf("test_piece_preferences: ok\n");
    return 0;
}
