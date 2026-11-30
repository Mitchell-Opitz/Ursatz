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
 * Gate 2 of P72 (R-814), the joined motifs: the Knight and the Hornet (the motives of the join test) joined through composer_api_combine at four places and composed
 * as the basic slot of an 8-bar theme at seeds 1 to 10, one candidate: the Knight then the Hornet's notes 5 to 9 as a sentence in C minor; the Hornet's notes 0 to 4
 * then the Knight as a sentence and as a period in C major; the Knight's notes 0 to 3 then the Hornet's notes 0 to 2 as a sentence in C minor. A seed counts when
 * the theme composes; each of the four cases is pinned at least 9 of 10 (10 of 10 on the prototype, phases/P72-measure). Every theme that composes is made by the
 * blueprint development, and the sources of its first two bars are `motif`: bars 1 and 2 are the joined motive (R-739), not a restatement.
 * Run with `smoke` for the first case at seed 1 (the smoke test), with `measure` to print the counts and the sources.
 */

#define KNIGHT "1:e 3:e 5:e 3:e 1:q 5:q"
#define HORNET "5:q 6:e 5:e 4:q 3:q 2:e 3:e 4:e 2:e 7,:h"

typedef struct {
    const char *name;
    const char *first;  /* the first part: its degrees and segment (JSON, or "null" for the whole motive) */
    const char *first_segment;
    const char *second;
    const char *second_segment;
    const char *mode; /* major or minor: the combine's key and the theme's material */
    const char *into;
} Case;

#define PINNED 9 /* the least number of seeds 1 to 10 that must compose; 10 of 10 on the prototype */

static const Case CASES[] = {
    {"knight + hornet 5-9 sentence minor", KNIGHT, "null", HORNET, "{\"first\": 5, \"last\": 9}", "minor", "sentence"},
    {"hornet 0-4 + knight sentence major", HORNET, "{\"first\": 0, \"last\": 4}", KNIGHT, "null", "major", "sentence"},
    {"hornet 0-4 + knight period major", HORNET, "{\"first\": 0, \"last\": 4}", KNIGHT, "null", "major", "period"},
    {"knight 0-3 + hornet 0-2 sentence minor", KNIGHT, "{\"first\": 0, \"last\": 3}", HORNET, "{\"first\": 0, \"last\": 2}", "minor", "sentence"},
};
#define CASE_COUNT (sizeof(CASES) / sizeof(CASES[0]))

static bool MEASURE = false;

static const cJSON *member(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(item);
    return item;
}

/* The joined motive of a case through composer_api_combine: its degrees and pickup as the Composer writes them (the caller's buffers). */
static void join(const Case *item, char *degrees, size_t degrees_size, char *pickup, size_t pickup_size) {
    char request[1024];
    snprintf(request, sizeof request,
             "{\"meter\": \"4/4\", \"key\": \"C %s\", \"parts\": [{\"input\": {\"format\": \"degrees\", \"text\": \"%s\"}, \"segment\": %s}, "
             "{\"input\": {\"format\": \"degrees\", \"text\": \"%s\"}, \"segment\": %s}]}",
             item->mode, item->first, item->first_segment, item->second, item->second_segment);
    ComposerResponse response;
    UrsatzStatus status = composer_api_combine(test_context(), request, NULL, &response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "%s: %s (%s)\n", item->name, response.error.message, response.error.path);
    }
    assert(status == URSATZ_OK);
    cJSON *document = cJSON_Parse(response.json);
    assert(document);
    const cJSON *analysis = member(member(document, "motive"), "analysis");
    const char *text = member(analysis, "degrees_text")->valuestring;
    const char *start = member(analysis, "pickup")->valuestring;
    assert(strlen(text) < degrees_size && strlen(start) < pickup_size);
    snprintf(degrees, degrees_size, "%s", text);
    snprintf(pickup, pickup_size, "%s", start);
    cJSON_Delete(document);
    composer_response_destroy(&response);
}

/* What a theme that composed must say: the blueprint development, and `motif` as the source of bars 1 and 2. */
static void check_theme(const Case *item, unsigned long seed, const ComposerResponse *response) {
    cJSON *document = cJSON_Parse(response->json);
    assert(document);
    const char *development = member(member(document, "brief"), "development")->valuestring;
    const cJSON *theme = cJSON_GetArrayItem(member(document, "themes"), 0);
    assert(theme);
    const cJSON *sources = member(theme, "blueprint_sources");
    const char *bar_one = cJSON_GetArraySize(sources) > 1 ? cJSON_GetArrayItem(sources, 0)->valuestring : "";
    const char *bar_two = cJSON_GetArraySize(sources) > 1 ? cJSON_GetArrayItem(sources, 1)->valuestring : "";
    if (MEASURE) {
        char *all = cJSON_PrintUnformatted(sources);
        printf("  seed %lu: %s %s\n", seed, development, all);
        free(all);
    }
    if (strcmp(development, "blueprint") != 0 || strcmp(bar_one, "motif") != 0 || strcmp(bar_two, "motif") != 0) {
        fprintf(stderr, "%s seed %lu: development %s, sources of bars 1 and 2 %s and %s, wanted blueprint, motif and motif\n", item->name, seed, development,
                bar_one, bar_two);
        assert(false);
    }
    cJSON_Delete(document);
}

/* One case on seeds first to last: how many compose. */
static int sweep(const Case *item, unsigned long first, unsigned long last) {
    char degrees[256];
    char pickup[32];
    join(item, degrees, sizeof degrees, pickup, sizeof pickup);
    int composed = 0;
    for (unsigned long seed = first; seed <= last; seed++) {
        char request[2048];
        snprintf(request, sizeof request,
                 "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"%s\", \"key\": \"C\", \"material\": \"%s\", \"meter\": \"4/4\","
                 " \"bars\": 8, \"cadence\": \"PAC\", \"seed\": %lu, \"preferences\": {\"blueprint\": {\"candidates\": 1}},"
                 " \"motives\": [{\"id\": \"A\", \"form\": \"full\", \"degrees\": \"%s\", \"pickup\": \"%s\", \"role\": \"melodic\"}],"
                 " \"slots\": {\"basic\": \"A\"}}",
                 item->into, item->mode, seed, degrees, pickup);
        ComposerResponse response;
        UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
        if (status == URSATZ_OK) {
            composed++;
            check_theme(item, seed, &response);
        } else if (MEASURE) {
            printf("  seed %lu: %s\n", seed, response.error.message);
        }
        composer_response_destroy(&response);
    }
    printf("%s: %d of %lu composed\n", item->name, composed, last - first + 1);
    return composed;
}

int main(int argc, char **argv) {
    bool smoke = argc > 1 && strcmp(argv[1], "smoke") == 0;
    MEASURE = argc > 1 && strcmp(argv[1], "measure") == 0;
    for (size_t i = 0; i < (smoke ? 1 : CASE_COUNT); i++) {
        int composed = sweep(&CASES[i], 1, smoke ? 1 : 10);
        if (smoke) {
            assert(composed == 1);
        } else if (!MEASURE && composed < PINNED) {
            fprintf(stderr, "%s: %d composed, at least %d are pinned\n", CASES[i].name, composed, PINNED);
            return 1;
        }
    }
    printf("test_combined_motifs_sweep: ok\n");
    return 0;
}
