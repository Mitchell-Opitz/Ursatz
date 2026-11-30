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
 * A game loop section filled by a blueprint (R-799): body section `b` takes `fixtures/theme/blueprint-sentence.json`'s blueprint without its
 * climax and composes with the chords, the rhythms and the anchors the blueprint gives, and its row echoes the blueprint; two blueprint sections of
 * one loop each keep the idea motives their own blueprint draws; an accented section's open bars take the accents' rhythm; the refusals.
 */

static unsigned SEED = 1;

static const char *const MOTIVE = "{\"degrees\":\"1:e 3:e 5:e 3:e 1:q 5:q\",\"pickup\":\"0\",\"role\":\"melodic\"}";

/* The blueprint of the theme fixture, without its climax and accompaniment. */
static cJSON *fixture_blueprint(void) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/theme/blueprint-sentence.json", NULL);
    cJSON *theme = cJSON_Parse(text);
    free(text);
    assert(theme);
    cJSON *blueprint = cJSON_DetachItemFromObjectCaseSensitive(theme, "blueprint");
    cJSON_Delete(theme);
    assert(blueprint);
    cJSON_DeleteItemFromObjectCaseSensitive(blueprint, "climax");
    cJSON_DeleteItemFromObjectCaseSensitive(blueprint, "accompaniment");
    return blueprint;
}

/* The blueprint with only the chords of its bars: every bar is open. */
static cJSON *chords_only(void) {
    cJSON *blueprint = fixture_blueprint();
    cJSON *bars = cJSON_CreateArray();
    cJSON *bar = NULL;
    cJSON_ArrayForEach(bar, cJSON_GetObjectItemCaseSensitive(blueprint, "bars")) {
        cJSON *open = cJSON_CreateObject();
        cJSON_AddStringToObject(open, "chords", cJSON_GetObjectItemCaseSensitive(bar, "chords")->valuestring);
        cJSON_AddItemToArray(bars, open);
    }
    cJSON_Delete(blueprint);
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject(out, "bars", bars);
    return out;
}

static cJSON *motif_section(const char *id, const char *letter, const char *motive) {
    cJSON *section = cJSON_CreateObject();
    cJSON_AddStringToObject(section, "id", id);
    cJSON_AddStringToObject(section, "role", "body");
    cJSON_AddStringToObject(section, "letter", letter);
    cJSON_AddNumberToObject(section, "bars", 8);
    cJSON *fill = cJSON_AddObjectToObject(section, "fill");
    cJSON_AddStringToObject(fill, "kind", "motif");
    if (motive) {
        cJSON_AddItemToObject(fill, "motive", cJSON_Parse(motive));
    }
    cJSON_AddStringToObject(fill, "into", "sentence");
    return section;
}

static cJSON *blueprint_section(const char *id, const char *letter, cJSON *blueprint) {
    cJSON *section = cJSON_CreateObject();
    cJSON_AddStringToObject(section, "id", id);
    cJSON_AddStringToObject(section, "role", "body");
    cJSON_AddStringToObject(section, "letter", letter);
    cJSON_AddNumberToObject(section, "bars", 8);
    cJSON *fill = cJSON_AddObjectToObject(section, "fill");
    cJSON_AddStringToObject(fill, "kind", "blueprint");
    cJSON_AddItemToObject(fill, "blueprint", blueprint);
    cJSON_AddStringToObject(fill, "into", "sentence");
    return section;
}

static cJSON *loop_of(cJSON *a, cJSON *b, cJSON *c) {
    cJSON *piece = cJSON_CreateObject();
    cJSON_AddStringToObject(piece, "schema", "ursatz-piece-request");
    cJSON_AddNumberToObject(piece, "schema_version", 1);
    cJSON_AddStringToObject(piece, "key", "C");
    cJSON_AddStringToObject(piece, "material", "major");
    cJSON_AddStringToObject(piece, "meter", "4/4");
    cJSON_AddItemToObject(piece, "motive", cJSON_CreateNull());
    cJSON *sections = cJSON_AddArrayToObject(piece, "sections");
    cJSON_AddItemToArray(sections, a);
    cJSON_AddItemToArray(sections, b);
    if (c) {
        cJSON_AddItemToArray(sections, c);
    }
    return piece;
}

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

static NodeId section_node(const Plan *plan, const char *id) {
    for (NodeId node = 1; node <= plan_node_count(plan); node++) {
        if (plan_has_node(plan, node) && plan_node_kind(plan, node) == PLAN_NODE_SECTION && strcmp(plan_node_name(plan, node), id) == 0) {
            return node;
        }
    }
    assert(false);
    return PLAN_NODE_NONE;
}

static double of(Rational value) {
    return (double)value.num / (double)value.den;
}

/* The notes of a lane (voice 0) that start in bar `bar` of the section (4/4: a bar is 1), as onsets within the bar, with their pitches. */
static size_t notes_in_bar(const Plan *plan, PlanLaneKind lane, NodeId section, size_t bar, double onsets[32], int midi[32]) {
    PlanSpan span = plan_node_span(plan, section);
    double from = of(span.start) + (double)bar;
    LaneSpanId ids[256];
    size_t spans = plan_lane_find(plan, lane, 0, span, ids, 256);
    size_t count = 0;
    for (size_t i = 0; i < spans && i < 256; i++) {
        PlanSpan lane_span = plan_lane_span_span(plan, ids[i]);
        const PlanLanePayload *payload = plan_lane_span_payload(plan, ids[i]);
        for (size_t n = 0; n < payload->notes.note_count; n++) {
            double at = of(lane_span.start) + of(payload->notes.notes[n].offset);
            if (at >= from - 1e-9 && at < from + 1.0 - 1e-9 && count < 32) {
                onsets[count] = at - from;
                midi[count++] = payload->notes.notes[n].midi;
            }
        }
    }
    return count;
}

static const char *first_numeral_in_bar(const Plan *plan, NodeId section, size_t bar) {
    PlanSpan span = plan_node_span(plan, section);
    double from = of(span.start) + (double)bar;
    LaneSpanId ids[256];
    size_t spans = plan_lane_find(plan, PLAN_LANE_HARMONY, 0, span, ids, 256);
    for (size_t i = 0; i < spans && i < 256; i++) {
        double at = of(plan_lane_span_span(plan, ids[i]).start);
        if (at > from - 1e-9 && at < from + 1e-9) {
            return plan_lane_span_payload(plan, ids[i])->harmony.roman_numeral;
        }
    }
    return NULL;
}

static const cJSON *row_of(const Run *run, const char *id) {
    const cJSON *rows = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(run->document, "versions"), "loop"), "sections");
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, rows) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, id) == 0) {
            return row;
        }
    }
    assert(false);
    return NULL;
}

/* A node of the material named "i<k> <section>" for some idea k. */
static bool has_idea_motive(const Plan *plan, const char *section) {
    char suffix[32];
    snprintf(suffix, sizeof(suffix), " %s", section);
    for (NodeId node = 1; node <= plan_node_count(plan); node++) {
        const char *name = plan_has_node(plan, node) && plan_node_kind(plan, node) == PLAN_NODE_MOTIVE ? plan_node_name(plan, node) : NULL;
        if (name && name[0] == 'i' && strlen(name) > strlen(suffix) && strcmp(name + strlen(name) - strlen(suffix), suffix) == 0 && name[1] >= '0' && name[1] <= '9') {
            return true;
        }
    }
    return false;
}

static void test_blueprint_section(void) {
    Run run = compose(loop_of(motif_section("a", "A", MOTIVE), blueprint_section("b", "B", fixture_blueprint()), motif_section("c", "C", NULL)));
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    NodeId b = section_node(run.plan, "b");
    /* the chords: I V7 V7 I, then VI (a minor chord, written vi) and the rest */
    static const char *const FIRST[4] = {"I", "V7", "V7", "I"};
    for (size_t bar = 0; bar < 4; bar++) {
        const char *numeral = first_numeral_in_bar(run.plan, b, bar);
        assert(numeral != NULL && strcmp(numeral, FIRST[bar]) == 0);
    }
    const char *vi = first_numeral_in_bar(run.plan, b, 4);
    assert(vi != NULL && (strcmp(vi, "VI") == 0 || strcmp(vi, "vi") == 0));
    /* the rhythms the blueprint gives: bar 1 is x:q. x:e x:h, bar 7 one whole note */
    double onsets[32];
    int midi[32];
    size_t count = notes_in_bar(run.plan, PLAN_LANE_MELODY, b, 1, onsets, midi);
    assert(count == 3 && onsets[0] < 1e-9 && onsets[1] > 0.374 && onsets[1] < 0.376 && onsets[2] > 0.499 && onsets[2] < 0.501);
    count = notes_in_bar(run.plan, PLAN_LANE_MELODY, b, 7, onsets, midi);
    assert(count == 1 && onsets[0] < 1e-9);
    /* the anchor of bar 0: D5 at its start */
    count = notes_in_bar(run.plan, PLAN_LANE_MELODY, b, 0, onsets, midi);
    assert(count >= 1 && onsets[0] < 1e-9 && midi[0] == 74);
    /* the row echoes the blueprint as realized, and where each bar's rhythm came from */
    const cJSON *row = row_of(&run, "b");
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(row, "blueprint");
    const cJSON *bars = cJSON_GetObjectItemCaseSensitive(blueprint, "bars");
    assert(cJSON_GetArraySize(bars) == 8 && strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(bars, 0), "chords")->valuestring, "I") == 0);
    assert(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(bars, 7), "rhythm") != NULL);
    assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(row, "blueprint_sources")) == 8);
    assert(cJSON_GetObjectItemCaseSensitive(row_of(&run, "a"), "blueprint") == NULL);
    release(&run);
}

/* Two blueprint sections of one loop each keep the idea motives their own blueprint drew. */
static void test_two_sections(void) {
    Run run = compose(loop_of(blueprint_section("b", "B", fixture_blueprint()), blueprint_section("c", "C", fixture_blueprint()), NULL));
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    assert(has_idea_motive(run.plan, "b") && has_idea_motive(run.plan, "c"));
    release(&run);
}

/* An accented blueprint section's open bars take the accents' rhythm: a melody note on each accent of every bar. */
static void test_accented(void) {
    cJSON *b = blueprint_section("b", "B", chords_only());
    cJSON *accents = cJSON_AddArrayToObject(b, "accents");
    cJSON_AddItemToArray(accents, cJSON_CreateString("0"));
    cJSON_AddItemToArray(accents, cJSON_CreateString("3/2"));
    cJSON_AddItemToArray(accents, cJSON_CreateString("3"));
    Run run = compose(loop_of(motif_section("a", "A", MOTIVE), b, motif_section("c", "C", NULL)));
    if (run.status != URSATZ_OK) {
        fprintf(stderr, "refused at '%s': %s\n", run.path, run.message);
    }
    assert(run.status == URSATZ_OK);
    NodeId node = section_node(run.plan, "b");
    for (size_t bar = 0; bar < 8; bar++) {
        double onsets[32];
        int midi[32];
        size_t count = notes_in_bar(run.plan, PLAN_LANE_MELODY, node, bar, onsets, midi);
        bool at[3] = {false, false, false};
        for (size_t i = 0; i < count; i++) {
            if (onsets[i] < 0.01) {
                at[0] = true;
            } else if (onsets[i] > 0.37 && onsets[i] < 0.38) {
                at[1] = true;
            } else if (onsets[i] > 0.74 && onsets[i] < 0.76) {
                at[2] = true;
            }
        }
        if (!(at[0] && at[1] && at[2])) {
            fprintf(stderr, "bar %zu: %zu notes, accents %d %d %d\n", bar, count, at[0], at[1], at[2]);
        }
        assert(at[0] && at[1] && at[2]);
    }
    release(&run);
}

static void expect_refused(cJSON *piece, const char *path, const char *message) {
    Run run = compose(piece);
    if (run.status != URSATZ_ERR_REQUEST || strcmp(run.path, path) != 0 || !strstr(run.message, message)) {
        fprintf(stderr, "wanted a request error at '%s' with '%s', got %d at '%s': '%s'\n", path, message, (int)run.status, run.path, run.message);
        assert(false);
    }
}

static void test_refusals(void) {
    /* a blueprint with a climax */
    cJSON *with_climax = fixture_blueprint();
    cJSON *climax = cJSON_AddObjectToObject(with_climax, "climax");
    cJSON_AddNumberToObject(climax, "bar", 3);
    cJSON_AddStringToObject(climax, "at", "0");
    cJSON_AddStringToObject(climax, "pitch", "A5");
    expect_refused(loop_of(motif_section("a", "A", MOTIVE), blueprint_section("b", "B", with_climax), NULL), "/request/sections/1/fill/blueprint",
                   "a section's blueprint has no climax");
    /* a section of 2 bars */
    cJSON *short_section = blueprint_section("b", "B", fixture_blueprint());
    cJSON_ReplaceItemInObjectCaseSensitive(short_section, "bars", cJSON_CreateNumber(2));
    expect_refused(loop_of(motif_section("a", "A", MOTIVE), short_section, NULL), "/request/sections/1/fill", "a blueprint fills a section of 3 to 16 whole bars");
    /* no blueprint member */
    cJSON *none = blueprint_section("b", "B", cJSON_CreateObject());
    cJSON_DeleteItemFromObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(none, "fill"), "blueprint");
    expect_refused(loop_of(motif_section("a", "A", MOTIVE), none, NULL), "/request/sections/1/fill/blueprint", "needs \"blueprint\"");
    /* chords beside a blueprint */
    cJSON *harmony = blueprint_section("b", "B", fixture_blueprint());
    cJSON *progression = cJSON_AddObjectToObject(harmony, "harmony");
    cJSON_AddStringToObject(progression, "progression", "I V");
    expect_refused(loop_of(motif_section("a", "A", MOTIVE), harmony, NULL), "/request/sections/1/harmony", "a blueprint gives its chords per bar");
    /* a bar the blueprint does not have */
    cJSON *short_list = chords_only();
    cJSON_DeleteItemFromArray(cJSON_GetObjectItemCaseSensitive(short_list, "bars"), 7);
    Run run = compose(loop_of(motif_section("a", "A", MOTIVE), blueprint_section("b", "B", short_list), NULL));
    assert(run.status == URSATZ_ERR_REQUEST && strncmp(run.path, "/request/sections/1/fill/blueprint", 34) == 0);
}

int main(int argc, char **argv) {
    if (argc > 1) {
        SEED = (unsigned)atoi(argv[1]);
    }
    test_refusals();
    test_blueprint_section();
    test_two_sections();
    test_accented();
    printf("test_section_blueprints: ok\n");
    return 0;
}
