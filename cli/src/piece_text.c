#include "piece_text.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "grow_text.h"
#include <common/json.h>

static double number_of(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

/* A time "2/1" as the text writes it: a whole number, else numerator/denominator. */
static void print_time(const char *time) {
    long long numerator = 0;
    long long denominator = 1;
    if (sscanf(time, "%lld/%lld", &numerator, &denominator) == 2 && denominator == 1) {
        printf("%lld", numerator);
    } else {
        printf("%s", time);
    }
}

static const char *yes_no(const cJSON *object, const char *name) {
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(object, name)) ? "yes" : "no";
}

static void print_version_text(const char *label, const cJSON *version) {
    printf("\n%s version\n", label);
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(version, "sections")) {
        /* A form whose sections the request gives names the part of a row, a form with sizes its role. */
        const char *part = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(row, "part")) ? common_json_string(row, "part") : common_json_string(row, "role");
        printf("  %-10s %-2s %-3s start ", common_json_string(row, "id"), part, common_json_string(row, "letter"));
        print_time(common_json_string(row, "start"));
        printf(", %.0f beats", number_of(row, "beats"));
        if (cJSON_IsString(cJSON_GetObjectItemCaseSensitive(row, "cadence"))) {
            printf(", cadence %s", common_json_string(row, "cadence"));
        }
        if (cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(row, "in_scope"))) {
            printf(" (kept)");
        } else if (cJSON_IsString(cJSON_GetObjectItemCaseSensitive(row, "heard"))) {
            printf(" (heard %s)", common_json_string(row, "heard"));
        }
        if (cJSON_IsString(cJSON_GetObjectItemCaseSensitive(row, "fill"))) {
            printf(", %s fill (%s)", common_json_string(row, "fill"), common_json_string(row, "source"));
        }
        if (cJSON_IsString(cJSON_GetObjectItemCaseSensitive(row, "returns"))) {
            printf(", returns %s", common_json_string(row, "returns"));
        }
        printf("\n");
    }
    const cJSON *score = cJSON_GetObjectItemCaseSensitive(version, "score");
    printf("  score %.0f/%.0f\n", number_of(score, "numerator"), number_of(score, "denominator"));
    const cJSON *seam = cJSON_GetObjectItemCaseSensitive(version, "seam");
    if (cJSON_IsObject(seam)) {
        printf("  seam: %.0f of 4 rules held (progression %s, no parallels %s, step %s, leading tone %s)\n", number_of(seam, "held"),
               yes_no(seam, "progression"), yes_no(seam, "no_parallels"), yes_no(seam, "step"), yes_no(seam, "leading_tone"));
    }
    const cJSON *check = cJSON_GetObjectItemCaseSensitive(version, "analyzer_check");
    if (cJSON_IsObject(check)) {
        printf("  analyzer check: %.0f of %.0f agreed\n", number_of(check, "agreed"), number_of(check, "planned"));
    }
    const cJSON *distance = cJSON_GetObjectItemCaseSensitive(version, "style_distance");
    if (cJSON_IsObject(distance)) {
        printf("\nstyle distance (the Analyzer's, 0 is the style, 1 is nothing alike)\n");
        static const char *const NAMES[] = {"harmony", "rhythm", "melody", "form", "overall"};
        for (size_t i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
            const cJSON *value = cJSON_GetObjectItemCaseSensitive(distance, NAMES[i]);
            if (cJSON_IsNumber(value)) {
                printf("  %-8s %.4f\n", NAMES[i], value->valuedouble);
            }
        }
    }
}

/* The energy line and one line a pass of a game loop's `passes` (R-847): the level, the lines that play and the intensity (the numerator over the denominator, "-" when null). */
static void print_passes(const cJSON *passes) {
    const cJSON *holds = cJSON_GetObjectItemCaseSensitive(passes, "holds");
    printf("energy %s, %s\n", common_json_string(passes, "energy"), cJSON_IsTrue(holds) ? "holds" : "does not hold");
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(passes, "rows")) {
        const char *dynamic = common_json_string(row, "dynamic");
        printf("pass %.0f: %s, plays ", number_of(row, "pass"), dynamic[0] != '\0' ? dynamic : "-");
        const cJSON *line = NULL;
        bool first = true;
        cJSON_ArrayForEach(line, cJSON_GetObjectItemCaseSensitive(row, "plays")) {
            printf("%s%s", first ? "" : ", ", cJSON_IsString(line) ? line->valuestring : "");
            first = false;
        }
        const cJSON *intensity = cJSON_GetObjectItemCaseSensitive(row, "intensity");
        const double denominator = number_of(intensity, "denominator");
        if (cJSON_IsObject(intensity) && denominator > 0) {
            printf(", intensity %.2f\n", number_of(intensity, "numerator") / denominator);
        } else {
            printf(", intensity -\n");
        }
    }
}

void cli_print_piece_text(const cJSON *document, const char *const *files, size_t file_count) {
    printf("piece in %s, meter %s, seed %.0f\n", common_json_string(document, "key"), common_json_string(document, "meter"), number_of(document, "seed"));
    cli_print_brief_json(cJSON_GetObjectItemCaseSensitive(document, "brief"));
    const cJSON *regenerated = cJSON_GetObjectItemCaseSensitive(document, "regenerated");
    if (cJSON_IsObject(regenerated)) {
        const char *lane = common_json_string(regenerated, "lane");
        printf("regenerated %s of section %s\n", strcmp(lane, "all") == 0 ? "all lanes" : lane, common_json_string(regenerated, "section"));
    } else if (regenerated) {
        printf(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(document, "versions"), "ending")
                   ? "regenerated nothing; the ending version is built again\n"
                   : "regenerated nothing; the plan is as it was\n");
    }
    const cJSON *loop = cJSON_GetObjectItemCaseSensitive(document, "loop");
    if (cJSON_IsObject(loop)) {
        printf("loop from ");
        print_time(common_json_string(loop, "start"));
        printf(" to ");
        print_time(common_json_string(loop, "end"));
        printf(" (whole notes)\n");
    }
    const cJSON *passes = cJSON_GetObjectItemCaseSensitive(document, "passes");
    if (cJSON_IsObject(passes)) {
        print_passes(passes);
    }
    const cJSON *versions = cJSON_GetObjectItemCaseSensitive(document, "versions");
    const cJSON *version = NULL;
    cJSON_ArrayForEach(version, versions) {
        print_version_text(version->string, version);
    }
    for (size_t i = 0; i < file_count; i++) {
        printf("wrote %s\n", files[i]);
    }
}

const cJSON *cli_piece_variation_version(const cJSON *item) {
    const cJSON *loop = cJSON_GetObjectItemCaseSensitive(item, "loop");
    return loop ? loop : cJSON_GetObjectItemCaseSensitive(item, "piece");
}

void cli_print_piece_variations_text(const cJSON *document, const char *const *plans, const char *const *midis,
                                     const char *const *musicxmls) {
    printf("%s of section %s\n", strcmp(common_json_string(document, "lane"), "harmony") == 0 ? "harmonizations" : "variations",
           common_json_string(document, "section"));
    const cJSON *item = NULL;
    size_t at = 0;
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(document, "variations")) {
        const cJSON *loop = cli_piece_variation_version(item);
        const cJSON *score = cJSON_GetObjectItemCaseSensitive(loop, "score");
        printf("variation %zu  seed %.0f  score %.0f/%.0f", ++at, number_of(item, "seed"), number_of(score, "numerator"),
               number_of(score, "denominator"));
        const cJSON *seam = cJSON_GetObjectItemCaseSensitive(loop, "seam");
        if (cJSON_IsObject(seam)) {
            printf("  seam %.0f of 4 rules held", number_of(seam, "held"));
        }
        printf("\n");
    }
    printf("kept %.0f of %.0f, %.0f seeds tried\n", number_of(document, "kept"), number_of(document, "requested"),
           number_of(document, "seeds_tried"));
    for (size_t i = 0; i < at; i++) {
        printf("wrote %s, %s, %s\n", plans[i], midis[i], musicxmls[i]);
    }
}
