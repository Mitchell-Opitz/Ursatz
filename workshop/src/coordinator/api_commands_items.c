#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <common/json.h>

#include "composition/combine.h"
#include "composition/restore.h"
#include "composition/forms.h"
#include "base/knowledge.h"
#include "coordinator/dispatch.h"
#include "settings/settings_resolve.h"

/* The commands over projects, items and subjects (R-646). */

static UrsatzStatus material_failure(UrsatzError *error, UrsatzStatus status) {
    return workshop_call_fail_service(error, status, "material store failure");
}

static UrsatzStatus empty_reply(WorkshopReply *reply, UrsatzError *error) {
    return workshop_reply_object(reply) ? URSATZ_OK : workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
}

/* --- projects -------------------------------------------------------------------------------------------------------------------- */

WORKSHOP_HANDLER(workshop_c_project_create) {
    bool bad = false;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *description = workshop_param_string(call->params, "description", &bad);
    if (bad || !name) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "name is required; name and description are strings");
    }
    cJSON *project = NULL;
    UrsatzStatus result = workshop_material_project_create(name, description, &project);
    return result == URSATZ_OK ? workshop_reply_member(reply, "project", project, error) : material_failure(error, result);
}

WORKSHOP_HANDLER(workshop_c_project_update) {
    bool bad = false;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *description = workshop_param_string(call->params, "description", &bad);
    if (bad || (!name && !description)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "give name and/or description as strings");
    }
    cJSON *project = NULL;
    UrsatzStatus result = workshop_material_project_update(call->target, name, description, &project);
    return result == URSATZ_OK ? workshop_reply_member(reply, "project", project, error) : material_failure(error, result);
}

WORKSHOP_HANDLER(workshop_c_project_delete) {
    UrsatzStatus result = workshop_material_project_delete(call->target);
    return result == URSATZ_OK ? empty_reply(reply, error) : material_failure(error, result);
}

/* --- items ----------------------------------------------------------------------------------------------------------------------- */

/* The item answer: {"item": ..., "analysis_error"?} where the Composer was unavailable. */
static UrsatzStatus item_reply(WorkshopReply *reply, cJSON *item, const char *analysis_error, UrsatzError *error) {
    if (item && analysis_error[0]) {
        cJSON_AddStringToObject(item, "analysis_error", analysis_error);
    }
    return workshop_reply_member(reply, "item", item, error);
}

/* The Composer's refusal of a motif body, or an allocation failure, as the failure of the command. */
static UrsatzStatus analysis_failure(WorkshopMotifAnalysis analysis, const char *refusal, const char *path, UrsatzError *error) {
    return analysis == WORKSHOP_MOTIF_ANALYSIS_REFUSED ? workshop_call_fail(error, URSATZ_ERR_REQUEST, path, "%s", refusal)
                                                       : workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
}

/* A new item of params type, name, project_id, body and note?; a motif's body is analyzed first. */
WORKSHOP_HANDLER(workshop_c_item_create) {
    bool bad = false;
    const char *type = workshop_param_string(call->params, "type", &bad);
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *project_id = workshop_param_string(call->params, "project_id", &bad);
    const char *note = workshop_param_string(call->params, "note", &bad);
    const char *form = workshop_param_string(call->params, "form", &bad);
    const cJSON *params_body = cJSON_GetObjectItemCaseSensitive(call->params, "body");
    if (bad || !type || !name || !project_id || !cJSON_IsObject(params_body)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "type, name, project_id and an object body are required; note and form are strings");
    }
    if (form && form[0] != '\0' && strcmp(type, "piece") != 0) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/form", "only a piece is made from a form");
    }
    cJSON *version_body = cJSON_Duplicate(params_body, true);
    if (!version_body) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    if (form && form[0] != '\0') {
        char form_message[160];
        if (!workshop_form_apply(form, version_body, form_message, sizeof form_message)) {
            cJSON_Delete(version_body);
            return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/form", "%s", form_message);
        }
    }
    char analysis_error[WORKSHOP_MOTIF_ANALYSIS_ERROR_SIZE];
    char refusal[512] = "";
    char refusal_path[128] = "";
    WorkshopMotifAnalysis stored_check = workshop_motif_check_stored(version_body, refusal, sizeof(refusal), refusal_path, sizeof(refusal_path));
    if (stored_check != WORKSHOP_MOTIF_ANALYSIS_DONE) {
        cJSON_Delete(version_body);
        return analysis_failure(stored_check, refusal, refusal_path, error);
    }
    WorkshopMotifAnalysis analysis =
        workshop_motif_analyze_body(version_body, NULL, analysis_error, refusal, sizeof(refusal), refusal_path, sizeof(refusal_path));
    if (analysis != WORKSHOP_MOTIF_ANALYSIS_DONE) {
        cJSON_Delete(version_body);
        return analysis_failure(analysis, refusal, refusal_path, error);
    }
    cJSON *item = NULL;
    /* A new motif's or theme's first version is noted "Created" unless the caller gives a note. */
    const char *first_note = workshop_motif_first_note(type, note);
    UrsatzStatus result = workshop_material_item_create_noted(type, name, project_id, version_body, first_note, &item);
    cJSON_Delete(version_body);
    return result == URSATZ_OK ? item_reply(reply, item, analysis_error, error) : material_failure(error, result);
}

/* Renames an item and/or moves it to another project: params name and project_id. */
WORKSHOP_HANDLER(workshop_c_item_update) {
    bool bad = false;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *project_id = workshop_param_string(call->params, "project_id", &bad);
    if (bad || (!name && !project_id)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "give name and/or project_id as strings");
    }
    /* The project is checked up front, so a bad second field cannot leave the rename applied. */
    cJSON *item = NULL;
    UrsatzStatus result = URSATZ_OK;
    if (project_id) {
        cJSON *project = NULL;
        result = workshop_material_project_get(project_id, &project);
        cJSON_Delete(project);
    }
    if (result == URSATZ_OK && name) {
        result = workshop_material_item_rename(call->target, name, &item);
    }
    if (result == URSATZ_OK && project_id) {
        cJSON_Delete(item);
        item = NULL;
        result = workshop_material_item_move(call->target, project_id, &item);
    }
    if (result != URSATZ_OK) {
        cJSON_Delete(item);
        return material_failure(error, result);
    }
    return workshop_reply_member(reply, "item", item, error);
}

/* Deletes an item and its variants; params force (true, or "1") deletes it although other items use it. A refusal lists them as used_by. */
WORKSHOP_HANDLER(workshop_c_item_delete) {
    const cJSON *force = cJSON_GetObjectItemCaseSensitive(call->params, "force");
    bool forced = false;
    if (!common_json_bool(call->params, "force", &forced)) {
        forced = cJSON_IsString(force) && strcmp(force->valuestring, "1") == 0; /* the route's ?force=1 */
    }
    UrsatzStatus result = workshop_material_item_delete(call->target, forced);
    if (result == URSATZ_ERR_CONFLICT) {
        UrsatzStatus failed = material_failure(error, result);
        cJSON *used_by = NULL;
        if (workshop_material_delete_blockers(call->target, &used_by) == URSATZ_OK) {
            workshop_reply_member(reply, "used_by", used_by, NULL);
        }
        return failed;
    }
    return result == URSATZ_OK ? empty_reply(reply, error) : material_failure(error, result);
}

/* A new version of an item: params body and note (every version of a motif or a theme says what changed). */
WORKSHOP_HANDLER(workshop_c_item_save) {
    bool bad = false;
    const char *note = workshop_param_string(call->params, "note", &bad);
    const cJSON *params_body = cJSON_GetObjectItemCaseSensitive(call->params, "body");
    if (bad || !cJSON_IsObject(params_body)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "an object body is required; note is a string");
    }
    cJSON *version_body = cJSON_Duplicate(params_body, true);
    if (!version_body) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    char analysis_error[WORKSHOP_MOTIF_ANALYSIS_ERROR_SIZE];
    char refusal[512] = "";
    char refusal_path[128] = "";
    WorkshopMotifAnalysis stored_check = workshop_motif_check_stored(version_body, refusal, sizeof(refusal), refusal_path, sizeof(refusal_path));
    if (stored_check != WORKSHOP_MOTIF_ANALYSIS_DONE) {
        cJSON_Delete(version_body);
        return analysis_failure(stored_check, refusal, refusal_path, error);
    }
    /* The previous version tells whether proposed segments are to be proposed again (R-312). */
    cJSON *previous_meta = NULL;
    cJSON *previous_body = NULL;
    if (workshop_material_item_get(call->target, &previous_meta, &previous_body) != URSATZ_OK) {
        previous_body = NULL;
    }
    bool noted = workshop_motif_version_note_ok(common_json_string(previous_meta, "type"), note);
    cJSON_Delete(previous_meta);
    if (!noted) {
        cJSON_Delete(previous_body);
        cJSON_Delete(version_body);
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/note", "give a version note");
    }
    WorkshopMotifAnalysis analysis = workshop_motif_analyze_body(version_body, previous_body, analysis_error, refusal, sizeof(refusal),
                                                                 refusal_path, sizeof(refusal_path));
    cJSON_Delete(previous_body);
    if (analysis != WORKSHOP_MOTIF_ANALYSIS_DONE) {
        cJSON_Delete(version_body);
        return analysis_failure(analysis, refusal, refusal_path, error);
    }
    cJSON *item = NULL;
    UrsatzStatus result = workshop_material_item_add_version(call->target, version_body, note, &item);
    cJSON_Delete(version_body);
    return result == URSATZ_OK ? item_reply(reply, item, analysis_error, error) : material_failure(error, result);
}

/* Analyzes the current version of a motif again and saves the result as a new version (versions are never rewritten, R-130). A refusal
 * writes nothing. */
WORKSHOP_HANDLER(workshop_c_item_reanalyze) {
    cJSON *meta = NULL;
    cJSON *version_body = NULL;
    UrsatzStatus result = workshop_material_item_get(call->target, &meta, &version_body);
    if (result != URSATZ_OK) {
        return material_failure(error, result);
    }
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(meta, "type");
    bool motif = cJSON_IsString(type) && strcmp(type->valuestring, "motif") == 0;
    cJSON_Delete(meta);
    if (!motif) {
        cJSON_Delete(version_body);
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "only motifs are analyzed");
    }
    char analysis_error[WORKSHOP_MOTIF_ANALYSIS_ERROR_SIZE];
    char refusal[512] = "";
    char refusal_path[128] = "";
    WorkshopMotifAnalysis analysis =
        workshop_motif_analyze_body(version_body, NULL, analysis_error, refusal, sizeof(refusal), refusal_path, sizeof(refusal_path));
    if (analysis != WORKSHOP_MOTIF_ANALYSIS_DONE) {
        cJSON_Delete(version_body);
        return analysis_failure(analysis, refusal, refusal_path, error);
    }
    cJSON *item = NULL;
    result = workshop_material_item_add_version(call->target, version_body, "Re-analyzed", &item);
    cJSON_Delete(version_body);
    return result == URSATZ_OK ? item_reply(reply, item, analysis_error, error) : material_failure(error, result);
}

/* An item's use of a source moves to the source's current version. params source_id. */
WORKSHOP_HANDLER(workshop_c_item_update_use) {
    const char *source_id = NULL;
    if (!workshop_param_require_string(call->params, "source_id", &source_id, error)) {
        return URSATZ_ERR_REQUEST;
    }
    cJSON *item = NULL;
    UrsatzStatus result = workshop_material_update_use(call->target, source_id, &item);
    return result == URSATZ_OK ? workshop_reply_member(reply, "item", item, error) : material_failure(error, result);
}

/*
 * Applies a composed harmony plan (R-767): params harmony (an hrm- id), version, section (a piece's section name; refused for a theme) and note. A new
 * version of the target holds the reference ({"$item": {item_id, version}}) as a theme's chords or the named section's harmony, and the use of the
 * harmony version, in one transaction. Refused when the harmony version is not composed, the target is no theme or piece, or the section is unknown.
 */
WORKSHOP_HANDLER(workshop_c_item_apply_harmony) {
    bool bad = false;
    const char *harmony_id = NULL;
    const char *section_name = workshop_param_string(call->params, "section", &bad);
    const char *note = workshop_param_string(call->params, "note", &bad);
    const cJSON *version_member = cJSON_GetObjectItemCaseSensitive(call->params, "version");
    if (bad || !workshop_param_require_string(call->params, "harmony", &harmony_id, error)) {
        return bad ? workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "section and note are strings") : URSATZ_ERR_REQUEST;
    }
    if (!cJSON_IsNumber(version_member) || version_member->valuedouble < 1 || version_member->valuedouble != (double)(int)version_member->valuedouble) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/version", "version is a whole number from 1");
    }
    int version = version_member->valueint;
    cJSON *harmony_version = NULL;
    UrsatzStatus result = workshop_material_item_get_version(harmony_id, version, &harmony_version);
    if (result != URSATZ_OK) {
        return workshop_call_fail(error, result == URSATZ_ERR_NOT_FOUND ? URSATZ_ERR_NOT_FOUND : URSATZ_ERR_REQUEST, "/params/harmony", "no version %d of the harmony item %s", version, harmony_id);
    }
    bool composed = cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(harmony_version, "result"), "harmony"));
    cJSON_Delete(harmony_version);
    cJSON *meta = NULL;
    cJSON *body = NULL;
    result = workshop_material_item_get(call->target, &meta, &body);
    if (result != URSATZ_OK) {
        return material_failure(error, result);
    }
    const char *type = common_json_string(meta, "type");
    bool theme = strcmp(type, "theme") == 0;
    bool piece = strcmp(type, "piece") == 0;
    cJSON *request = cJSON_GetObjectItemCaseSensitive(body, "request");
    cJSON *reference = cJSON_CreateObject();
    cJSON *inner = reference ? cJSON_AddObjectToObject(reference, "$item") : NULL;
    UrsatzStatus refused = URSATZ_OK;
    if (!theme && !piece) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "the target is not a theme or a piece");
    } else if (!composed) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/version", "the harmony version is not composed");
    } else if (theme && section_name != NULL) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/section", "a theme has no sections; leave section out");
    } else if (piece && section_name == NULL) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/section", "a piece needs the section the chords go to");
    } else if (!cJSON_IsObject(request) || !inner || !cJSON_AddStringToObject(inner, "item_id", harmony_id) || !cJSON_AddNumberToObject(inner, "version", version)) {
        refused = workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    } else if (theme) {
        cJSON_DeleteItemFromObjectCaseSensitive(request, "chords");
        cJSON_AddItemToObject(request, "chords", reference);
        reference = NULL;
    } else {
        cJSON *section = NULL;
        cJSON *found = NULL;
        cJSON_ArrayForEach(section, cJSON_GetObjectItemCaseSensitive(request, "sections")) {
            const char *id = common_json_string(section, "id");
            id = id[0] != '\0' ? id : common_json_string(section, "name");
            if (strcmp(id, section_name) == 0) {
                found = section;
            }
        }
        if (!found) {
            refused = workshop_call_fail(error, URSATZ_ERR_NOT_FOUND, "/params/section", "the piece has no section '%s'", section_name);
        } else {
            cJSON_DeleteItemFromObjectCaseSensitive(found, "harmony");
            cJSON_AddItemToObject(found, "harmony", reference);
            reference = NULL;
        }
    }
    cJSON_Delete(reference);
    cJSON_Delete(meta);
    if (refused != URSATZ_OK) {
        cJSON_Delete(body);
        return refused;
    }
    char text[600];
    snprintf(text, sizeof(text), "%s", note && note[0] ? note : "Applied a harmony plan");
    cJSON *item = NULL;
    result = workshop_material_item_add_version(call->target, body, text, &item);
    cJSON_Delete(body);
    return result == URSATZ_OK ? workshop_reply_member(reply, "item", item, error) : material_failure(error, result);
}

/* The request of a theme made from a motif by a preset: the motif as the basic slot, the preset as the transform (R-810). NULL on allocation failure. */
static cJSON *preset_request_of_motif(const char *item_id, int version, const cJSON *motif, const char *into, int bars, const char *preset_id) {
    const char *material = common_json_string(motif, "material");
    cJSON *request = cJSON_CreateObject();
    cJSON *motives = request ? cJSON_AddArrayToObject(request, "motives") : NULL;
    cJSON *entry = motives ? cJSON_CreateObject() : NULL;
    cJSON *reference = entry ? cJSON_CreateObject() : NULL;
    cJSON *inner = reference ? cJSON_AddObjectToObject(reference, "$item") : NULL;
    cJSON *slots = NULL;
    bool ok = inner && cJSON_AddStringToObject(inner, "item_id", item_id) && cJSON_AddNumberToObject(inner, "version", version) &&
              cJSON_AddStringToObject(entry, "id", "m") && cJSON_AddItemToObject(entry, "$item", cJSON_Duplicate(inner, true)) &&
              cJSON_AddItemToArray(motives, entry);
    if (ok) {
        entry = NULL;
        slots = cJSON_AddObjectToObject(request, "slots");
    }
    ok = ok && slots && cJSON_AddStringToObject(slots, "basic", "m") && cJSON_AddStringToObject(request, "schema", "ursatz-theme-request") &&
         cJSON_AddNumberToObject(request, "schema_version", 2) && cJSON_AddStringToObject(request, "into", into) &&
         cJSON_AddStringToObject(request, "key", "C") && cJSON_AddStringToObject(request, "material", material[0] != '\0' ? material : "major") &&
         cJSON_AddStringToObject(request, "meter", common_json_string(motif, "meter")) && cJSON_AddNumberToObject(request, "bars", bars) &&
         cJSON_AddStringToObject(request, "cadence", "PAC") && cJSON_AddStringToObject(request, "transform", preset_id);
    cJSON_Delete(reference);
    cJSON_Delete(entry);
    if (!ok) {
        cJSON_Delete(request);
        return NULL;
    }
    return request;
}

/*
 * Applies a transformation preset (R-810): params preset (a snapshot entry of kind preset), version (the target's, default its current), name, into
 * (sentence or period) and bars (4 to 16) for a motif, note. A new theme item in the target's project: for a theme target its request with `transform`
 * the preset's id, for a motif target a request that takes the motif as its basic motive; `derived` {source_item, source_version, preset}. Nothing is
 * composed: the caller sends item.compose.
 */
WORKSHOP_HANDLER(workshop_c_item_apply_preset) {
    bool bad = false;
    const char *preset_id = NULL;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *into = workshop_param_string(call->params, "into", &bad);
    const char *note = workshop_param_string(call->params, "note", &bad);
    const cJSON *version_member = cJSON_GetObjectItemCaseSensitive(call->params, "version");
    const cJSON *bars_member = cJSON_GetObjectItemCaseSensitive(call->params, "bars");
    if (bad || !workshop_param_require_string(call->params, "preset", &preset_id, error)) {
        return bad ? workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "name, into and note are strings") : URSATZ_ERR_REQUEST;
    }
    const cJSON *preset = workshop_knowledge_snapshot() ? knowledge_snapshot_entry_json(workshop_knowledge_snapshot(), preset_id) : NULL;
    if (!preset || strcmp(common_json_string(preset, "kind"), "preset") != 0 || strcmp(common_json_string(preset, "subtype"), "transformation") != 0) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/preset", "no transformation preset %s", preset_id);
    }
    const char *preset_name = common_json_string(preset, "name");
    cJSON *meta = NULL;
    cJSON *body = NULL;
    UrsatzStatus result;
    if (cJSON_IsNumber(version_member)) {
        result = workshop_material_item_get(call->target, &meta, NULL);
        if (result == URSATZ_OK) {
            result = workshop_material_item_get_version(call->target, version_member->valueint, &body);
        }
    } else {
        result = workshop_material_item_get(call->target, &meta, &body);
    }
    if (result != URSATZ_OK) {
        cJSON_Delete(meta);
        return material_failure(error, result);
    }
    int version = cJSON_IsNumber(version_member) ? version_member->valueint : (int)cJSON_GetObjectItemCaseSensitive(meta, "current_version")->valuedouble;
    const char *type = common_json_string(meta, "type");
    bool theme = strcmp(type, "theme") == 0;
    const cJSON *motif = cJSON_GetObjectItemCaseSensitive(body, "motif");
    cJSON *request = NULL;
    UrsatzStatus refused = URSATZ_OK;
    if (!theme && strcmp(type, "motif") != 0) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "the target is not a motif or a theme");
    } else if (theme && (into || bars_member)) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, into ? "/params/into" : "/params/bars",
                                     "a theme keeps its form and length: into and bars are for a motif");
    } else if (!theme && (strcmp(common_json_string(motif, "form"), "full") != 0 || strcmp(common_json_string(motif, "role"), "melodic") != 0)) {
        refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "a preset is applied to a full melodic motif");
    } else if (theme) {
        request = cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(body, "request"), true);
        if (!cJSON_IsObject(request)) {
            cJSON_Delete(request);
            request = NULL;
            refused = workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "the theme has no request");
        } else {
            cJSON_DeleteItemFromObjectCaseSensitive(request, "transform");
            if (!cJSON_AddStringToObject(request, "transform", preset_id)) {
                refused = workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
            }
        }
    } else {
        request = preset_request_of_motif(call->target, version, motif, into ? into : "sentence", cJSON_IsNumber(bars_member) ? bars_member->valueint : 8, preset_id);
        if (!request) {
            refused = workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
        }
    }
    cJSON *new_body = refused == URSATZ_OK ? cJSON_CreateObject() : NULL;
    cJSON *derived = new_body ? cJSON_CreateObject() : NULL;
    const cJSON *brief = theme ? cJSON_GetObjectItemCaseSensitive(body, "brief") : NULL;
    bool ok = refused != URSATZ_OK || (new_body && derived && cJSON_AddArrayToObject(new_body, "uses") &&
                                       cJSON_AddItemToObject(new_body, "request", request) && cJSON_AddStringToObject(derived, "source_item", call->target) &&
                                       cJSON_AddNumberToObject(derived, "source_version", version) && cJSON_AddStringToObject(derived, "preset", preset_id));
    if (refused == URSATZ_OK && ok) {
        request = NULL;
        if (brief && !cJSON_IsNull(brief)) {
            ok = cJSON_AddItemToObject(new_body, "brief", cJSON_Duplicate(brief, true));
        }
        ok = ok && cJSON_AddItemToObject(new_body, "derived", derived);
        derived = ok ? NULL : derived;
    }
    cJSON_Delete(request);
    cJSON_Delete(derived);
    cJSON_Delete(body);
    if (refused != URSATZ_OK || !ok) {
        cJSON_Delete(new_body);
        cJSON_Delete(meta);
        return refused != URSATZ_OK ? refused : workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    char default_name[256];
    char text[600];
    snprintf(default_name, sizeof default_name, "%.100s %.95s", common_json_string(meta, "name"), preset_name);
    snprintf(text, sizeof text, "%s", note && note[0] ? note : "");
    if (text[0] == '\0') {
        snprintf(text, sizeof text, "Applied %.200s", preset_name);
    }
    cJSON *item = NULL;
    result = workshop_material_item_create_noted("theme", name && name[0] ? name : default_name, common_json_string(meta, "project_id"), new_body, text, &item);
    cJSON_Delete(new_body);
    cJSON_Delete(meta);
    return result == URSATZ_OK ? workshop_reply_member(reply, "item", item, error) : material_failure(error, result);
}

/* --- compose jobs ---------------------------------------------------------------------------------------------------------------- */

/* The optional member seed: a whole number from 0 to 4294967295. */
static bool read_seed(const cJSON *params, bool *has_seed, long long *seed, UrsatzError *error) {
    const cJSON *member = cJSON_GetObjectItemCaseSensitive(params, "seed");
    *has_seed = member && !cJSON_IsNull(member);
    if (!*has_seed) {
        return true;
    }
    if (!cJSON_IsNumber(member) || member->valuedouble < 0 || member->valuedouble > 4294967295.0 ||
        member->valuedouble != (double)(long long)member->valuedouble) {
        workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/seed", "seed is a whole number from 0 to 4294967295");
        return false;
    }
    *seed = (long long)member->valuedouble;
    return true;
}

/* The settings params of a compose or explore (R-671, R-673): settings, overrides, off and taste, copied into the job. A harmony plan takes none. A dry
 * resolution refuses what the run would refuse (an unknown key, rule or word) while the caller is still waiting. */
static UrsatzStatus read_settings_params(const WorkshopCall *call, bool harmony, const char *item_id, WorkshopComposeJob *job, UrsatzError *error) {
    static const char *const kNames[] = {"settings", "overrides", "off", "taste"};
    for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        const cJSON *member = cJSON_GetObjectItemCaseSensitive(call->params, kNames[i]);
        if (harmony && member && !cJSON_IsNull(member)) {
            char path[64];
            snprintf(path, sizeof path, "/params/%s", kNames[i]);
            return workshop_call_fail(error, URSATZ_ERR_REQUEST, path, "a harmony plan takes no settings");
        }
    }
    if (harmony) {
        return URSATZ_OK;
    }
    const cJSON *settings = cJSON_GetObjectItemCaseSensitive(call->params, "settings");
    const cJSON *overrides = cJSON_GetObjectItemCaseSensitive(call->params, "overrides");
    const cJSON *off = cJSON_GetObjectItemCaseSensitive(call->params, "off");
    bool bad = false;
    const char *taste = workshop_param_string(call->params, "taste", &bad);
    WorkshopSettingsRequest request;
    memset(&request, 0, sizeof(request));
    request.item_id = item_id;
    request.taste = taste;
    request.values = cJSON_IsObject(settings) ? settings : NULL;
    request.overrides = cJSON_IsArray(overrides) ? overrides : NULL;
    request.off = cJSON_IsArray(off) ? off : NULL;
    request.kind = "theme";
    cJSON *answer = NULL;
    UrsatzError failure = {{0}, {0}};
    UrsatzStatus status = workshop_settings_resolve_request(&request, false, &answer, &failure);
    cJSON_Delete(answer);
    if (status != URSATZ_OK) {
        return workshop_call_fail(error, status == URSATZ_ERR_NOT_FOUND ? URSATZ_ERR_NOT_FOUND : URSATZ_ERR_REQUEST, failure.path, "%s", failure.message);
    }
    job->settings = cJSON_IsObject(settings) ? cJSON_Duplicate(settings, true) : NULL;
    job->overrides = cJSON_IsArray(overrides) ? cJSON_Duplicate(overrides, true) : NULL;
    job->off = cJSON_IsArray(off) ? cJSON_Duplicate(off, true) : NULL;
    job->taste = taste ? strdup(taste) : NULL;
    if ((cJSON_IsObject(settings) && !job->settings) || (cJSON_IsArray(overrides) && !job->overrides) || (cJSON_IsArray(off) && !job->off) || (taste && !job->taste)) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    return URSATZ_OK;
}

static UrsatzStatus submit_compose(WorkshopReply *reply, WorkshopComposeJob *job, WorkshopComposeOp op, UrsatzError *error) {
    return workshop_reply_job(reply, NULL, workshop_compose_job_kind(op), workshop_compose_job_run, job, workshop_compose_job_free, error);
}

/* Composes the theme or piece into a new version with its files (R-167, R-174): params seed? and update_uses? (every updated use moves to its
 * source's current version first). The reply is the job. */
static UrsatzStatus compose_or_explore(const WorkshopCall *call, WorkshopReply *reply, UrsatzError *error, bool explore) {
    const cJSON *update_uses = cJSON_GetObjectItemCaseSensitive(call->params, "update_uses");
    bool has_seed = false;
    long long seed = 0;
    if (!read_seed(call->params, &has_seed, &seed, error) || (update_uses && !cJSON_IsBool(update_uses))) {
        if (!error->message[0] || update_uses) {
            workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "seed is a whole number from 0 to 4294967295; update_uses is a boolean");
        }
        return URSATZ_ERR_REQUEST;
    }
    cJSON *meta = NULL;
    cJSON *stored = NULL;
    UrsatzStatus found = workshop_material_item_get(call->target, &meta, &stored);
    if (found != URSATZ_OK) {
        return material_failure(error, found);
    }
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(meta, "type");
    bool piece = cJSON_IsString(type) && strcmp(type->valuestring, "piece") == 0;
    bool harmony = cJSON_IsString(type) && strcmp(type->valuestring, "harmony") == 0;
    cJSON_Delete(meta);
    cJSON_Delete(stored);
    if (explore && (piece || harmony)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "explore composes themes");
    }
    int distance = 0;
    const cJSON *distance_member = cJSON_GetObjectItemCaseSensitive(call->params, "distance");
    if (explore && distance_member && !cJSON_IsNull(distance_member)) {
        if (!cJSON_IsNumber(distance_member) || distance_member->valuedouble < 1 || distance_member->valuedouble > 8 ||
            distance_member->valuedouble != (double)(int)distance_member->valuedouble) {
            return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/distance", "distance must be from 1 to 8");
        }
        distance = distance_member->valueint;
    }
    WorkshopComposeOp op = harmony ? WORKSHOP_COMPOSE_HARMONY : piece ? WORKSHOP_COMPOSE_PIECE : WORKSHOP_COMPOSE_THEME;
    WorkshopComposeJob *job = workshop_compose_job_new(op, call->target);
    if (!job) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    job->has_seed = has_seed;
    job->seed = seed;
    job->update_uses = cJSON_IsTrue(update_uses);
    job->explore = explore;
    job->distance = distance;
    UrsatzStatus settings_status = read_settings_params(call, harmony, call->target, job, error);
    if (settings_status != URSATZ_OK) {
        workshop_compose_job_free(job);
        return settings_status;
    }
    return submit_compose(reply, job, op, error);
}

WORKSHOP_HANDLER(workshop_c_item_compose) {
    return compose_or_explore(call, reply, error, false);
}

/* Composes a theme as item.compose does, with settings moved away from the resolved ones (R-673): params distance? (1 to 8), seed? (the compose seed
 * seeds the moves) and the settings params. The reply is the job. */
WORKSHOP_HANDLER(workshop_c_item_explore) {
    return compose_or_explore(call, reply, error, true);
}

/* The version number params names: a whole number from 1 to 1000000. */
static bool read_version(const cJSON *params, const char *name, int *out, UrsatzError *error) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(params, name);
    if (!cJSON_IsNumber(item) || item->valuedouble < 1 || item->valuedouble > 1000000 || item->valuedouble != (double)(int)item->valuedouble) {
        char path[96];
        snprintf(path, sizeof(path), "/params/%s", name);
        workshop_call_fail(error, URSATZ_ERR_NOT_FOUND, path, "%s not found", strcmp(name, "set") == 0 ? "variations" : "version");
        return false;
    }
    *out = (int)item->valuedouble;
    return true;
}

/* Writes one section of a composed piece version again, as the next version (R-173, R-174): params version, section_id, lane?, seed?. */
WORKSHOP_HANDLER(workshop_c_item_regenerate) {
    int version = 0;
    if (!read_version(call->params, "version", &version, error)) {
        return error->message[0] ? error->path[0] ? URSATZ_ERR_NOT_FOUND : URSATZ_ERR_REQUEST : URSATZ_ERR_REQUEST;
    }
    const cJSON *section = cJSON_GetObjectItemCaseSensitive(call->params, "section_id");
    const cJSON *lane = cJSON_GetObjectItemCaseSensitive(call->params, "lane");
    long long seed = 0;
    bool has_seed = false;
    if (!section->valuestring[0]) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/section_id", "section_id is required");
    }
    if (!read_seed(call->params, &has_seed, &seed, error)) {
        return URSATZ_ERR_REQUEST;
    }
    WorkshopComposeJob *job = workshop_compose_job_new(WORKSHOP_COMPOSE_PIECE_REGENERATE, call->target);
    if (job) {
        job->version = version;
        job->section = strdup(section->valuestring);
        job->lane = cJSON_IsString(lane) ? strdup(lane->valuestring) : NULL;
        job->has_seed = has_seed;
        job->seed = seed;
    }
    if (!job || !job->section || (cJSON_IsString(lane) && !job->lane)) {
        workshop_compose_job_free(job);
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    return submit_compose(reply, job, WORKSHOP_COMPOSE_PIECE_REGENERATE, error);
}

/* Makes variations of a section of a composed piece version into a new set: params version, section_id, lane, count (1 to 8), seed?. */
WORKSHOP_HANDLER(workshop_c_item_variations) {
    int version = 0;
    if (!read_version(call->params, "version", &version, error)) {
        return error->message[0] ? URSATZ_ERR_NOT_FOUND : URSATZ_ERR_REQUEST;
    }
    const cJSON *section = cJSON_GetObjectItemCaseSensitive(call->params, "section_id");
    const cJSON *lane = cJSON_GetObjectItemCaseSensitive(call->params, "lane");
    const cJSON *count = cJSON_GetObjectItemCaseSensitive(call->params, "count");
    long long seed = 0;
    bool has_seed = false;
    if (!section->valuestring[0]) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/section_id", "section_id is required");
    }
    if (!read_seed(call->params, &has_seed, &seed, error)) {
        return URSATZ_ERR_REQUEST;
    }
    WorkshopComposeJob *job = workshop_compose_job_new(WORKSHOP_COMPOSE_PIECE_VARIATIONS, call->target);
    if (job) {
        job->version = version;
        job->section = strdup(section->valuestring);
        job->lane = strdup(lane->valuestring);
        job->count = (int)count->valuedouble;
        job->has_seed = has_seed;
        job->seed = seed;
    }
    if (!job || !job->section || !job->lane) {
        workshop_compose_job_free(job);
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    return submit_compose(reply, job, WORKSHOP_COMPOSE_PIECE_VARIATIONS, error);
}

/* Makes a variation of a set the next version: params version, set, index (from 1). */
WORKSHOP_HANDLER(workshop_c_item_choose) {
    int version = 0;
    int set = 0;
    if (!read_version(call->params, "version", &version, error) || !read_version(call->params, "set", &set, error)) {
        return workshop_call_fail(error, URSATZ_ERR_NOT_FOUND, "", "variations not found");
    }
    const cJSON *index = cJSON_GetObjectItemCaseSensitive(call->params, "index");
    if (!cJSON_IsNumber(index) || index->valuedouble < 1 || index->valuedouble > 99 || index->valuedouble != (double)(int)index->valuedouble) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/index", "index is a whole number from 1");
    }
    WorkshopComposeJob *job = workshop_compose_job_new(WORKSHOP_COMPOSE_PIECE_CHOOSE, call->target);
    if (!job) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    job->version = version;
    job->set = set;
    job->index = (int)index->valuedouble;
    return submit_compose(reply, job, WORKSHOP_COMPOSE_PIECE_CHOOSE, error);
}

/* --- the motif's own commands ---------------------------------------------------------------------------------------------------- */

/* Reruns the stored chain on the source's stored version with a new seed and stores the result as a new version; the reply is the job. */
WORKSHOP_HANDLER(workshop_c_item_reroll) {
    WorkshopVariantsJob *job = NULL;
    UrsatzStatus result = workshop_variants_job_new(WORKSHOP_VARIANTS_REROLL, call->target, NULL, &job, error);
    if (result != URSATZ_OK) {
        return result;
    }
    return workshop_reply_job(reply, NULL, workshop_variants_job_kind(job), workshop_variants_job_run, job, workshop_variants_job_free, error);
}

/* A request body in, the item out: the four variant commands. */
static UrsatzStatus variant_command(const WorkshopCall *call, WorkshopReply *reply, UrsatzError *error,
                                    UrsatzStatus (*command)(const char *, const cJSON *, cJSON **, UrsatzError *)) {
    cJSON *item = NULL;
    UrsatzStatus result = command(call->target, call->params, &item, error);
    return result == URSATZ_OK ? workshop_reply_member(reply, "item", item, error) : result;
}

WORKSHOP_HANDLER(workshop_c_item_save_variant) {
    return variant_command(call, reply, error, workshop_variants_save);
}

WORKSHOP_HANDLER(workshop_c_item_flag) {
    return variant_command(call, reply, error, workshop_variants_flag);
}

WORKSHOP_HANDLER(workshop_c_item_promote) {
    return variant_command(call, reply, error, workshop_variants_promote);
}

WORKSHOP_HANDLER(workshop_c_item_link_form) {
    return variant_command(call, reply, error, workshop_variants_link_form);
}

/* A motif joined from the segments of 2 to 4 motifs (R-808): params parts, name, project_id?, note?. The reply is the item. */
WORKSHOP_HANDLER(workshop_c_item_combine) {
    cJSON *item = NULL;
    UrsatzStatus result = workshop_combine_save(call->params, &item, error);
    return result == URSATZ_OK ? workshop_reply_member(reply, "item", item, error) : result;
}

/* Makes the next version a copy of an older one (R-667): params version and note?. The reply is {version, restored_from}. */
WORKSHOP_HANDLER(workshop_c_item_restore) {
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(call->params, "version");
    bool bad = false;
    const char *note = workshop_param_string(call->params, "note", &bad);
    int number = 0;
    UrsatzStatus status = workshop_material_item_restore(call->target, (int)version->valuedouble, note, &number, error);
    if (status != URSATZ_OK) {
        return status;
    }
    cJSON *answer = workshop_reply_object(reply);
    return answer && cJSON_AddNumberToObject(answer, "version", number) && cJSON_AddNumberToObject(answer, "restored_from", version->valuedouble)
               ? URSATZ_OK
               : workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
}

/* Replaces the marks of Try every operation (the file is not a version): params checks. */
WORKSHOP_HANDLER(workshop_c_item_set_op_checks) {
    UrsatzError failure = {{0}, {0}};
    cJSON *stored = NULL;
    UrsatzStatus result = workshop_material_op_checks_put(call->target, call->params, &failure, &stored);
    if (result != URSATZ_OK) {
        return failure.message[0] != '\0' ? workshop_call_fail(error, result, failure.path, "%s", failure.message) : material_failure(error, result);
    }
    return workshop_reply_tree(reply, stored, error);
}

/* --- subjects -------------------------------------------------------------------------------------------------------------------- */

static UrsatzStatus subject_failure(UrsatzError *error, UrsatzStatus status) {
    return workshop_call_fail_service(error, status, "subject store failure");
}

WORKSHOP_HANDLER(workshop_c_subject_create) {
    bool bad = false;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *kind = workshop_param_string(call->params, "kind", &bad);
    const char *note = workshop_param_string(call->params, "note", &bad);
    if (bad || !name || !kind) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "name and kind are required; name, kind and note are strings");
    }
    cJSON *subject = NULL;
    UrsatzStatus result = workshop_subject_create(name, kind, note, &subject);
    return result == URSATZ_OK ? workshop_reply_member(reply, "subject", subject, error) : subject_failure(error, result);
}

WORKSHOP_HANDLER(workshop_c_subject_update) {
    bool bad = false;
    const char *name = workshop_param_string(call->params, "name", &bad);
    const char *kind = workshop_param_string(call->params, "kind", &bad);
    const char *note = workshop_param_string(call->params, "note", &bad);
    if (bad || (!name && !kind && !note)) {
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params", "give name, kind and/or note as strings");
    }
    cJSON *subject = NULL;
    UrsatzStatus result = workshop_subject_update(call->target, name, kind, note, &subject);
    return result == URSATZ_OK ? workshop_reply_member(reply, "subject", subject, error) : subject_failure(error, result);
}

WORKSHOP_HANDLER(workshop_c_subject_delete) {
    UrsatzStatus result = workshop_subject_delete(call->target);
    return result == URSATZ_OK ? empty_reply(reply, error) : subject_failure(error, result);
}

/* The reply of a link or relation: {"subject", "already"?} (already says it was in place; given for the commands that add). */
static UrsatzStatus subject_after(WorkshopReply *reply, cJSON *subject, bool already, bool with_already, UrsatzError *error) {
    cJSON *object = subject ? workshop_reply_object(reply) : NULL;
    if (!object || (with_already && !cJSON_AddBoolToObject(object, "already", already ? 1 : 0))) {
        cJSON_Delete(subject);
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    cJSON_AddItemToObject(object, "subject", subject);
    return URSATZ_OK;
}

/* A subject's link to an item, a piece or another subject: params item_id, piece_id or other_id. */
static UrsatzStatus subject_link(const WorkshopCall *call, WorkshopReply *reply, UrsatzError *error, const char *member, bool add,
                                 UrsatzStatus (*link)(const char *, const char *, bool *, cJSON **),
                                 UrsatzStatus (*unlink)(const char *, const char *, cJSON **)) {
    const char *other = NULL;
    if (!workshop_param_require_string(call->params, member, &other, error)) {
        return URSATZ_ERR_REQUEST;
    }
    bool already = false;
    cJSON *subject = NULL;
    UrsatzStatus result = add ? link(call->target, other, &already, &subject) : unlink(call->target, other, &subject);
    return result == URSATZ_OK ? subject_after(reply, subject, already, add, error) : subject_failure(error, result);
}

WORKSHOP_HANDLER(workshop_c_subject_link_item) {
    const char *other = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(call->params, "item_id"))
                            ? cJSON_GetObjectItemCaseSensitive(call->params, "item_id")->valuestring
                            : NULL;
    if (other) {
        /* A variant belongs to its motif and has no subjects (R-187). An absent item is left to the subject service. */
        cJSON *body = NULL;
        bool variant = workshop_material_item_get(other, NULL, &body) == URSATZ_OK && workshop_material_item_is_variant(body);
        cJSON_Delete(body);
        if (variant) {
            return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/item_id", "variants have no subjects; save it as a new motif first");
        }
    }
    return subject_link(call, reply, error, "item_id", true, workshop_subject_link_item, NULL);
}

WORKSHOP_HANDLER(workshop_c_subject_unlink_item) {
    return subject_link(call, reply, error, "item_id", false, NULL, workshop_subject_unlink_item);
}

WORKSHOP_HANDLER(workshop_c_subject_link_piece) {
    return subject_link(call, reply, error, "piece_id", true, workshop_subject_link_piece, NULL);
}

WORKSHOP_HANDLER(workshop_c_subject_unlink_piece) {
    return subject_link(call, reply, error, "piece_id", false, NULL, workshop_subject_unlink_piece);
}

WORKSHOP_HANDLER(workshop_c_subject_relate) {
    return subject_link(call, reply, error, "other_id", true, workshop_subject_relate, NULL);
}

WORKSHOP_HANDLER(workshop_c_subject_unrelate) {
    return subject_link(call, reply, error, "other_id", false, NULL, workshop_subject_unrelate);
}
