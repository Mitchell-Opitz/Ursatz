#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "plan/plan_internal.h"
#include "plan/plan_json_internal.h"
#include "plan/plan_passes.h"
#include "theory/markings/dynamics_rules.h"

/*
 * The `passes` member of a plan file (R-845), written after `keyboard` and only when the plan has passes:
 * {"count", "intro", "rows", "ending"}, each arrangement {"dynamic"?, "rest": [line ids], "up": [...], "down": [...]} with the line ids
 * `melody`, `bass` and `inner-<voice>` (the realization's), in that order.
 */

static cJSON *line_ids(bool melody, bool bass, uint64_t inner) {
    cJSON *array = cJSON_CreateArray();
    bool ok = array != NULL;
    if (ok && melody) {
        ok = plan_json_append(array, cJSON_CreateString("melody"));
    }
    if (ok && bass) {
        ok = plan_json_append(array, cJSON_CreateString("bass"));
    }
    for (unsigned v = 1; ok && v < 64; v++) {
        if (inner & ((uint64_t)1 << v)) {
            char id[16];
            snprintf(id, sizeof id, "inner-%u", v);
            ok = plan_json_append(array, cJSON_CreateString(id));
        }
    }
    if (!ok) {
        cJSON_Delete(array);
        return NULL;
    }
    return array;
}

static cJSON *arrangement_json(const PlanPassArrangement *a) {
    cJSON *object = cJSON_CreateObject();
    bool ok = object != NULL;
    if (ok && a->dynamic != 0) {
        ok = plan_json_add(object, "dynamic", cJSON_CreateString(standard_markings_dynamic_word(a->dynamic)));
    }
    ok = ok && plan_json_add(object, "rest", line_ids(a->melody_rest, a->bass_rest, a->rest)) &&
         plan_json_add(object, "up", line_ids(a->melody_octave > 0, a->bass_octave > 0, a->up)) &&
         plan_json_add(object, "down", line_ids(a->melody_octave < 0, a->bass_octave < 0, a->down));
    if (!ok) {
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

cJSON *plan_json_passes_json(const PlanPasses *passes) {
    cJSON *object = cJSON_CreateObject();
    cJSON *rows = cJSON_CreateArray();
    bool ok = object && rows;
    for (int i = 0; ok && i < passes->count; i++) {
        ok = plan_json_append(rows, arrangement_json(&passes->rows[i]));
    }
    ok = ok && plan_json_add(object, "count", json_number(passes->count)) && plan_json_add(object, "intro", arrangement_json(&passes->intro));
    if (ok) {
        ok = plan_json_add(object, "rows", rows);
        rows = NULL;
    }
    ok = ok && plan_json_add(object, "ending", arrangement_json(&passes->ending));
    if (!ok) {
        cJSON_Delete(rows);
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

/* The line ids of `item` into the three kinds of line: `melody`, `bass` and the inner voices. */
static bool read_ids(JsonReader *reader, const cJSON *item, const char *path, bool *melody, bool *bass, uint64_t *inner) {
    if (!cJSON_IsArray(item)) {
        return json_bad_format(reader, path, "expected an array of line ids");
    }
    int count = cJSON_GetArraySize(item);
    for (int i = 0; i < count; i++) {
        char at[PLAN_JSON_PATH_MAX];
        json_index_path(at, path, (size_t)i);
        const cJSON *id = cJSON_GetArrayItem(item, i);
        if (!cJSON_IsString(id)) {
            return json_bad_format(reader, at, "expected a string");
        }
        const char *text = id->valuestring;
        char *end = NULL;
        if (strcmp(text, "melody") == 0) {
            *melody = true;
        } else if (strcmp(text, "bass") == 0) {
            *bass = true;
        } else if (strncmp(text, "inner-", 6) == 0 && text[6] >= '1' && text[6] <= '9') {
            long voice = strtol(text + 6, &end, 10);
            if (*end != '\0' || voice > 63) {
                return json_bad_format(reader, at, "not a line id (melody, bass or inner-<voice>)");
            }
            *inner |= (uint64_t)1 << voice;
        } else {
            return json_bad_format(reader, at, "not a line id (melody, bass or inner-<voice>)");
        }
    }
    return true;
}

static bool read_lines_member(JsonReader *reader, const cJSON *object, const char *path, const char *key, bool *melody, bool *bass, uint64_t *inner) {
    const cJSON *item = plan_json_member(reader, object, path, key, false);
    if (!item) {
        return true;
    }
    char at[PLAN_JSON_PATH_MAX];
    json_child_path(at, path, key);
    return read_ids(reader, item, at, melody, bass, inner);
}

static bool read_arrangement(JsonReader *reader, const cJSON *object, const char *path, PlanPassArrangement *out) {
    memset(out, 0, sizeof *out);
    if (!cJSON_IsObject(object)) {
        return json_bad_format(reader, path, "expected an object");
    }
    const cJSON *dynamic = plan_json_member(reader, object, path, "dynamic", false);
    if (dynamic) {
        char at[PLAN_JSON_PATH_MAX];
        json_child_path(at, path, "dynamic");
        out->dynamic = cJSON_IsString(dynamic) ? standard_markings_dynamic_level(dynamic->valuestring) : 0;
        if (out->dynamic == 0) {
            return json_bad_format(reader, at, "must be pp, p, mp, mf, f or ff");
        }
    }
    bool up_melody = false, up_bass = false, down_melody = false, down_bass = false;
    if (!read_lines_member(reader, object, path, "rest", &out->melody_rest, &out->bass_rest, &out->rest) ||
        !read_lines_member(reader, object, path, "up", &up_melody, &up_bass, &out->up) ||
        !read_lines_member(reader, object, path, "down", &down_melody, &down_bass, &out->down)) {
        return false;
    }
    if ((up_melody && down_melody) || (up_bass && down_bass) || (out->up & out->down) != 0) {
        return json_bad_format(reader, path, "a line is moved up and down");
    }
    out->melody_octave = up_melody ? 1 : down_melody ? -1 : 0;
    out->bass_octave = up_bass ? 1 : down_bass ? -1 : 0;
    return true;
}

bool plan_json_read_passes(JsonReader *reader, const cJSON *document, Plan *plan) {
    const cJSON *object = cJSON_GetObjectItemCaseSensitive(document, "passes");
    if (!object) {
        return true;
    }
    if (!cJSON_IsObject(object)) {
        return json_bad_format(reader, "passes", "expected an object");
    }
    PlanPasses passes;
    memset(&passes, 0, sizeof passes);
    long count;
    if (!json_read_int_member(reader, object, "passes", "count", 1, PLAN_PASSES_MAX, &count)) {
        return false;
    }
    passes.count = (int)count;
    const cJSON *intro = plan_json_member(reader, object, "passes", "intro", true);
    const cJSON *rows = plan_json_member(reader, object, "passes", "rows", true);
    const cJSON *ending = plan_json_member(reader, object, "passes", "ending", true);
    if (!intro || !rows || !ending) {
        return false;
    }
    if (!cJSON_IsArray(rows) || cJSON_GetArraySize(rows) != passes.count) {
        return json_bad_format(reader, "passes.rows", "expected one row for each pass");
    }
    if (!read_arrangement(reader, intro, "passes.intro", &passes.intro) || !read_arrangement(reader, ending, "passes.ending", &passes.ending)) {
        return false;
    }
    for (int i = 0; i < passes.count; i++) {
        char at[PLAN_JSON_PATH_MAX];
        json_index_path(at, "passes.rows", (size_t)i);
        if (!read_arrangement(reader, cJSON_GetArrayItem(rows, i), at, &passes.rows[i])) {
            return false;
        }
    }
    return plan_set_passes(plan, &passes) == PLAN_OK || json_bad_format(reader, "passes", "could not be set");
}
