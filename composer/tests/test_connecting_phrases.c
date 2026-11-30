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

static bool WITH_LAYERS = false; /* the next compose also asks for the realization's layers */

static Run compose(cJSON *piece) {
    Run run;
    memset(&run, 0, sizeof(run));
    cJSON *request = wrap(piece);
    if (WITH_LAYERS) {
        assert(cJSON_AddBoolToObject(request, "layers", true));
    }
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

/* --- the connecting phrase drawn as a blueprint (R-800) --- */

#define KNIGHT                                                                                                                                      \
    "{\"schema\":\"ursatz-piece-request\",\"schema_version\":1,\"key\":\"C\",\"material\":\"major\",\"meter\":\"4/4\",\"motive\":null,\"sections\":[" \
    "{\"id\":\"a\",\"role\":\"body\",\"letter\":\"A\",\"bars\":8,\"fill\":{\"kind\":\"motif\",\"motive\":" MOTIVE ",\"into\":\"sentence\"}}," \
    "{\"id\":\"b\",\"role\":\"body\",\"letter\":\"B\",\"bars\":8,\"region\":{\"relation\":\"subdominant\",\"anchor\":\"home\"},"             \
    "\"fill\":{\"kind\":\"motif\",\"into\":\"period\"}},"                                                                                          \
    "{\"id\":\"t\",\"role\":\"body\",\"letter\":\"T\",\"bars\":4,\"region\":{\"relation\":\"tritone\",\"anchor\":\"home\"},"                  \
    "\"connect\":{\"move\":\"chromatic\",\"smoothness\":\"smooth\"}%s},"                                                                              \
    "{\"id\":\"c\",\"role\":\"body\",\"letter\":\"C\",\"bars\":8,\"region\":{\"relation\":\"tritone\",\"anchor\":\"home\"},"                  \
    "\"fill\":{\"kind\":\"motif\",\"into\":\"sentence\"}},"                                                                                        \
    "{\"id\":\"r\",\"role\":\"body\",\"letter\":\"R\",\"bars\":4,\"region\":\"home\",\"connect\":{\"move\":\"chromatic\",\"smoothness\":\"smooth\"}}]}"

#define T_ACCENTS ",\"accents\":[\"0\",\"3/2\",\"3\"]"

static cJSON *knight(const char *t_extra) {
    char text[4096];
    snprintf(text, sizeof(text), KNIGHT, t_extra);
    cJSON *piece = cJSON_Parse(text);
    assert(piece);
    return piece;
}

/* The notes of every line of the realization that start in the span, with the line's id, onset in whole notes and accent mark. */
static size_t line_notes_in(const Run *run, double from, double to, const char *line_id, double onsets[256], bool accents[256]) {
    const cJSON *realization = cJSON_GetObjectItemCaseSensitive(run->document, "realization");
    const cJSON *movement = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(realization, "work"), "movements"), 0);
    const cJSON *line = NULL;
    size_t count = 0;
    cJSON_ArrayForEach(line, cJSON_GetObjectItemCaseSensitive(movement, "lines")) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(line, "id")->valuestring, line_id) != 0) {
            continue;
        }
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, cJSON_GetObjectItemCaseSensitive(line, "notes")) {
            const cJSON *onset = cJSON_GetObjectItemCaseSensitive(note, "onset");
            double at = cJSON_GetObjectItemCaseSensitive(onset, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(onset, "den")->valuedouble;
            if (at >= from - 1e-9 && at < to - 1e-9 && count < 256) {
                onsets[count] = at;
                accents[count++] = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(note, "accent"));
            }
        }
    }
    return count;
}

static bool near_accent(double within_bar) {
    return within_bar < 0.01 || (within_bar > 0.37 && within_bar < 0.38) || (within_bar > 0.74 && within_bar < 0.76);
}

/* T of the knight shape (chords I II IV V7) with accents 0, 3/2 and 3: its blueprint, and the notes of its lines on the accents. */
static void test_knight_accents(void) {
    WITH_LAYERS = true;
    Run run = compose(knight(T_ACCENTS));
    WITH_LAYERS = false;
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    const cJSON *row = row_of(&run, "t");
    const cJSON *bars = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(row, "blueprint"), "bars");
    assert(cJSON_GetArraySize(bars) == 4);
    static const char *const CHORDS[4] = {"I", "II", "IV", "V7"};
    for (int bar = 0; bar < 4; bar++) {
        assert(strcmp(text_of(cJSON_GetArrayItem(bars, bar), "chords"), CHORDS[bar]) == 0);
    }
    /* the bars after the presentation give the accents' rhythm; the presentation's restate the motif, which an echo gives no rhythm */
    for (int bar = 2; bar < 4; bar++) {
        assert(strcmp(text_of(cJSON_GetArrayItem(bars, bar), "rhythm"), "x:q. x:q. x:q") == 0);
    }
    /* T's span: bars 17 to 20 (A and B are 8 bars each) */
    const double from = 16.0;
    const double to = 20.0;
    static const char *const LINES[3] = {"melody", "bass", "inner-1"};
    for (int l = 0; l < 3; l++) {
        double onsets[256];
        bool accents[256];
        size_t count = line_notes_in(&run, from, to, LINES[l], onsets, accents);
        assert(count > 0);
        size_t on_accent[4] = {0, 0, 0, 0};
        for (size_t i = 0; i < count; i++) {
            double within = onsets[i] - (double)(long)onsets[i];
            assert(accents[i] == near_accent(within)); /* a note starts on an accent exactly when it is accented */
            if (near_accent(within)) {
                on_accent[(size_t)(onsets[i] - from)]++;
            }
        }
        /* bass and accompaniment strike every accent of every bar; the melody the bars its ideas give the accents' rhythm (the liquidated fragments' bar does not) */
        for (int bar = 0; bar < 4; bar++) {
            assert(on_accent[bar] >= (l == 0 && bar == 2 ? 1u : 3u) || (l == 0 && bar == 2));
        }
    }
    release(&run);
}

/* A common-tone move with accents on T anchors the last onset before the half and onset 0 after it on the common pitch class (B). */
static void test_common_tone_anchors(void) {
    Run run = compose(loop_request(",\"connect\":{\"move\":\"common-tone\",\"smoothness\":\"smooth\"}" T_ACCENTS, TRITONE_KEY, FIXED_T));
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    const cJSON *bars = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(row_of(&run, "t"), "blueprint"), "bars");
    assert(cJSON_GetArraySize(bars) == 4 && strcmp(text_of(cJSON_GetArrayItem(bars, 1), "chords"), "III") == 0 &&
           strcmp(text_of(cJSON_GetArrayItem(bars, 2), "chords"), "IV") == 0);
    /*
     * Both anchors are on the melody spans, a B on the last accent before the half (plan time 39/4) and a B at the half (10/1): the B of III held into IV. A bar
     * that restates the motif exactly (the presentation's second bar) keeps the motif's pitch, so only the note at the half is a B in this 4-bar sentence.
     */
    LaneSpanId ids[512];
    PlanSpan span = {{8, 1}, {4, 1}};
    size_t spans = plan_lane_find(run.plan, PLAN_LANE_MELODY, 0, span, ids, 512);
    bool anchored_before = false;
    bool anchored_at_half = false;
    int at_half = -1;
    for (size_t i = 0; i < spans && i < 512; i++) {
        PlanSpan lane_span = plan_lane_span_span(run.plan, ids[i]);
        for (size_t c = 0; c < plan_lane_span_constraint_count(run.plan, ids[i]); c++) {
            const PlanConstraint *constraint = plan_lane_span_constraint_at(run.plan, ids[i], c);
            if (constraint->kind != PLAN_CONSTRAINT_ANCHOR || constraint->params.anchor.midi % 12 != 11) {
                continue;
            }
            double at = (double)lane_span.start.num / (double)lane_span.start.den +
                        (double)constraint->params.anchor.offset.num / (double)constraint->params.anchor.offset.den;
            anchored_before = anchored_before || (at > 9.74 && at < 9.76);
            anchored_at_half = anchored_at_half || (at > 9.99 && at < 10.01);
        }
        const PlanLanePayload *payload = plan_lane_span_payload(run.plan, ids[i]);
        for (size_t n = 0; n < payload->notes.note_count; n++) {
            double at = (double)lane_span.start.num / (double)lane_span.start.den + (double)payload->notes.notes[n].offset.num / (double)payload->notes.notes[n].offset.den;
            if (at > 9.99 && at < 10.01) {
                at_half = payload->notes.notes[n].midi;
            }
        }
    }
    assert(anchored_before && anchored_at_half && at_half >= 0 && at_half % 12 == 11);
    release(&run);
}

/* A blueprint fill on a connecting section keeps its own rhythm for a bar it gives one. */
static void test_blueprint_fill_on_connect(void) {
    cJSON *piece = knight("");
    cJSON *section = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(piece, "sections"), 2);
    cJSON *fill = cJSON_AddObjectToObject(section, "fill");
    cJSON_AddStringToObject(fill, "kind", "blueprint");
    cJSON *blueprint = cJSON_AddObjectToObject(fill, "blueprint");
    cJSON *bars = cJSON_AddArrayToObject(blueprint, "bars");
    const char *rhythms[4] = {"x:q x:q x:q x:q", "x:h x:h", NULL, NULL};
    for (int bar = 0; bar < 4; bar++) {
        cJSON *spec = cJSON_CreateObject();
        if (rhythms[bar]) {
            cJSON_AddStringToObject(spec, "rhythm", rhythms[bar]);
        }
        cJSON_AddItemToArray(bars, spec);
    }
    cJSON_AddStringToObject(fill, "into", "sentence");
    WITH_LAYERS = true;
    Run run = compose(piece);
    WITH_LAYERS = false;
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    /* the second bar of T is two half notes */
    double onsets[256];
    bool accents[256];
    size_t count = line_notes_in(&run, 17.0, 18.0, "melody", onsets, accents);
    assert(count == 2 && onsets[0] > 16.99 && onsets[0] < 17.01 && onsets[1] > 17.49 && onsets[1] < 17.51);
    const cJSON *bars_back = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(row_of(&run, "t"), "blueprint"), "bars");
    assert(strcmp(text_of(cJSON_GetArrayItem(bars_back, 0), "chords"), "I") == 0);
    release(&run);
}

int main(void) {
    test_refusals();
    test_tritone_chromatic();
    test_default_move();
    test_knight_accents();
    test_common_tone_anchors();
    test_blueprint_fill_on_connect();
    printf("test_connecting_phrases: ok\n");
    return 0;
}
