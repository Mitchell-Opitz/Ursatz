#include <stdio.h>
#include <string.h>

#include <plan/plan_lines.h>
#include <theory/knowledge/knowledge_snapshot.h>

#include "api_internal.h"

/*
 * The request member `arrangement` (R-819): which performer parts play the lines of the composed music. Either `ensemble`, a K12
 * ensemble id, or `parts` (1 to 16 of `{id, instrument, name?, lines}`), and `assign` (0 to 32 of `{line, part}`) moving one line, by
 * its id or role name, to one part. Read into the plan's PlanScoring, which the plan file keeps and the exports arrange by.
 */

#define PATH_MAX_TEXT 96

static bool id_valid(const char *id) {
    if (id[0] < 'a' || id[0] > 'z' || strlen(id) >= 64) {
        return false;
    }
    for (size_t i = 1; id[i] != '\0'; i++) {
        if (!((id[i] >= 'a' && id[i] <= 'z') || (id[i] >= '0' && id[i] <= '9') || id[i] == '-')) {
            return false;
        }
    }
    return true;
}

/* The slot id an ensemble's slot gives its part (movement_build.c): the name lowercased, anything but a letter or digit a hyphen. */
static void slot_id(const char *name, char *out, size_t size) {
    size_t n = 0;
    for (; name[n] != '\0' && n + 1 < size; n++) {
        char c = name[n];
        out[n] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) ? c : '-';
    }
    out[n] = '\0';
}

/* A string member of `object` into out (size bytes, non-empty, under 64 characters); refused at path. */
static bool read_text(const cJSON *object, const char *base, const char *key, char *out, size_t size, UrsatzError *error) {
    char path[PATH_MAX_TEXT + 32];
    snprintf(path, sizeof(path), "%s%c%s", base, '/', key);
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsString(item) || item->valuestring[0] == '\0' || strlen(item->valuestring) >= size) {
        api_fail(error, URSATZ_ERR_REQUEST, path, "%s must be a non-empty text of fewer than %zu characters", key, size);
        return false;
    }
    snprintf(out, size, "%s", item->valuestring);
    return true;
}

static bool refuse_unknown(const cJSON *object, const char *base, const char *const *known, size_t count, UrsatzError *error) {
    for (const cJSON *member = object->child; member != NULL; member = member->next) {
        bool found = false;
        for (size_t i = 0; i < count && !found; i++) {
            found = strcmp(member->string, known[i]) == 0;
        }
        if (!found) {
            char path[PATH_MAX_TEXT + 32];
            snprintf(path, sizeof(path), "%s%c%s", base, '/', member->string);
            api_fail(error, URSATZ_ERR_REQUEST, path, "arrangement takes ensemble, parts and assign, and a part takes id, instrument, name and lines");
            return false;
        }
    }
    return true;
}

static bool read_part(const cJSON *item, size_t index, const KnowledgeSnapshot *knowledge, PlanScoringPart *part, UrsatzError *error) {
    char base[PATH_MAX_TEXT];
    snprintf(base, sizeof(base), "/arrangement/parts/%zu", index);
    if (!cJSON_IsObject(item)) {
        api_fail(error, URSATZ_ERR_REQUEST, base, "a part is an object {id, instrument, name, lines}");
        return false;
    }
    static const char *const known[] = {"id", "instrument", "name", "lines"};
    if (!refuse_unknown(item, base, known, 4, error) || !read_text(item, base, "id", part->id, sizeof(part->id), error) ||
        !read_text(item, base, "instrument", part->instrument, sizeof(part->instrument), error)) {
        return false;
    }
    char path[PATH_MAX_TEXT + 32];
    if (!id_valid(part->id)) {
        snprintf(path, sizeof(path), "%s/id", base);
        api_fail(error, URSATZ_ERR_REQUEST, path, "a part id is a lowercase letter then lowercase letters, digits and hyphens, not '%s'", part->id);
        return false;
    }
    if (knowledge_snapshot_instrument(knowledge, part->instrument) == NULL) {
        snprintf(path, sizeof(path), "%s/instrument", base);
        api_fail(error, URSATZ_ERR_REQUEST, path, "no instrument '%s'", part->instrument);
        return false;
    }
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
    if (name != NULL && !cJSON_IsNull(name) && !read_text(item, base, "name", part->name, sizeof(part->name), error)) {
        return false;
    }
    const cJSON *lines = cJSON_GetObjectItemCaseSensitive(item, "lines");
    snprintf(path, sizeof(path), "%s/lines", base);
    int count = cJSON_IsArray(lines) ? cJSON_GetArraySize(lines) : -1;
    if (count < 1 || count > PLAN_SCORING_PART_LINES_MAX) {
        api_fail(error, URSATZ_ERR_REQUEST, path, "lines is 1 to 16 line ids or role names");
        return false;
    }
    const cJSON *line;
    cJSON_ArrayForEach(line, lines) {
        if (!cJSON_IsString(line) || line->valuestring[0] == '\0' || strlen(line->valuestring) >= sizeof(part->lines[0])) {
            snprintf(path, sizeof(path), "%s/lines/%zu", base, part->line_count);
            api_fail(error, URSATZ_ERR_REQUEST, path, "a line is a non-empty line id or role name of fewer than 64 characters");
            return false;
        }
        snprintf(part->lines[part->line_count++], sizeof(part->lines[0]), "%s", line->valuestring);
    }
    return true;
}

UrsatzStatus api_read_arrangement(const cJSON *request, const KnowledgeSnapshot *knowledge, PlanScoring *out, bool *given,
                                  UrsatzError *error) {
    *given = false;
    memset(out, 0, sizeof(*out));
    const cJSON *arrangement = cJSON_GetObjectItemCaseSensitive(request, "arrangement");
    if (arrangement == NULL || cJSON_IsNull(arrangement)) {
        return URSATZ_OK;
    }
    if (!cJSON_IsObject(arrangement)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement", "arrangement is an object with an ensemble or parts, and assign");
    }
    static const char *const known[] = {"ensemble", "parts", "assign"};
    if (!refuse_unknown(arrangement, "/arrangement", known, 3, error)) {
        return URSATZ_ERR_REQUEST;
    }
    const cJSON *ensemble = cJSON_GetObjectItemCaseSensitive(arrangement, "ensemble");
    const cJSON *parts = cJSON_GetObjectItemCaseSensitive(arrangement, "parts");
    if ((ensemble == NULL) == (parts == NULL)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement", "arrangement takes an ensemble or a list of parts, not both and not neither");
    }
    const EnsembleTemplate *template_ = NULL;
    if (ensemble != NULL) {
        if (!cJSON_IsString(ensemble) || ensemble->valuestring[0] == '\0' || strlen(ensemble->valuestring) >= sizeof(out->ensemble)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement/ensemble", "ensemble is a K12 ensemble id");
        }
        template_ = knowledge_snapshot_ensemble(knowledge, ensemble->valuestring);
        if (template_ == NULL) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement/ensemble", "no ensemble '%s'", ensemble->valuestring);
        }
        snprintf(out->ensemble, sizeof(out->ensemble), "%s", ensemble->valuestring);
    } else {
        int count = cJSON_IsArray(parts) ? cJSON_GetArraySize(parts) : -1;
        if (count < 1 || count > PLAN_SCORING_PARTS_MAX) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement/parts", "parts is 1 to 16 parts");
        }
        const cJSON *item;
        cJSON_ArrayForEach(item, parts) {
            PlanScoringPart *part = &out->parts[out->part_count];
            if (!read_part(item, out->part_count, knowledge, part, error)) {
                return URSATZ_ERR_REQUEST;
            }
            for (size_t p = 0; p < out->part_count; p++) {
                if (strcmp(out->parts[p].id, part->id) == 0) {
                    char path[PATH_MAX_TEXT + 32];
                    snprintf(path, sizeof(path), "/arrangement/parts/%zu/id", out->part_count);
                    return api_fail(error, URSATZ_ERR_REQUEST, path, "two parts have the id '%s'", part->id);
                }
            }
            out->part_count++;
        }
    }
    const cJSON *assign = cJSON_GetObjectItemCaseSensitive(arrangement, "assign");
    if (assign != NULL && !cJSON_IsNull(assign)) {
        int count = cJSON_IsArray(assign) ? cJSON_GetArraySize(assign) : -1;
        if (count < 0 || count > PLAN_SCORING_ASSIGN_MAX) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/arrangement/assign", "assign is 0 to 32 of {line, part}");
        }
        const cJSON *item;
        cJSON_ArrayForEach(item, assign) {
            char base[PATH_MAX_TEXT];
            snprintf(base, sizeof(base), "/arrangement/assign/%zu", out->assign_count);
            if (!cJSON_IsObject(item)) {
                return api_fail(error, URSATZ_ERR_REQUEST, base, "an assignment is an object {line, part}");
            }
            static const char *const assign_known[] = {"line", "part"};
            PlanScoringAssign *entry = &out->assign[out->assign_count];
            if (!refuse_unknown(item, base, assign_known, 2, error) || !read_text(item, base, "line", entry->line, sizeof(entry->line), error) ||
                !read_text(item, base, "part", entry->part, sizeof(entry->part), error)) {
                return URSATZ_ERR_REQUEST;
            }
            bool found = false;
            if (template_ != NULL) {
                for (size_t s = 0; s < template_->slot_count && !found; s++) {
                    char id[64];
                    slot_id(template_->slots[s].name, id, sizeof(id));
                    found = strcmp(id, entry->part) == 0;
                }
            } else {
                for (size_t p = 0; p < out->part_count && !found; p++) {
                    found = strcmp(out->parts[p].id, entry->part) == 0;
                }
            }
            if (!found) {
                char path[PATH_MAX_TEXT + 32];
                snprintf(path, sizeof(path), "%s/part", base);
                return api_fail(error, URSATZ_ERR_REQUEST, path, "no part '%s' in the arrangement", entry->part);
            }
            out->assign_count++;
        }
    }
    *given = true;
    return URSATZ_OK;
}
