#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <plan/plan.h>
#include <plan/plan_json.h>
#include <plan/plan_lanes.h>
#include <plan/plan_state.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"

/*
 * Connecting phrases in game loops (R-797): a section with `connect` changes key at its half on the chords of its move. The request is
 * `tritone-chromatic` of phases/P71-measure/make_cases.py --connect: A in C, T a 4-bar connecting phrase to F# major, C in F# major, R a
 * 4-bar connecting phrase home. The refusals are request errors at the section's path, not stuck runs.
 */

#define SEED 1
#define MOTIVE                                                                                                     \
    "{\"degrees\":\"1:e 3:e 5:e 3:e 1:q 5:q\",\"pickup\":\"0\",\"role\":\"melodic\"}"

static const char *const FIRST = "{\"id\":\"a\",\"role\":\"body\",\"letter\":\"A\",\"bars\":8,\"fill\":{\"kind\":\"motif\",\"motive\":" MOTIVE
                                 ",\"into\":\"sentence\"}}";

/* A request of the four sections; T and R as given, T's region `t_region` and R's `r_region`. */
static cJSON *loop_request(const char *t_extra, const char *t_region, const char *r_extra) {
    char text[2048];
    snprintf(text, sizeof(text),
             "{\"schema\":\"ursatz-piece-request\",\"schema_version\":1,\"key\":\"C\",\"material\":\"major\",\"meter\":\"4/4\",\"motive\":null,"
             "\"sections\":[%s,"
             "{\"id\":\"t\",\"role\":\"body\",\"letter\":\"T\",\"bars\":4,\"region\":%s%s},"
             "{\"id\":\"c\",\"role\":\"body\",\"letter\":\"C\",\"bars\":8,\"region\":%s,\"fill\":{\"kind\":\"motif\",\"into\":\"sentence\"}},"
             "{\"id\":\"r\",\"role\":\"body\",\"letter\":\"R\",\"bars\":4,\"region\":\"home\"%s}]}",
             FIRST, t_region, t_extra, t_region, r_extra);
    cJSON *request = cJSON_Parse(text);
    assert(request);
    return request;
}

static cJSON *wrap(cJSON *piece) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", SEED));
    return request;
}

#define FIXED_T ",\"connect\":{\"move\":\"chromatic\",\"smoothness\":\"smooth\"}"
#define TRITONE_KEY "{\"tonic\":\"F#\",\"material\":\"major\"}"

typedef struct {
    UrsatzStatus status;
    char path[128];
    char message[512];
    cJSON *document;
    Plan *plan;
} Run;

static Run compose(cJSON *piece) {
    Run run;
    memset(&run, 0, sizeof(run));
    cJSON *request = wrap(piece);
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
}

static void expect_refused(cJSON *piece, const char *path, const char *message) {
    Run run = compose(piece);
    if (run.status != URSATZ_ERR_REQUEST || strcmp(run.path, path) != 0 || !strstr(run.message, message)) {
        fprintf(stderr, "wanted a request error at '%s' with '%s', got %d at '%s': '%s'\n", path, message, (int)run.status, run.path, run.message);
        assert(false);
    }
}

/* The row of the section with the id in the loop version. */
static const cJSON *row_of(const Run *run, const char *id) {
    const cJSON *versions = cJSON_GetObjectItemCaseSensitive(run->document, "versions");
    const cJSON *loop = cJSON_GetObjectItemCaseSensitive(versions, "loop");
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(loop, "sections")) {
        const cJSON *row_id = cJSON_GetObjectItemCaseSensitive(row, "id");
        if (cJSON_IsString(row_id) && strcmp(row_id->valuestring, id) == 0) {
            return row;
        }
    }
    assert(false);
    return NULL;
}

static const char *text_of(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(cJSON_IsString(item));
    return item->valuestring;
}

/* The numeral of the plan's harmony span that starts at the beginning of `bar` (4/4, from 0) and its state. */
static const char *numeral_at(const Plan *plan, long bar, PlanState *state) {
    LaneSpanId ids[256];
    size_t count = plan_lane_find(plan, PLAN_LANE_HARMONY, 0, plan_node_span(plan, plan_root(plan)), ids, 256);
    for (size_t i = 0; i < count; i++) {
        PlanSpan span = plan_lane_span_span(plan, ids[i]);
        if (span.start.num == bar * span.start.den) {
            *state = plan_lane_span_state(plan, ids[i]);
            return plan_lane_span_payload(plan, ids[i])->harmony.roman_numeral;
        }
    }
    return NULL;
}

static void test_refusals(void) {
    /* the first section has none before it */
    cJSON *piece = loop_request("", "\"home\"", "");
    cJSON *sections = cJSON_GetObjectItemCaseSensitive(piece, "sections");
    cJSON *first = cJSON_GetArrayItem(sections, 0);
    cJSON *connect = cJSON_CreateObject();
    cJSON_AddItemToObject(first, "connect", connect);
    expect_refused(piece, "/request/sections/0/connect", "a connecting phrase needs a section before it");
    /* the same key on both sides */
    expect_refused(loop_request(FIXED_T, "\"home\"", ""), "/request/sections/1/connect", "'t' connects C major to C major");
    /* a move the two keys refuse: C major and F# major share no chord */
    expect_refused(loop_request(",\"connect\":{\"move\":\"pivot\"}", TRITONE_KEY, ""), "/request/sections/1/connect",
                   "C major and F# major share no chord");
    /* a connecting phrase is an intro or body section, and takes its chords from its move */
    cJSON *turnaround = loop_request(FIXED_T, TRITONE_KEY, "");
    cJSON *turn_section = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(turnaround, "sections"), 3);
    cJSON_ReplaceItemInObject(turn_section, "role", cJSON_CreateString("turnaround"));
    cJSON_AddItemToObject(turn_section, "connect", cJSON_CreateObject());
    expect_refused(turnaround, "/request/sections/3/connect", "an intro or body section");
    expect_refused(loop_request(",\"connect\":{},\"harmony\":{\"progression\":\"I V\"}", TRITONE_KEY, ""), "/request/sections/1/connect",
                   "takes its chords from its move");
    expect_refused(loop_request(",\"connect\":{\"slide\":1}", TRITONE_KEY, ""), "/request/sections/1/connect/slide", "unknown member");
    /* a length the planner has no chords for */
    cJSON *five = loop_request(FIXED_T, TRITONE_KEY, "");
    cJSON_ReplaceItemInObject(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(five, "sections"), 1), "bars", cJSON_CreateNumber(5));
    Run run = compose(five);
    assert(run.status != URSATZ_OK);
}

static void test_tritone_chromatic(void) {
    Run run = compose(loop_request(FIXED_T, TRITONE_KEY, ",\"connect\":{\"move\":\"chromatic\",\"smoothness\":\"smooth\"}"));
    assert(run.status == URSATZ_OK);
    /* the key lane: C major to bar 10 (the half of T), F# major to bar 22 (the half of R), C major after */
    LaneSpanId ids[8];
    size_t count = plan_lane_find(run.plan, PLAN_LANE_REGION, 0, plan_node_span(run.plan, plan_root(run.plan)), ids, 8);
    assert(count == 3);
    const int tonics[3] = {0, 6, 0};
    const long starts[3] = {0, 10, 22};
    for (size_t i = 0; i < 3; i++) {
        PlanSpan span = plan_lane_span_span(run.plan, ids[i]);
        assert(span.start.num == starts[i] * span.start.den);
        assert(spelled_key_tonic_pitch_class(&plan_lane_span_payload(run.plan, ids[i])->region) == tonics[i]);
    }
    /* T's chords are the planner's, Given: I I IV V7 over bars 8 to 11; C opens on I in F# major */
    static const char *const T_CHORDS[4] = {"I", "I", "IV", "V7"};
    for (long bar = 8; bar < 12; bar++) {
        PlanState state;
        const char *numeral = numeral_at(run.plan, bar, &state);
        assert(numeral != NULL && strcmp(numeral, T_CHORDS[bar - 8]) == 0 && state == PLAN_STATE_GIVEN);
    }
    PlanState state;
    assert(strcmp(numeral_at(run.plan, 12, &state), "I") == 0);
    /* the row names the move and the chords, and the function says what the section is */
    const cJSON *row = row_of(&run, "t");
    const cJSON *connect = cJSON_GetObjectItemCaseSensitive(row, "connect");
    assert(strcmp(text_of(connect, "move"), "chromatic") == 0 && strcmp(text_of(connect, "smoothness"), "smooth") == 0);
    assert(strcmp(text_of(connect, "from"), "C major") == 0 && strcmp(text_of(connect, "to"), "F# major") == 0);
    assert(strcmp(text_of(connect, "chords"), "bar 1: I, bar 2: I, bar 3: IV, bar 4: V7") == 0);
    assert(strcmp(text_of(cJSON_GetObjectItemCaseSensitive(row, "function"), "text"),
                  "a connecting phrase from C major to F# major by a chromatic move, liquidating to the upbeat chord") == 0);
    assert(cJSON_GetObjectItemCaseSensitive(row_of(&run, "a"), "connect") == NULL);
    release(&run);
}

static void test_default_move(void) {
    /* no move named: the tritone relation's first move, chromatic, smooth */
    Run run = compose(loop_request(",\"connect\":{}", "{\"relation\":\"tritone\",\"anchor\":\"home\"}", ",\"connect\":{}"));
    assert(run.status == URSATZ_OK);
    const cJSON *connect = cJSON_GetObjectItemCaseSensitive(row_of(&run, "t"), "connect");
    assert(strcmp(text_of(connect, "move"), "chromatic") == 0 && strcmp(text_of(connect, "smoothness"), "smooth") == 0);
    assert(strcmp(text_of(connect, "to"), "F# major") == 0);
    release(&run);
}

int main(void) {
    test_refusals();
    test_tritone_chromatic();
    test_default_move();
    printf("test_connecting_phrases: ok\n");
    return 0;
}
