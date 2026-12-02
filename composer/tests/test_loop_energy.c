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
 * The energy of a game loop's passes (R-846, docs/passes.md), on the knight loop of fixtures/loop with harmony below and the rock beat, at seed 1:
 *   - passes of count 3 with each energy and no rows: rise plays the melody, bass and accompaniment in pass 1 at mp, adds the drums and the harmony line in
 *     pass 2 at mf and plays all at f in pass 3; fall is the reverse; hold plays every line at mf; peak 2 is rise, rise, then pass 1's lines (mp mf mp);
 *     `holds` is true for each, and the intensities rise strictly under rise;
 *   - count 4 with peak 3 holds; peak 2 of 4, a peak of 2 passes and a peak with another energy are refused at /request/passes/peak;
 *   - `preferences.intensity.weights` all 0 makes the intensities null, and `holds` false;
 *   - the vocabulary lists the energies.
 */

#define FIXTURE(name) COMPOSER_FIXTURE_DIR "/" name
#define LINES_HD "{\"harmony\": {\"side\": \"below\", \"break\": [\"cadence\"]}, \"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}"

/* --- requests ------------------------------------------------------------------------------------- */

/* The api request: the knight loop with lines, `passes` (a JSON text) and `preferences` (a JSON text or NULL), at seed 1. */
static char *request_text(const char *passes, const char *preferences) {
    char *text = test_must_read_file(FIXTURE("loop/knight-example.json"), NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    cJSON *request = cJSON_CreateObject();
    assert(piece && request && cJSON_AddItemToObject(piece, "lines", cJSON_Parse(LINES_HD)));
    cJSON *parsed = cJSON_Parse(passes);
    assert(parsed && cJSON_AddItemToObject(piece, "passes", parsed));
    if (preferences) {
        cJSON *settings = cJSON_Parse(preferences);
        assert(settings && cJSON_AddItemToObject(piece, "preferences", settings));
    }
    assert(cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", 1));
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

static void run_ok(const char *passes, const char *preferences, Run *run) {
    char *text = request_text(passes, preferences);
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

/* --- reading the rows ------------------------------------------------------------------------------ */

static bool rests(const cJSON *row, const char *line) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(row, "rests")) {
        if (strcmp(entry->valuestring, line) == 0) {
            return true;
        }
    }
    return false;
}

static double intensity(const cJSON *row) {
    const cJSON *value = member(row, "intensity");
    assert(cJSON_IsObject(value));
    return member(value, "numerator")->valuedouble / member(value, "denominator")->valuedouble;
}

static const char *dynamic(const cJSON *row) { return member(row, "dynamic")->valuestring; }

/* The harmony line (voice 31) and the drums (41) rest in pass `p` (1 to 3)? */
static bool quiet(const cJSON *passes, int p) {
    const cJSON *row = cJSON_GetArrayItem(member(passes, "rows"), p - 1);
    assert(rests(row, "inner-31") == rests(row, "inner-41"));
    return rests(row, "inner-31");
}

/* --- the cases ------------------------------------------------------------------------------------ */

static void test_shapes(void) {
    Run run;
    /* rise, the default: the melody, bass and accompaniment first; the harmony line and the drums from pass 2 */
    run_ok("{\"count\": 3}", NULL, &run);
    const cJSON *passes = member(run.document, "passes");
    const cJSON *rows = member(passes, "rows");
    assert(strcmp(member(passes, "energy")->valuestring, "rise") == 0 && cJSON_IsTrue(member(passes, "holds")));
    assert(quiet(passes, 1) && !quiet(passes, 2) && !quiet(passes, 3));
    assert(!rests(cJSON_GetArrayItem(rows, 0), "melody") && !rests(cJSON_GetArrayItem(rows, 0), "bass") && !rests(cJSON_GetArrayItem(rows, 0), "inner-1"));
    assert(strcmp(dynamic(cJSON_GetArrayItem(rows, 0)), "mp") == 0 && strcmp(dynamic(cJSON_GetArrayItem(rows, 1)), "mf") == 0 &&
           strcmp(dynamic(cJSON_GetArrayItem(rows, 2)), "f") == 0);
    assert(intensity(cJSON_GetArrayItem(rows, 0)) < intensity(cJSON_GetArrayItem(rows, 1)) &&
           intensity(cJSON_GetArrayItem(rows, 1)) < intensity(cJSON_GetArrayItem(rows, 2)));
    assert(cJSON_GetArraySize(member(cJSON_GetArrayItem(rows, 0), "sections")) >= 1);
    run_destroy(&run);

    run_ok("{\"count\": 3, \"energy\": \"fall\"}", NULL, &run);
    passes = member(run.document, "passes");
    rows = member(passes, "rows");
    assert(cJSON_IsTrue(member(passes, "holds")) && !quiet(passes, 1) && !quiet(passes, 2) && quiet(passes, 3));
    assert(strcmp(dynamic(cJSON_GetArrayItem(rows, 0)), "f") == 0 && strcmp(dynamic(cJSON_GetArrayItem(rows, 2)), "mp") == 0);
    assert(intensity(cJSON_GetArrayItem(rows, 0)) > intensity(cJSON_GetArrayItem(rows, 1)) &&
           intensity(cJSON_GetArrayItem(rows, 1)) > intensity(cJSON_GetArrayItem(rows, 2)));
    run_destroy(&run);

    run_ok("{\"count\": 3, \"energy\": \"hold\"}", NULL, &run);
    passes = member(run.document, "passes");
    rows = member(passes, "rows");
    assert(cJSON_IsTrue(member(passes, "holds")) && !quiet(passes, 1) && !quiet(passes, 2) && !quiet(passes, 3));
    for (int p = 0; p < 3; p++) {
        assert(strcmp(dynamic(cJSON_GetArrayItem(rows, p)), "mf") == 0);
    }
    assert(intensity(cJSON_GetArrayItem(rows, 0)) == intensity(cJSON_GetArrayItem(rows, 2)));
    run_destroy(&run);

    /* peak at pass 2 of 3: rise, rise, then pass 1's lines again */
    run_ok("{\"count\": 3, \"energy\": \"peak\", \"peak\": 2}", NULL, &run);
    passes = member(run.document, "passes");
    rows = member(passes, "rows");
    assert(strcmp(member(passes, "energy")->valuestring, "peak") == 0 && cJSON_IsTrue(member(passes, "holds")));
    assert(quiet(passes, 1) && !quiet(passes, 2) && quiet(passes, 3));
    assert(strcmp(dynamic(cJSON_GetArrayItem(rows, 0)), "mf") == 0 && strcmp(dynamic(cJSON_GetArrayItem(rows, 1)), "f") == 0 &&
           strcmp(dynamic(cJSON_GetArrayItem(rows, 2)), "mf") == 0);
    run_destroy(&run);

    /* four passes, peak at 3 */
    run_ok("{\"count\": 4, \"energy\": \"peak\", \"peak\": 3}", NULL, &run);
    assert(cJSON_IsTrue(member(member(run.document, "passes"), "holds")) && cJSON_GetArraySize(member(member(run.document, "passes"), "rows")) == 4);
    run_destroy(&run);
}

static void test_weights(void) {
    Run run;
    run_ok("{\"count\": 3}", "{\"intensity\": {\"weights\": {\"register\": 0, \"density\": 0, \"brightness\": 0, \"tension\": 0, \"dynamics\": 0}}}", &run);
    const cJSON *passes = member(run.document, "passes");
    const cJSON *row;
    cJSON_ArrayForEach(row, member(passes, "rows")) {
        assert(cJSON_IsNull(member(row, "intensity")));
    }
    assert(cJSON_IsFalse(member(passes, "holds")));
    run_destroy(&run);
}

static void refused(const char *passes, const char *path) {
    Run run;
    char *text = request_text(passes, NULL);
    UrsatzStatus status = run_text(text, &run);
    if (status != URSATZ_ERR_REQUEST || strcmp(run.response.error.path, path) != 0) {
        fprintf(stderr, "passes %s: %s '%s' (%s), wanted %s\n", passes, test_status_name(status), run.response.error.message, run.response.error.path, path);
    }
    assert(status == URSATZ_ERR_REQUEST && strcmp(run.response.error.path, path) == 0);
    free(text);
    run_destroy(&run);
}

static void test_refusals(void) {
    refused("{\"count\": 4, \"energy\": \"peak\", \"peak\": 2}", "/request/passes/peak");
    refused("{\"count\": 2, \"energy\": \"peak\", \"peak\": 1}", "/request/passes/peak");
    refused("{\"count\": 3, \"energy\": \"peak\", \"peak\": 3}", "/request/passes/peak");
    refused("{\"count\": 3, \"energy\": \"peak\"}", "/request/passes/peak");
    refused("{\"count\": 3, \"energy\": \"rise\", \"peak\": 2}", "/request/passes/peak");
    refused("{\"count\": 3, \"energy\": \"loud\"}", "/request/passes/energy");
}

static void test_vocabulary(void) {
    ComposerResponse response;
    assert(composer_api_vocabulary(test_context(), &response) == URSATZ_OK);
    cJSON *vocabulary = cJSON_Parse(response.json);
    assert(vocabulary);
    const cJSON *energies = member(vocabulary, "passes_energies");
    static const char *const NAMES[] = {"rise", "hold", "fall", "peak"};
    static const char *const LABELS[] = {"Rise", "Hold", "Fall", "Peak"};
    assert(cJSON_GetArraySize(energies) == 4);
    for (int i = 0; i < 4; i++) {
        const cJSON *entry = cJSON_GetArrayItem(energies, i);
        assert(strcmp(member(entry, "name")->valuestring, NAMES[i]) == 0 && strcmp(member(entry, "label")->valuestring, LABELS[i]) == 0);
    }
    cJSON_Delete(vocabulary);
    composer_response_destroy(&response);
}

int main(void) {
    test_shapes();
    test_weights();
    test_refusals();
    test_vocabulary();
    return 0;
}
