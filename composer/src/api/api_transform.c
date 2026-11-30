#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_composer/variant_registry.h>

#include "api_internal.h"

/* Transformation presets (K14, R-809, docs/transform.md): what a theme request's "transform" reads. */

/* The refusal path of a chain read from "operations": the wrapper's /steps segment is not in the request. */
static void drop_steps_segment(UrsatzError *error) {
    static const char WRAPPED[] = "/transform/operations/steps";
    size_t length = sizeof WRAPPED - 1;
    if (strncmp(error->path, WRAPPED, length) == 0 && (error->path[length] == '\0' || error->path[length] == '/')) {
        memmove(error->path + length - 6, error->path + length, strlen(error->path + length) + 1);
    }
}

static UrsatzStatus read_operations(const cJSON *operations, ApiTransform *out, UrsatzError *error) {
    if (!cJSON_IsArray(operations)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/transform/operations", "operations must be a list of {\"op\", \"params\"} steps");
    }
    if (cJSON_GetArraySize(operations) == 0) {
        return URSATZ_OK;
    }
    cJSON *wrapper = cJSON_CreateObject();
    if (!wrapper || !cJSON_AddItemReferenceToObject(wrapper, "steps", (cJSON *)operations)) {
        cJSON_Delete(wrapper);
        return api_fail_alloc(error);
    }
    UrsatzStatus status = api_read_variant_chain(wrapper, "/transform/operations", &out->chain, error);
    cJSON_Delete(wrapper);
    if (status != URSATZ_OK) {
        drop_steps_segment(error);
        return status;
    }
    out->has_chain = true;
    return URSATZ_OK;
}

static UrsatzStatus read_accompaniment(const cJSON *accompaniment, UrsatzError *error) {
    const cJSON *pattern = cJSON_GetObjectItemCaseSensitive(accompaniment, "pattern");
    const cJSON *voicing = cJSON_GetObjectItemCaseSensitive(accompaniment, "voicing");
    if (!cJSON_IsObject(accompaniment)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/transform/accompaniment", "accompaniment must be {\"pattern\": ..., \"voicing\": ...}");
    }
    if (!cJSON_IsString(pattern) || pattern->valuestring[0] == '\0') {
        return api_fail(error, URSATZ_ERR_REQUEST, "/transform/accompaniment/pattern", "the accompaniment of a preset needs a pattern");
    }
    if (voicing && !cJSON_IsNull(voicing) && (!cJSON_IsString(voicing) || voicing->valuestring[0] == '\0')) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/transform/accompaniment/voicing", "\"voicing\" must be the id of a voicing");
    }
    const cJSON *member = NULL;
    cJSON_ArrayForEach(member, accompaniment) {
        if (strcmp(member->string, "pattern") != 0 && strcmp(member->string, "voicing") != 0) {
            char path[96];
            snprintf(path, sizeof path, "/transform/accompaniment/%s", member->string);
            return api_fail(error, URSATZ_ERR_REQUEST, path, "'%s' is not a member of a preset's accompaniment", member->string);
        }
    }
    return URSATZ_OK;
}

static UrsatzStatus read_content(const cJSON *content, const KnowledgeSnapshot *knowledge, ApiTransform *out, UrsatzError *error) {
    const cJSON *member = NULL;
    cJSON_ArrayForEach(member, content) {
        const char *name = member->string;
        char path[96];
        snprintf(path, sizeof path, "/transform/%s", name);
        if (strcmp(name, "operations") == 0) {
            UrsatzStatus status = read_operations(member, out, error);
            if (status != URSATZ_OK) {
                return status;
            }
        } else if (strcmp(name, "mode") == 0) {
            const PitchMaterial *material;
            ApiMaterialKind kind;
            if (!cJSON_IsString(member) || strlen(member->valuestring) >= sizeof out->mode) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "mode must be the name of a material a key takes");
            }
            UrsatzStatus status = api_resolve_material(knowledge, "material", path, member->valuestring, 0, &material, &kind, error);
            if (status != URSATZ_OK) {
                return status;
            }
            snprintf(out->mode, sizeof out->mode, "%s", member->valuestring);
            out->has_mode = true;
        } else if (strcmp(name, "tempo") == 0) {
            if (!cJSON_IsNumber(member) || member->valuedouble != (double)(long)member->valuedouble || member->valuedouble < 20 ||
                member->valuedouble > 400) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "tempo must be a whole number from 20 to 400");
            }
            out->tempo = (long)member->valuedouble;
            out->has_tempo = true;
        } else if (strcmp(name, "register") == 0) {
            if (!cJSON_IsNumber(member) || member->valuedouble != (double)(int)member->valuedouble || member->valuedouble < -2 ||
                member->valuedouble > 2) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "register must be a whole number of octaves from -2 to 2");
            }
            out->register_octaves = (int)member->valuedouble;
        } else if (strcmp(name, "preferences") == 0) {
            if (!cJSON_IsObject(member)) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "preferences must be an object");
            }
        } else if (strcmp(name, "accompaniment") == 0) {
            UrsatzStatus status = read_accompaniment(member, error);
            if (status != URSATZ_OK) {
                return status;
            }
            out->has_accompaniment = true;
        } else {
            return api_fail(error, URSATZ_ERR_REQUEST, path,
                            "'%s' is not a member of a transformation preset: operations, mode, tempo, register, preferences, accompaniment", name);
        }
    }
    return URSATZ_OK;
}

UrsatzStatus api_read_transform(const cJSON *request, const KnowledgeSnapshot *knowledge, cJSON **content_out, ApiTransform *out,
                                UrsatzError *error) {
    memset(out, 0, sizeof *out);
    *content_out = NULL;
    const cJSON *transform = cJSON_GetObjectItemCaseSensitive(request, "transform");
    if (!transform || cJSON_IsNull(transform)) {
        return URSATZ_OK;
    }
    const cJSON *content = transform;
    if (cJSON_IsString(transform)) {
        const cJSON *entry = knowledge_snapshot_entry_json(knowledge, transform->valuestring);
        const cJSON *kind = cJSON_GetObjectItemCaseSensitive(entry, "kind");
        const cJSON *subtype = cJSON_GetObjectItemCaseSensitive(entry, "subtype");
        content = cJSON_GetObjectItemCaseSensitive(entry, "content");
        if (!entry || !cJSON_IsString(kind) || strcmp(kind->valuestring, "preset") != 0 || !cJSON_IsString(subtype) ||
            strcmp(subtype->valuestring, "transformation") != 0 || !cJSON_IsObject(content)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/transform", "'%s' is not a transformation preset", transform->valuestring);
        }
        if (strlen(transform->valuestring) >= sizeof out->id) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/transform", "'%s' is not a transformation preset", transform->valuestring);
        }
        snprintf(out->id, sizeof out->id, "%s", transform->valuestring);
    } else if (!cJSON_IsObject(transform)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/transform", "transform must be the id of a transformation preset, its content or null");
    }
    out->given = true;
    UrsatzStatus status = read_content(content, knowledge, out, error);
    if (status != URSATZ_OK) {
        return status;
    }
    *content_out = cJSON_Duplicate(content, true);
    return *content_out ? URSATZ_OK : api_fail_alloc(error);
}

/* --- the rewrite ----------------------------------------------------------- */

#define REGISTER_LOW_MIN 36
#define REGISTER_HIGH_MAX 108

static bool set_member(cJSON *object, const char *name, cJSON *value) {
    cJSON_DeleteItemFromObjectCaseSensitive(object, name);
    if (!value || !cJSON_AddItemToObject(object, name, value)) {
        cJSON_Delete(value);
        return false;
    }
    return true;
}

/* The object member of an object, made when it is not one. NULL on allocation failure. */
static cJSON *object_member(cJSON *object, const char *name) {
    cJSON *member = cJSON_GetObjectItemCaseSensitive(object, name);
    if (cJSON_IsObject(member)) {
        return member;
    }
    cJSON *made = cJSON_CreateObject();
    return set_member(object, name, made) ? made : NULL;
}

/* The content's preferences over the request's, member by member: a group or key the content gives replaces the request's. */
static bool merge_preferences(cJSON *request, const cJSON *content) {
    cJSON *preferences = object_member(request, "preferences");
    const cJSON *group = NULL;
    if (!preferences) {
        return false;
    }
    cJSON_ArrayForEach(group, content) {
        if (!cJSON_IsObject(group)) {
            if (!set_member(preferences, group->string, cJSON_Duplicate(group, true))) {
                return false;
            }
            continue;
        }
        cJSON *target = object_member(preferences, group->string);
        const cJSON *key = NULL;
        if (!target) {
            return false;
        }
        cJSON_ArrayForEach(key, group) {
            if (!set_member(target, key->string, cJSON_Duplicate(key, true))) {
                return false;
            }
        }
    }
    return true;
}

/* A refusal of the preferences reader moved under /transform when the preset gave preferences. */
static void under_transform(UrsatzError *error) {
    size_t length = strlen(error->path);
    if (strncmp(error->path, "/preferences", 12) == 0 && length + 10 < sizeof error->path) {
        memmove(error->path + 10, error->path, length + 1);
        memcpy(error->path, "/transform", 10);
    }
}

static bool blueprint_has_inner_voices(const cJSON *request) {
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(request, "blueprint");
    const cJSON *bars = cJSON_IsObject(blueprint) ? cJSON_GetObjectItemCaseSensitive(blueprint, "bars") : NULL;
    const cJSON *first = cJSON_IsArray(bars) ? cJSON_GetArrayItem(bars, 0) : NULL;
    const cJSON *inner = first ? cJSON_GetObjectItemCaseSensitive(first, "inner") : NULL;
    return inner && !cJSON_IsNull(inner);
}

UrsatzStatus api_theme_transform(cJSON *request, const KnowledgeSnapshot *knowledge, ApiTransform *out, UrsatzError *error) {
    cJSON *content = NULL;
    UrsatzStatus status = api_read_transform(request, knowledge, &content, out, error);
    if (status != URSATZ_OK || !out->given) {
        return status;
    }
    const cJSON *preferences = cJSON_GetObjectItemCaseSensitive(content, "preferences");
    const cJSON *accompaniment = cJSON_GetObjectItemCaseSensitive(content, "accompaniment");
    bool ok = true;
    if (out->has_mode) {
        cJSON_DeleteItemFromObjectCaseSensitive(request, "mode");
        ok = set_member(request, "material", cJSON_CreateString(out->mode));
    }
    if (ok && out->has_tempo) {
        ok = set_member(request, "tempo", cJSON_CreateNumber((double)out->tempo));
    }
    if (ok && preferences) {
        ok = merge_preferences(request, preferences);
    }
    if (!ok) {
        cJSON_Delete(content);
        return api_fail_alloc(error);
    }
    if (preferences || out->register_octaves != 0) {
        /* The rewritten request's preferences must read; the melody's range moves by the register. */
        ComposerPreferences scratch;
        bool present;
        if (!api_read_preferences_with_preset(request, &scratch, &present, NULL, 0, error)) {
            if (preferences) {
                under_transform(error);
            }
            cJSON_Delete(content);
            return URSATZ_ERR_REQUEST;
        }
        if (out->register_octaves != 0) {
            int low = scratch.melody.range_low + 12 * out->register_octaves;
            int high = scratch.melody.range_high + 12 * out->register_octaves;
            if (low < REGISTER_LOW_MIN || high > REGISTER_HIGH_MAX) {
                cJSON_Delete(content);
                return api_fail(error, URSATZ_ERR_REQUEST, "/transform/register",
                                "register %d moves the melody's range to %d-%d; the range lies within %d to %d", out->register_octaves, low,
                                high, REGISTER_LOW_MIN, REGISTER_HIGH_MAX);
            }
            cJSON *prefs = object_member(request, "preferences");
            cJSON *melody = prefs ? object_member(prefs, "melody") : NULL;
            cJSON *range = cJSON_CreateObject();
            ok = melody && range && cJSON_AddNumberToObject(range, "low", low) && cJSON_AddNumberToObject(range, "high", high) &&
                 set_member(melody, "range", range);
            if (!ok) {
                cJSON_Delete(content);
                return api_fail_alloc(error);
            }
        }
    }
    if (out->has_accompaniment) {
        if (blueprint_has_inner_voices(request)) {
            cJSON_Delete(content);
            return api_fail(error, URSATZ_ERR_REQUEST, "/transform/accompaniment",
                            "the accompaniment composes the inner voices: the blueprint gives them, so a preset cannot set an accompaniment");
        }
        cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(request, "blueprint");
        cJSON *holder = cJSON_IsObject(blueprint) ? blueprint : request;
        ok = set_member(holder, "accompaniment", cJSON_Duplicate(accompaniment, true));
        if (!ok) {
            cJSON_Delete(content);
            return api_fail_alloc(error);
        }
    }
    cJSON_Delete(content);
    return URSATZ_OK;
}
