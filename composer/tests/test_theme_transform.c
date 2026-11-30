#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * Transformation presets in a theme request (B3 of P72, R-809): the Knight (1:e 3:e 5:e 3:e 1:q 5:q) as an 8-bar sentence in C minor at seed 1, with each preset
 * of the prototype (phases/P72-measure/prototype.py) given inline and one by id from a user file: the response's transform, tempo, material and development, the
 * refusals, and the request with "transform": null equal to the request without it. "light" runs the cheap presets and the refusals, "heavy" the two that take
 * seconds (boss-minor on the blueprint generator, sad with its augmentation). Each request and response is written for the schema test.
 */

#define KNIGHT_REQUEST_OPEN                                                                                                        \
    "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"minor\"," \
    " \"meter\": \"4/4\", \"bars\": 8, \"cadence\": \"PAC\", \"seed\": 1, \"preferences\": {\"blueprint\": {\"candidates\": 1}},"      \
    " \"motives\": [{\"id\": \"A\", \"form\": \"full\", \"degrees\": \"1:e 3:e 5:e 3:e 1:q 5:q\", \"pickup\": \"0\", \"role\": \"melodic\"}]," \
    " \"slots\": {\"basic\": \"A\"}"

#define BOSS "{\"mode\": \"phrygian\", \"tempo\": 168, \"operations\": [], \"preferences\": {\"blueprint\": {\"chords\": {\"sus4\": 6, \"add9\": 0, \"maj7\": 0}}}, " \
             "\"accompaniment\": {\"pattern\": \"michelle.pattern.octave-pulse\"}}"
#define BOSS_MINOR "{\"mode\": \"minor\", \"tempo\": 168, \"operations\": [], \"preferences\": {\"blueprint\": {\"chords\": {\"sus4\": 6, \"add9\": 0, \"maj7\": 0}, " \
                   "\"jobs\": {\"contrasting\": {\"running\": 8, \"syncopated\": 6, \"long\": 0}}}}, \"accompaniment\": {\"pattern\": \"michelle.pattern.octave-pulse\"}}"
#define SAD "{\"mode\": \"minor\", \"tempo\": 66, \"register\": -1, \"operations\": [{\"op\": \"augment\", \"params\": {\"ratio\": \"2:1\"}}], " \
            "\"preferences\": {\"blueprint\": {\"sounds\": {\"appoggiatura\": 6, \"long_weak\": 6}}}, \"accompaniment\": {\"pattern\": \"michelle.pattern.arpeggio-wave\"}}"
#define FRUSTRATED "{\"mode\": \"dorian\", \"tempo\": 132, \"operations\": [{\"op\": \"rhythm-shift\", \"params\": {\"offset\": \"1:4\"}}], " \
                   "\"accompaniment\": {\"pattern\": \"schoenberg.pattern.alberti\"}}"

static void write_pair(const char *tag, const char *request, const ComposerResponse *response) {
    char path[160];
    snprintf(path, sizeof path, "api_theme_request_transform-%s.json", tag);
    test_write_text(path, request);
    snprintf(path, sizeof path, "api_theme_response_transform-%s.json", tag);
    test_write_text(path, response->json);
}

/* The request with the transform (JSON text, or NULL for none, or "null"). */
static char *request_with(const char *transform) {
    size_t size = strlen(KNIGHT_REQUEST_OPEN) + (transform ? strlen(transform) : 0) + 40;
    char *text = malloc(size);
    assert(text);
    snprintf(text, size, "%s%s%s}", KNIGHT_REQUEST_OPEN, transform ? ", \"transform\": " : "", transform ? transform : "");
    return text;
}

static const cJSON *member(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(item);
    return item;
}

static cJSON *compose(const ComposerContext *context, const char *tag, const char *transform, ComposerResponse *response) {
    char *request = request_with(transform);
    UrsatzStatus status = composer_api_theme(context, request, NULL, response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "%s: %s (%s)\n", tag, response->error.message, response->error.path);
    }
    assert(status == URSATZ_OK);
    if (tag) {
        write_pair(tag, request, response);
    }
    free(request);
    cJSON *document = cJSON_Parse(response->json);
    assert(document);
    return document;
}

/* The highest pitch of the melody lane of the response's plan. */
static int melody_highest(const ComposerResponse *response) {
    cJSON *plan = cJSON_Parse(response->plan_json);
    assert(plan);
    int highest = 0;
    const cJSON *span = NULL;
    cJSON_ArrayForEach(span, member(plan, "melody")) {
        const cJSON *notes = member(member(member(span, "composer"), "payload"), "notes");
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, notes) {
            int pitch = member(note, "midi_pitch")->valueint;
            highest = pitch > highest ? pitch : highest;
        }
    }
    cJSON_Delete(plan);
    return highest;
}

static void expect_brief(const cJSON *document, double qpm, const char *material, const char *development) {
    const cJSON *brief = member(document, "brief");
    assert(member(member(brief, "tempo"), "qpm")->valuedouble == qpm);
    assert(strcmp(member(member(brief, "material"), "material")->valuestring, material) == 0);
    assert(strcmp(member(brief, "development")->valuestring, development) == 0);
}

static void expect_refused(const ComposerContext *context, const char *what, const char *transform, const char *path, const char *message) {
    char *request = request_with(transform);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(context, request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || !strstr(response.error.message, message)) {
        fprintf(stderr, "%s: status %d path \"%s\" message \"%s\"\n", what, (int)status, response.error.path, response.error.message);
    }
    assert(status == URSATZ_ERR_REQUEST && strcmp(response.error.path, path) == 0 && strstr(response.error.message, message));
    composer_response_destroy(&response);
    free(request);
}

/* A snapshot of the built-in entries and a user file with user.preset.boss. */
static KnowledgeSnapshot *snapshot_with_boss(void) {
    static const char DOCUMENT[] =
        "{\"schema\":\"ursatz-knowledge\",\"schema_version\":1,\"source\":\"user\",\"entries\":[{\"id\":\"user.preset.boss\",\"kind\":\"preset\","
        "\"subtype\":\"transformation\",\"name\":\"boss\",\"content\":" BOSS ",\"citations\":[],\"status\":\"reference\",\"version\":1}]}";
    KnowledgeUserFile file = {"boss.json", DOCUMENT};
    KnowledgeSnapshot *snapshot = NULL;
    char message[256];
    if (knowledge_snapshot_build(&file, 1, &snapshot, message, sizeof message) != KNOWLEDGE_OK) {
        fprintf(stderr, "boss.json: %s\n", message);
    }
    assert(snapshot);
    return snapshot;
}

static void light(void) {
    const ComposerContext *context = test_context();
    ComposerResponse response;

    /* frustrated: dorian and a rhythm shift; a mode outside major and minor composes by the balanced development. */
    cJSON *document = compose(context, "frustrated", FRUSTRATED, &response);
    expect_brief(document, 132, "omt.material.dorian", "balanced");
    const cJSON *transform = member(document, "transform");
    assert(cJSON_IsNull(member(transform, "id")) && strcmp(member(transform, "material")->valuestring, "dorian") == 0);
    assert(cJSON_GetArraySize(member(transform, "motives")) == 1);
    assert(strcmp(member(cJSON_GetArrayItem(member(member(cJSON_GetArrayItem(member(transform, "motives"), 0), "chain"), "steps"), 0), "op")->valuestring,
                  "rhythm-shift") == 0);
    cJSON_Delete(document);
    composer_response_destroy(&response);

    /* boss: phrygian, tempo 168, the octave pulse, no operations. */
    document = compose(context, "boss", BOSS, &response);
    expect_brief(document, 168, "omt.material.phrygian", "balanced");
    assert(strcmp(member(document, "accompaniment")->valuestring, "michelle.pattern.octave-pulse") == 0);
    transform = member(document, "transform");
    assert(cJSON_GetArraySize(member(member(cJSON_GetArrayItem(member(transform, "motives"), 0), "chain"), "steps")) == 0);
    cJSON_Delete(document);
    composer_response_destroy(&response);

    /* The same preset by id from a user file: the same rewrite, the id in the echo. */
    KnowledgeSnapshot *snapshot = snapshot_with_boss();
    ComposerContext with_boss;
    memset(&with_boss, 0, sizeof with_boss);
    with_boss.knowledge = snapshot;
    document = compose(&with_boss, "id", "\"user.preset.boss\"", &response);
    expect_brief(document, 168, "omt.material.phrygian", "balanced");
    assert(strcmp(member(member(document, "transform"), "id")->valuestring, "user.preset.boss") == 0);
    cJSON_Delete(document);
    composer_response_destroy(&response);

    /* The refusals, each at its path. */
    expect_refused(&with_boss, "unknown id", "\"user.preset.nothing\"", "/transform", "'user.preset.nothing' is not a transformation preset");
    expect_refused(&with_boss, "id of another kind", "\"michelle.pattern.arpeggio-wave\"", "/transform", "is not a transformation preset");
    expect_refused(&with_boss, "tempo 10", "{\"tempo\": 10}", "/transform/tempo", "from 20 to 400");
    expect_refused(&with_boss, "register 3", "{\"register\": 3}", "/transform/register", "from -2 to 2");
    expect_refused(&with_boss, "register past the range", "{\"register\": -1, \"preferences\": {\"melody\": {\"range\": {\"low\": 40, \"high\": 64}}}}",
                   "/transform/register", "moves the melody's range to 28-52");
    expect_refused(&with_boss, "unknown operation", "{\"operations\": [{\"op\": \"nope\"}]}", "/transform/operations/0", "unknown operation 'nope'");
    expect_refused(&with_boss, "a motive the operation refuses", "{\"operations\": [{\"op\": \"repeat-feature\"}]}", "/transform/operations",
                   "refuses motive 'A'");
    expect_refused(&with_boss, "unknown member", "{\"tune\": 1}", "/transform/tune", "is not a member of a transformation preset");
    expect_refused(&with_boss, "bad preferences", "{\"preferences\": {\"blueprint\": {\"chords\": {\"sus4\": 99}}}}", "/transform/preferences/blueprint/chords/sus4", "");
    expect_refused(&with_boss, "not a string, object or null", "5", "/transform", "the id of a transformation preset");
    knowledge_snapshot_destroy(snapshot);

    /* "transform": null is the request without it, byte for byte. */
    ComposerResponse plain;
    ComposerResponse nulled;
    cJSON *a = compose(context, NULL, NULL, &plain);
    cJSON *b = compose(context, NULL, "null", &nulled);
    assert(strcmp(plain.json, nulled.json) == 0);
    assert(!cJSON_GetObjectItemCaseSensitive(a, "transform"));
    cJSON_Delete(a);
    cJSON_Delete(b);
    composer_response_destroy(&plain);
    composer_response_destroy(&nulled);
}

static void heavy(void) {
    const ComposerContext *context = test_context();
    ComposerResponse response;

    /* boss-minor: tempo 168, the blueprint development (minor is a mode the generator writes), the octave pulse. */
    cJSON *document = compose(context, "boss-minor", BOSS_MINOR, &response);
    expect_brief(document, 168, "omt.material.natural-minor", "blueprint");
    assert(strcmp(member(document, "accompaniment")->valuestring, "michelle.pattern.octave-pulse") == 0);
    assert(cJSON_GetArraySize(member(member(document, "transform"), "motives")) == 1);
    cJSON_Delete(document);
    composer_response_destroy(&response);

    /* sad: the augmentation is in the echo, the register moves the melody down an octave: its highest note is at most 72. */
    document = compose(context, "sad", SAD, &response);
    expect_brief(document, 66, "omt.material.natural-minor", "balanced");
    const cJSON *transform = member(document, "transform");
    const cJSON *steps = member(member(cJSON_GetArrayItem(member(transform, "motives"), 0), "chain"), "steps");
    assert(strcmp(member(cJSON_GetArrayItem(steps, 0), "op")->valuestring, "augment") == 0);
    assert(member(transform, "register")->valueint == -1);
    assert(member(member(member(member(document, "preferences"), "melody"), "range"), "high")->valueint == 72);
    assert(melody_highest(&response) <= 72);
    cJSON_Delete(document);
    composer_response_destroy(&response);
}

int main(int argc, char **argv) {
    const char *which = argc > 1 ? argv[1] : "light";
    if (strcmp(which, "heavy") == 0) {
        heavy();
    } else {
        light();
    }
    return 0;
}
