#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <common/json.h>

#include "composition/motifs.h"
#include "composition/pieces.h"
#include "composition/themes.h"
#include "coordinator/dispatch.h"

/* The lines commands (R-824): each edits the Composer request of a theme (a piece, for the arrangement) version, `lines` or `arrangement`, and saves it as the next
 * version. The new version holds the body only, with no result: item.compose composes it. */

static UrsatzStatus lines_failure(UrsatzError *error, UrsatzStatus status) {
    return workshop_call_fail_service(error, status, "material store failure");
}

/* The Composer's check of the edited body (as item.validate makes it: the references resolved, then composer_api_validate of the kind). A body that cannot be
 * composed yet is kept as it is. A refusal is the command's failure at "/params" and the Composer's path. */
static UrsatzStatus check_edited(const cJSON *body, bool theme, UrsatzError *error) {
    cJSON *filled = NULL;
    UrsatzStatus uses = workshop_material_body_with_uses(body, &filled);
    if (uses != URSATZ_OK) {
        cJSON_Delete(filled);
        return uses == URSATZ_ERR_ALLOC ? workshop_call_fail(error, uses, "", "out of memory")
                                        : workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "a motif or theme the body names cannot be used");
    }
    cJSON *request = NULL;
    bool complete = false;
    UrsatzError failure = {{0}, {0}};
    UrsatzStatus built = theme ? workshop_theme_validate(filled, &complete, &request, &failure) : workshop_piece_validate(filled, &complete, &request, &failure);
    cJSON_Delete(filled);
    if (built != URSATZ_OK) {
        cJSON_Delete(request);
        return workshop_call_fail(error, built == URSATZ_ERR_ALLOC ? built : URSATZ_ERR_REQUEST, "/target", "%s",
                                  failure.message[0] ? failure.message : "the request could not be built");
    }
    if (!complete) {
        cJSON_Delete(request);
        return URSATZ_OK;
    }
    WorkshopComposerReply composer;
    bool called = workshop_motif_validate(theme ? "theme" : "piece", request, &composer);
    cJSON_Delete(request);
    if (!called) {
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    UrsatzStatus status = composer.status;
    if (status != URSATZ_OK) {
        char path[200];
        snprintf(path, sizeof path, "/params%s", composer.path);
        workshop_call_fail(error, status, path, "%s", composer.message[0] ? composer.message : "the Composer refused the request");
    }
    workshop_composer_reply_destroy(&composer);
    return status;
}

typedef enum { LINES_SET, LINES_ARRANGE, LINES_ASSIGN, LINES_KEYBOARD, LINES_PASSES } LinesCommand;

/* Replaces the member `name` of the request with a copy of `value`, or takes it away for a missing or null value. */
static bool put_member(cJSON *request, const char *name, const cJSON *value) {
    cJSON_DeleteItemFromObjectCaseSensitive(request, name);
    if (!cJSON_IsObject(value)) {
        return true;
    }
    cJSON *copy = cJSON_Duplicate(value, 1);
    if (!copy || !cJSON_AddItemToObject(request, name, copy)) {
        cJSON_Delete(copy);
        return false;
    }
    return true;
}

/* Adds or replaces the entry of the arrangement's assign list that moves `line`. False on allocation failure. */
static bool put_assign(cJSON *arrangement, const char *line, const char *part) {
    cJSON *assign = cJSON_GetObjectItemCaseSensitive(arrangement, "assign");
    if (!cJSON_IsArray(assign)) {
        cJSON_DeleteItemFromObjectCaseSensitive(arrangement, "assign");
        assign = cJSON_AddArrayToObject(arrangement, "assign");
    }
    if (!assign) {
        return false;
    }
    cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, assign) {
        if (strcmp(common_json_string(entry, "line"), line) == 0) {
            cJSON_DeleteItemFromObjectCaseSensitive(entry, "part");
            return cJSON_AddStringToObject(entry, "part", part) != NULL;
        }
    }
    entry = cJSON_CreateObject();
    if (!entry || !cJSON_AddStringToObject(entry, "line", line) || !cJSON_AddStringToObject(entry, "part", part) || !cJSON_AddItemToArray(assign, entry)) {
        cJSON_Delete(entry);
        return false;
    }
    return true;
}

static UrsatzStatus lines_command(const WorkshopCall *call, WorkshopReply *reply, UrsatzError *error, LinesCommand which) {
    cJSON *meta = NULL;
    cJSON *body = NULL;
    UrsatzStatus result = workshop_material_item_get(call->target, &meta, &body);
    if (result != URSATZ_OK) {
        return lines_failure(error, result);
    }
    const char *type = common_json_string(meta, "type");
    bool theme = strcmp(type, "theme") == 0;
    bool piece = strcmp(type, "piece") == 0;
    cJSON_Delete(meta);
    if (!(theme || piece) || (theme && which == LINES_PASSES)) {
        cJSON_Delete(body);
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target",
                                  which == LINES_PASSES ? "passes are set on a game loop piece"
                                                      : which == LINES_SET ? "lines are set on a theme or a piece" : "lines are arranged for a theme or a piece");
    }
    cJSON *request = cJSON_GetObjectItemCaseSensitive(body, "request");
    cJSON *edited = cJSON_IsObject(request) ? cJSON_Duplicate(request, 1) : NULL;
    if (!edited) {
        cJSON_Delete(body);
        return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/target", "the item has no request");
    }
    char note[200];
    bool ok = true;
    if (which == LINES_SET) {
        const cJSON *lines = cJSON_GetObjectItemCaseSensitive(call->params, "lines");
        ok = put_member(edited, "lines", lines);
        snprintf(note, sizeof note, "%s", cJSON_IsObject(lines) ? "lines set" : "lines cleared");
    } else if (which == LINES_PASSES) {
        const cJSON *passes = cJSON_GetObjectItemCaseSensitive(call->params, "passes");
        ok = put_member(edited, "passes", passes);
        snprintf(note, sizeof note, "%s", cJSON_IsObject(passes) ? "passes set" : "passes cleared");
    } else if (which == LINES_ARRANGE) {
        const cJSON *arrangement = cJSON_GetObjectItemCaseSensitive(call->params, "arrangement");
        ok = put_member(edited, "arrangement", arrangement);
        const char *ensemble = common_json_string(arrangement, "ensemble");
        const cJSON *parts = cJSON_GetObjectItemCaseSensitive(arrangement, "parts");
        if (!cJSON_IsObject(arrangement)) {
            snprintf(note, sizeof note, "arrangement cleared");
        } else if (ensemble[0] != '\0') {
            snprintf(note, sizeof note, "arranged for %.150s", ensemble);
        } else {
            snprintf(note, sizeof note, "arranged for %d parts", cJSON_IsArray(parts) ? cJSON_GetArraySize(parts) : 0);
        }
    } else if (which == LINES_KEYBOARD) {
        const cJSON *keyboard = cJSON_GetObjectItemCaseSensitive(call->params, "keyboard");
        ok = put_member(edited, "keyboard", keyboard);
        snprintf(note, sizeof note, "%s", cJSON_IsObject(keyboard) ? "keyboard set" : "keyboard cleared");
    } else {
        const char *line = common_json_string(call->params, "line");
        const char *part = common_json_string(call->params, "part");
        cJSON *arrangement = cJSON_GetObjectItemCaseSensitive(edited, "arrangement");
        if (!cJSON_IsObject(arrangement)) {
            cJSON_Delete(edited);
            cJSON_Delete(body);
            return workshop_call_fail(error, URSATZ_ERR_REQUEST, "/params/line", "the item has no arrangement to assign in");
        }
        ok = put_assign(arrangement, line, part);
        snprintf(note, sizeof note, "%.90s to %.90s", line, part);
    }
    if (!ok) {
        cJSON_Delete(edited);
        cJSON_Delete(body);
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    /* the new version: the body with the edited request, and no result (it was made from the request before the edit) */
    cJSON_DeleteItemFromObjectCaseSensitive(body, "request");
    cJSON_DeleteItemFromObjectCaseSensitive(body, "result");
    if (!cJSON_AddItemToObject(body, "request", edited)) {
        cJSON_Delete(edited);
        cJSON_Delete(body);
        return workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    UrsatzStatus status = check_edited(body, theme, error);
    if (status != URSATZ_OK) {
        cJSON_Delete(body);
        return status;
    }
    cJSON *item = NULL;
    result = workshop_material_item_add_version(call->target, body, note, &item);
    cJSON_Delete(body);
    if (result != URSATZ_OK) {
        return lines_failure(error, result);
    }
    cJSON *answer = workshop_reply_object(reply);
    const cJSON *current = cJSON_GetObjectItemCaseSensitive(item, "current_version");
    bool replied = answer && cJSON_IsNumber(current) && cJSON_AddNumberToObject(answer, "version", current->valuedouble);
    cJSON_Delete(item);
    return replied ? URSATZ_OK : workshop_call_fail(error, URSATZ_ERR_ALLOC, "", "out of memory");
}

WORKSHOP_HANDLER(workshop_c_lines_set) {
    return lines_command(call, reply, error, LINES_SET);
}

WORKSHOP_HANDLER(workshop_c_lines_arrange) {
    return lines_command(call, reply, error, LINES_ARRANGE);
}

WORKSHOP_HANDLER(workshop_c_lines_passes) {
    return lines_command(call, reply, error, LINES_PASSES);
}

WORKSHOP_HANDLER(workshop_c_lines_assign) {
    return lines_command(call, reply, error, LINES_ASSIGN);
}

WORKSHOP_HANDLER(workshop_c_lines_keyboard) {
    return lines_command(call, reply, error, LINES_KEYBOARD);
}
