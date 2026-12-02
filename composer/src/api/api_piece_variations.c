#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_composer/composer_api.h>
#include <plan/plan_json.h>
#include <plan/plan_state.h>
#include <ursatz_composer/variations.h>

#include "api_internal.h"
#include "api_style.h"
#include "api_piece.h"
#include "util/util.h"
#include <ursatz_composer/piece_plan_keys.h>

/*
 * Variations of one section of a loop plan (docs/api.md): the section is written again from one seed after another (as a
 * regenerate does, the seam and the loop's end included) and a version is kept when it sounds different from the plan and
 * from the ones kept before.
 */

typedef struct {
    PieceVersion version;
    unsigned long seed;
    uint64_t signature;
} Variation;

static void variations_destroy(Variation *items, size_t count) {
    for (size_t i = 0; i < count; i++) {
        api_piece_version_destroy(&items[i].version);
    }
}

/*
 * {"schema": "ursatz-piece-variations", "section", "lane", "brief", "variations": [{"index", "seed", "<first version>":
 * <version, its "plan" the plan object>, "loop_markers": {"start", "end"}}], "kept", "requested", "seeds_tried"}. The first
 * version is "loop" for the game loop and "piece" for a form with sizes, which has no loop markers.
 */
static UrsatzStatus variations_document(const KnowledgeSnapshot *knowledge, const PieceSpec *request, const PieceEdit *edit, const Variation *items, size_t kept,
                                  size_t tried, unsigned long requested, bool musicxml, cJSON **result, UrsatzError *error) {
    char lanes[64];
    GrowBrief brief;
    memset(&brief, 0, sizeof(brief));
    brief.tempo = request->tempo;
    brief.tempo_from = request->tempo_from;
    brief.material = request->request.key.material;
    brief.mode_from = request->mode_from;
    brief.has_density = composer_style_density(request->style, &brief.density);
    brief.without = request->without;
    brief.without_count = request->without_count;
    api_piece_lanes_name(edit, lanes, sizeof lanes);
    cJSON *document = cJSON_CreateObject();
    cJSON *list = cJSON_CreateArray();
    bool ok = document && cJSON_AddStringToObject(document, "schema", "ursatz-piece-variations") &&
              cJSON_AddStringToObject(document, "section", edit->section) && cJSON_AddStringToObject(document, "lane", lanes) &&
              api_add(document, "brief", api_brief_json(&brief)) && api_add(document, "variations", list);
    for (size_t i = 0; ok && i < kept; i++) {
        const Variation *variation = &items[i];
        cJSON *entry = cJSON_CreateObject();
        cJSON *loop = api_piece_version_json(request, &variation->version);
        cJSON *plan = api_piece_plan_object(knowledge, variation->version.plan);
        ok = entry && loop && plan && cJSON_ReplaceItemInObject(loop, "plan", plan);
        if (!ok) {
            cJSON_Delete(loop && plan ? NULL : plan);
        }
        ok = ok && cJSON_AddNumberToObject(entry, "index", (double)(i + 1)) &&
             cJSON_AddNumberToObject(entry, "seed", (double)variation->seed) &&
             api_add(entry, api_piece_first_version_name(request), loop);
        if (ok) {
            cJSON *markers = api_piece_loop_json(variation->version.plan);
            ok = !markers || api_add(entry, "loop_markers", markers);
        }
        if (ok && musicxml) {
            char *text = NULL;
            UrsatzStatus rendered = api_piece_musicxml(knowledge, request, variation->version.plan, &text, error);
            if (rendered != URSATZ_OK) {
                cJSON_Delete(entry);
                cJSON_Delete(document);
                return rendered;
            }
            ok = cJSON_AddStringToObject(entry, "musicxml", text) != NULL;
            free(text);
        }
        if (!ok || !cJSON_AddItemToArray(list, entry)) {
            cJSON_Delete(entry);
            ok = false;
        }
    }
    ok = ok && cJSON_AddNumberToObject(document, "kept", (double)kept) &&
         cJSON_AddNumberToObject(document, "requested", (double)requested) &&
         cJSON_AddNumberToObject(document, "seeds_tried", (double)tried);
    if (!ok) {
        cJSON_Delete(document);
        return api_fail_alloc(error);
    }
    *result = document;
    return URSATZ_OK;
}

/* "variations": {"section", "lanes", "count"}. */
static UrsatzStatus read_variations(const cJSON *root, PieceEdit *edit, unsigned long *count, UrsatzError *error) {
    const cJSON *variations = cJSON_GetObjectItemCaseSensitive(root, "variations");
    const char *section = NULL;
    bool present;
    if (!cJSON_IsObject(variations)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/variations", "the request needs \"variations\": {\"section\", \"lanes\", \"count\"}");
    }
    if (!api_request_string(variations, "/variations", "section", true, &section, error)) {
        return URSATZ_ERR_REQUEST;
    }
    if (!api_member_whole(variations, "count", 1, PIECE_VARIATIONS_MAX, count, &present, error)) {
        snprintf(error->path, sizeof error->path, "/variations/count");
        return URSATZ_ERR_REQUEST;
    }
    if (!present) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/variations/count", "the request needs \"count\": 1 to %d",
                        PIECE_VARIATIONS_MAX);
    }
    edit->section = section;
    return api_piece_read_lanes(cJSON_GetObjectItemCaseSensitive(variations, "lanes"), "/variations/lanes", edit, error);
}

UrsatzStatus composer_api_piece_variations(const ComposerContext *context, const char *request_json,
                                             const UrsatzJob *job, ComposerResponse *out) {
    memset(out, 0, sizeof *out);
    CommonPracticeMaterials materials;
    UrsatzStatus context_status = api_require_knowledge(context, &materials, &out->error);
    if (context_status != URSATZ_OK) {
        return context_status;
    }
    cJSON *root = NULL;
    PieceSpec *request = calloc(1, sizeof(*request));
    PieceEdit edit;
    Variation items[PIECE_VARIATIONS_MAX];
    char *plan_text = NULL;
    bool plain_midi = false;
    bool musicxml = false;
    bool check = false;
    bool present = false;
    bool seeded = false;
    unsigned long seed = 0;
    unsigned long requested = 0;
    const char *style = NULL;
    size_t kept = 0;
    size_t tried = 0;
    memset(&edit, 0, sizeof(edit));
    edit.path = "/variations";
    memset(items, 0, sizeof(items));
    UrsatzStatus status = request ? api_parse_request(request_json, &root, &out->error) : api_fail_alloc(&out->error);
    if (status == URSATZ_OK) {
        if (!api_member_bool(root, "check", &check, &present, &out->error) ||
            !api_member_bool(root, "plain_midi", &plain_midi, &present, &out->error) ||
            !api_member_bool(root, "musicxml", &musicxml, &present, &out->error) ||
            !api_member_whole(root, "seed", 0, PIECE_SEED_MAX, &seed, &seeded, &out->error) ||
            !api_member_string(root, "style", &style, &present, &out->error)) {
            status = URSATZ_ERR_REQUEST;
        }
        seed = seeded ? seed : api_default_seed();
    }
    if (status == URSATZ_OK) {
        status = read_variations(root, &edit, &requested, &out->error);
    }
    if (status == URSATZ_OK && !cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(root, "request"))) {
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/request", "the request needs \"request\": the piece request");
    }
    if (status == URSATZ_OK && !cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(root, "from"))) {
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/from", "the request needs \"from\": the loop plan to vary");
    }
    uint64_t original_signature = 0;
    if (status == URSATZ_OK) {
        plan_text = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(root, "from"));
        edit.text = plan_text;
        Plan *original = NULL;
        PlanJsonError plan_error;
        if (!plan_text) {
            status = api_fail_alloc(&out->error);
        } else if (plan_from_json_resolved(context->knowledge, plan_text, composer_plan_read_hooks(), &original, &plan_error) != PLAN_OK) {
            status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/from", "cannot read the loop plan: %s", plan_error.message);
        } else {
            original_signature = plan_signature(original);
            plan_destroy(original);
        }
    }
    if (status == URSATZ_OK) {
        status = api_piece_read_request(request, context->knowledge, &materials, cJSON_GetObjectItemCaseSensitive(root, "request"), "/request",
                                        style, plain_midi, job, &out->error);
    }
    if (status == URSATZ_OK) {
        status = api_piece_refuse_performed(request, &out->error);
    }
    if (status == URSATZ_OK && request->has_lines) {
        /* the lines of a section written again are Later (R-851): a variation is made without them */
        status = api_fail(&out->error, URSATZ_ERR_UNSATISFIABLE, "/request/lines",
                          "variations of a section are made without lines: take the lines out first");
    }
    unsigned total = (unsigned)(PIECE_SEEDS_PER_VARIATION * requested);
    for (size_t attempt = 0; status == URSATZ_OK && kept < requested && attempt < total; attempt++) {
        if (job_step(job, "variations", (unsigned)attempt, total)) {
            status = api_fail(&out->error, URSATZ_ERR_CANCELLED, "", "cancelled");
            break;
        }
        Variation *next = &items[kept];
        unsigned long used = (seed + attempt) & PIECE_SEED_MAX;
        PieceResult result;
        status = api_piece_regenerate_loop(request, &edit, check, used, &next->version, &result, &out->error);
        tried++;
        bool keep = status == URSATZ_OK && result == PIECE_OK;
        if (keep) {
            next->signature = plan_signature(next->version.plan);
            keep = next->signature != original_signature;
            for (size_t i = 0; keep && i < kept; i++) {
                keep = items[i].signature != next->signature;
            }
        }
        if (keep) {
            next->seed = used;
            kept++;
        } else {
            api_piece_version_destroy(&next->version);
        }
    }
    if (status == URSATZ_OK && kept == 0) {
        status = api_fail(&out->error, URSATZ_ERR_UNSATISFIABLE, "",
                          "no version of section '%s' that differs from the plan was found in %zu seeds from %lu", edit.section,
                          tried, seed);
    }
    if (status == URSATZ_OK) {
        cJSON *document = NULL;
        status = variations_document(context->knowledge, request, &edit, items, kept, tried, requested, musicxml, &document, &out->error);
        if (status == URSATZ_OK) {
            status = api_respond_json(out, document);
        }
    }
    variations_destroy(items, kept);
    if (request) {
        api_piece_request_destroy(request);
    }
    free(request);
    cJSON_free(plan_text);
    cJSON_Delete(root);
    if (status != URSATZ_OK) {
        UrsatzError error = out->error;
        composer_response_destroy(out);
        out->error = error;
    }
    return status;
}
