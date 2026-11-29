#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "api/api_seed.h"
#include "support/test_blueprint_check.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * The seeds of a theme request (P73 B1, R-789): the attempts of a request draw seeds no neighbouring request draws, so requests at seeds
 * 1 to 6 give six different melodies (slow, about 15 s; `fast` runs seeds 1 and 2, test_theme_seeds_smoke) (before, seed 1 and seed 2 both composed seed 3's theme); a request at the seed a theme names composes
 * that theme; attempt 0 is the request's seed and the attempts of neighbouring seeds never meet.
 */

#define SEEDS 6

static const char *const REQUEST =
    "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"minor\","
    " \"meter\": \"4/4\", \"bars\": 8, \"development\": \"blueprint\", \"seed\": %lu,"
    " \"preferences\": {\"blueprint\": {\"candidates\": 1}},"
    " \"motives\": [{\"id\": \"M1\", \"form\": \"full\", \"degrees\": \"5:q. 2:e 1:h 4:q. 3:e 2:h\", \"pickup\": \"0\","
    " \"harmony\": \"I IV@4 V@6\", \"features\": [], \"role\": \"melodic\"}], \"slots\": {\"basic\": \"M1\"}}";

/* Composes the request at a seed; returns the melody's hash and the seed the theme names. */
static uint64_t compose_at(unsigned long seed, unsigned long *composed_at) {
    char text[1500];
    snprintf(text, sizeof text, REQUEST, seed);
    ComposerResponse response;
    assert(composer_api_theme(test_context(), text, NULL, &response) == URSATZ_OK);
    cJSON *request = cJSON_Parse(text);
    cJSON *document = cJSON_Parse(response.json);
    assert(request && document && response.plan_json);
    const cJSON *theme_json = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(document, "themes"), 0);
    *composed_at = (unsigned long)cJSON_GetObjectItemCaseSensitive(theme_json, "seed")->valuedouble;
    static Theme theme;
    test_blueprint_read_theme(response.plan_json, request, &theme);
    assert(theme.note_count > 0);
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < theme.note_count; i++) {
        hash = (hash ^ (uint64_t)theme.notes[i].onset) * 1099511628211ULL;
        hash = (hash ^ (uint64_t)(theme.notes[i].pitch + 1000)) * 1099511628211ULL;
    }
    cJSON_Delete(document);
    cJSON_Delete(request);
    composer_response_destroy(&response);
    return hash;
}

/* The melodies of seeds 1 to `count` are pairwise different. */
static void test_neighbours_differ(size_t count) {
    uint64_t hashes[SEEDS];
    unsigned long composed[SEEDS];
    for (unsigned long seed = 1; seed <= count; seed++) {
        hashes[seed - 1] = compose_at(seed, &composed[seed - 1]);
    }
    for (size_t a = 0; a < count; a++) {
        for (size_t b = a + 1; b < count; b++) {
            if (hashes[a] == hashes[b]) {
                fprintf(stderr, "seeds %zu and %zu compose the same melody (at %lu and %lu)\n", a + 1, b + 1, composed[a], composed[b]);
            }
            assert(hashes[a] != hashes[b]);
        }
    }
}

/* A request at the seed a theme names composes that theme, at that seed. */
static void test_named_seed_reproduces(void) {
    unsigned long composed = 0;
    uint64_t first = compose_at(1, &composed);
    unsigned long again = 0;
    assert(compose_at(composed, &again) == first);
    assert(again == composed);
}

static void test_attempt_seeds(void) {
    for (unsigned long seed = 1; seed <= 100; seed++) {
        assert(api_seed_attempt(seed, 0) == seed);
        assert(api_seed_attempt(seed, 1) != api_seed_attempt(seed + 1, 0));
    }
}

int main(int argc, char **argv) {
    bool fast = argc > 1 && strcmp(argv[1], "fast") == 0; /* the smoke test: seeds 1 and 2 only (before R-789 both composed seed 3's theme) */
    test_attempt_seeds();
    test_neighbours_differ(fast ? 2 : SEEDS);
    test_named_seed_reproduces();
    printf("test_theme_seeds%s: ok\n", fast ? " fast" : "");
    return 0;
}
