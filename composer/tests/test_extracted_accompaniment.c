#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * Extracted accompaniments in a theme (P73 B10, R-793): the entries ursatz extract wrote from John Field's Nocturne 1 left hand (the Analyzer's B6 test) and
 * from the bass of ref-1-megaman are kept as fixtures (fixtures/patterns), added to the snapshot as her own entries and named as the accompaniment of a theme
 * request: the Field figure under a 6/8 theme on the blueprint-strategy motif of motif-6-8.json (`ursatz listen --what motifs --strategy blueprint --meter 6/8
 * --count 1 --seed 1`), the Mega Man bass under the u51 theme of the other P73 tests. Seeds 1 to 5 each; the counts that compose are pinned at the measured.
 */

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR must name composer/tests/fixtures"
#endif

#define FIELD_PINNED 5 /* measured: 5 of 5 */
#define MEGAMAN_PINNED 5 /* measured: 5 of 5 */

static char *read_fixture(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/patterns/%s", COMPOSER_FIXTURE_DIR, name);
    FILE *file = fopen(path, "rb");
    assert(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *text = calloc((size_t)size + 1, 1);
    assert(text && fread(text, 1, (size_t)size, file) == (size_t)size);
    fclose(file);
    return text;
}

/* A snapshot of the built-in entries and the entry of the fixture, as a user file. */
static KnowledgeSnapshot *snapshot_with(const char *fixture) {
    char *entry = read_fixture(fixture);
    size_t size = strlen(entry) + 160;
    char *document = malloc(size);
    snprintf(document, size, "{\"schema\":\"ursatz-knowledge\",\"schema_version\":1,\"source\":\"user\",\"entries\":[%s]}", entry);
    KnowledgeUserFile file = {fixture, document};
    KnowledgeSnapshot *snapshot = NULL;
    char message[256];
    if (knowledge_snapshot_build(&file, 1, &snapshot, message, sizeof message) != KNOWLEDGE_OK) {
        fprintf(stderr, "%s: %s\n", fixture, message);
    }
    assert(snapshot);
    free(document);
    free(entry);
    return snapshot;
}

/* The theme request of the 6/8 motif fixture, as ursatz listen builds it: key C, the motif's material, degrees, pickup and harmony in the basic slot. */
static char *request_6_8(unsigned long seed, const char *pattern) {
    char *text = read_fixture("motif-6-8.json");
    cJSON *document = cJSON_Parse(text);
    free(text);
    assert(document);
    const cJSON *analysis = cJSON_GetObjectItemCaseSensitive(document, "analysis");
    const cJSON *motive = cJSON_GetObjectItemCaseSensitive(document, "motive");
    const cJSON *degrees = cJSON_GetObjectItemCaseSensitive(analysis, "degrees_text");
    const cJSON *pickup = cJSON_GetObjectItemCaseSensitive(analysis, "pickup");
    const cJSON *harmony = cJSON_GetObjectItemCaseSensitive(motive, "harmony");
    assert(cJSON_IsString(degrees) && cJSON_IsString(pickup) && cJSON_IsString(harmony));
    char request[4096];
    snprintf(request, sizeof request,
             "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"major\", \"meter\": \"6/8\","
             " \"bars\": 8, \"development\": \"blueprint\", \"seed\": %lu, \"preferences\": {\"blueprint\": {\"candidates\": 1}},"
             " \"motives\": [{\"id\": \"M1\", \"form\": \"full\", \"degrees\": \"%s\", \"pickup\": \"%s\", \"harmony\": \"%s\", \"features\": [], \"role\": \"melodic\"}],"
             " \"slots\": {\"basic\": \"M1\"}, \"accompaniment\": {\"pattern\": \"%s\"}}",
             seed, degrees->valuestring, pickup->valuestring, harmony->valuestring, pattern);
    cJSON_Delete(document);
    return strdup(request);
}

static char *request_u51(unsigned long seed, const char *pattern) {
    char request[2048];
    snprintf(request, sizeof request,
             "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"minor\", \"meter\": \"4/4\","
             " \"bars\": 8, \"development\": \"blueprint\", \"seed\": %lu, \"preferences\": {\"blueprint\": {\"candidates\": 1}},"
             " \"motives\": [{\"id\": \"M1\", \"form\": \"full\", \"degrees\": \"5:q. 2:e 1:h 4:q. 3:e 2:h\", \"pickup\": \"0\", \"harmony\": \"I IV@4 V@6\","
             " \"features\": [], \"role\": \"melodic\"}], \"slots\": {\"basic\": \"M1\"}, \"accompaniment\": {\"pattern\": \"%s\"}}",
             seed, pattern);
    return strdup(request);
}

/* How many of seeds 1 to 5 compose a theme whose plan names the pattern. */
static unsigned composed(const char *fixture, const char *pattern, char *(*request_of)(unsigned long, const char *)) {
    KnowledgeSnapshot *snapshot = snapshot_with(fixture);
    ComposerContext context;
    memset(&context, 0, sizeof context);
    context.knowledge = snapshot;
    unsigned made = 0;
    for (unsigned long seed = 1; seed <= 5; seed++) {
        char *request = request_of(seed, pattern);
        ComposerResponse response;
        UrsatzStatus status = composer_api_theme(&context, request, NULL, &response);
        bool named = status == URSATZ_OK && response.plan_json && strstr(response.plan_json, pattern) != NULL;
        printf("%s seed %lu: %s\n", pattern, seed, named ? "composed" : (status == URSATZ_OK ? "composed without it" : response.error.message));
        made += named;
        composer_response_destroy(&response);
        free(request);
    }
    knowledge_snapshot_destroy(snapshot);
    return made;
}

int main(void) {
    unsigned field = composed("field-1-left-hand.json", "user.pattern.field-1-left-hand", request_6_8);
    unsigned megaman = composed("megaman-bass.json", "user.pattern.megaman-bass", request_u51);
    printf("the Field left hand under the 6/8 theme: %u of 5 seeds; the Mega Man bass under u51: %u of 5\n", field, megaman);
    assert(field >= FIELD_PINNED && megaman >= MEGAMAN_PINNED);
    printf("test_extracted_accompaniment: ok\n");
    return 0;
}
