#include <stdio.h>
#include <string.h>

#include <cJSON.h>

#include "plan/plan_internal.h"
#include "plan/plan_json_internal.h"
#include "plan/plan_lines.h"

/* The `lines`, `scoring` and `keyboard` members of a plan file (R-818, R-819, R-832), written after `texture` and only when the plan has them. */

cJSON *plan_json_lines_json(const PlanLines *lines) {
    cJSON *array = cJSON_CreateArray();
    for (size_t i = 0; array && i < lines->count; i++) {
        const PlanLine *line = &lines->lines[i];
        cJSON *item = cJSON_CreateObject();
        if (!item || !(plan_json_add(item, "voice", json_number(line->voice)) && plan_json_add(item, "role", cJSON_CreateString(line->role)) &&
                       plan_json_add(item, "name", cJSON_CreateString(line->name))) ||
            !plan_json_append(array, item)) {
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

static cJSON *scoring_parts_json(const PlanScoring *scoring) {
    cJSON *array = cJSON_CreateArray();
    for (size_t p = 0; array && p < scoring->part_count; p++) {
        const PlanScoringPart *part = &scoring->parts[p];
        cJSON *item = cJSON_CreateObject();
        cJSON *lines = cJSON_CreateArray();
        bool ok = item && lines;
        for (size_t l = 0; ok && l < part->line_count; l++) {
            ok = plan_json_append(lines, cJSON_CreateString(part->lines[l]));
        }
        ok = ok && plan_json_add(item, "id", cJSON_CreateString(part->id)) &&
             plan_json_add(item, "instrument", cJSON_CreateString(part->instrument)) &&
             (part->name[0] == '\0' || plan_json_add(item, "name", cJSON_CreateString(part->name)));
        if (ok) {
            ok = plan_json_add(item, "lines", lines);
            lines = NULL;
        }
        if (!ok || !plan_json_append(array, item)) {
            cJSON_Delete(lines);
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

cJSON *plan_json_scoring_json(const PlanScoring *scoring) {
    cJSON *object = cJSON_CreateObject();
    bool ok = object != NULL;
    if (ok && scoring->ensemble[0] != '\0') {
        ok = plan_json_add(object, "ensemble", cJSON_CreateString(scoring->ensemble));
    } else if (ok) {
        ok = plan_json_add(object, "parts", scoring_parts_json(scoring));
    }
    if (ok && scoring->assign_count > 0) {
        cJSON *assign = cJSON_CreateArray();
        ok = assign != NULL;
        for (size_t a = 0; ok && a < scoring->assign_count; a++) {
            cJSON *item = cJSON_CreateObject();
            ok = item && plan_json_add(item, "line", cJSON_CreateString(scoring->assign[a].line)) &&
                 plan_json_add(item, "part", cJSON_CreateString(scoring->assign[a].part)) && plan_json_append(assign, item);
        }
        ok = ok && plan_json_add(object, "assign", assign);
        if (!ok) {
            cJSON_Delete(assign);
        }
    }
    if (!ok) {
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

/* A string member copied into `out` (`size` bytes), refused at its path when it is not a string or does not fit. */
static bool read_text(JsonReader *reader, const cJSON *object, const char *path, const char *key, bool required, char *out, size_t size) {
    const cJSON *item = plan_json_member(reader, object, path, key, required);
    if (!item) {
        return !required && !reader->json.failed;
    }
    char at[PLAN_JSON_PATH_MAX];
    json_child_path(at, path, key);
    if (!cJSON_IsString(item)) {
        return json_bad_format(reader, at, "expected a string");
    }
    if (strlen(item->valuestring) >= size) {
        return json_bad_format(reader, at, "too long");
    }
    snprintf(out, size, "%s", item->valuestring);
    return true;
}

static bool read_lines(JsonReader *reader, const cJSON *document, Plan *plan) {
    const cJSON *array = cJSON_GetObjectItemCaseSensitive(document, "lines");
    if (!array) {
        return true;
    }
    if (!cJSON_IsArray(array)) {
        return json_bad_format(reader, "lines", "expected an array");
    }
    if ((size_t)cJSON_GetArraySize(array) > PLAN_LINES_MAX) {
        return json_bad_format(reader, "lines", "more than 32 lines");
    }
    PlanLines lines;
    memset(&lines, 0, sizeof(lines));
    const cJSON *item;
    cJSON_ArrayForEach(item, array) {
        char at[PLAN_JSON_PATH_MAX];
        json_index_path(at, "lines", lines.count);
        if (!cJSON_IsObject(item)) {
            return json_bad_format(reader, at, "expected an object");
        }
        PlanLine *line = &lines.lines[lines.count];
        long voice;
        if (!json_read_int_member(reader, item, at, "voice", 1, 63, &voice) ||
            !read_text(reader, item, at, "role", true, line->role, sizeof(line->role)) ||
            !read_text(reader, item, at, "name", true, line->name, sizeof(line->name))) {
            return false;
        }
        line->voice = (int)voice;
        lines.count++;
    }
    if (lines.count == 0) {
        return json_bad_format(reader, "lines", "expected at least one line");
    }
    char where[PLAN_JSON_PATH_MAX];
    const char *problem = plan_lines_problem(&lines, where, sizeof(where));
    if (problem != NULL) {
        return json_bad_format(reader, where, problem);
    }
    return plan_set_lines(plan, &lines) == PLAN_OK || json_bad_format(reader, "lines", "could not be set");
}

static bool read_scoring_part(JsonReader *reader, const cJSON *item, const char *at, PlanScoringPart *part) {
    if (!cJSON_IsObject(item)) {
        return json_bad_format(reader, at, "expected an object");
    }
    if (!read_text(reader, item, at, "id", true, part->id, sizeof(part->id)) ||
        !read_text(reader, item, at, "instrument", true, part->instrument, sizeof(part->instrument)) ||
        !read_text(reader, item, at, "name", false, part->name, sizeof(part->name))) {
        return false;
    }
    char lines_at[PLAN_JSON_PATH_MAX];
    json_child_path(lines_at, at, "lines");
    const cJSON *lines = plan_json_member(reader, item, at, "lines", true);
    if (!lines) {
        return false;
    }
    if (!cJSON_IsArray(lines)) {
        return json_bad_format(reader, lines_at, "expected an array");
    }
    if ((size_t)cJSON_GetArraySize(lines) > PLAN_SCORING_PART_LINES_MAX) {
        return json_bad_format(reader, lines_at, "more than 16 lines");
    }
    const cJSON *line;
    cJSON_ArrayForEach(line, lines) {
        char line_at[PLAN_JSON_PATH_MAX];
        json_index_path(line_at, lines_at, part->line_count);
        if (!cJSON_IsString(line)) {
            return json_bad_format(reader, line_at, "expected a string");
        }
        if (strlen(line->valuestring) >= sizeof(part->lines[0])) {
            return json_bad_format(reader, line_at, "too long");
        }
        snprintf(part->lines[part->line_count++], sizeof(part->lines[0]), "%s", line->valuestring);
    }
    return true;
}

static bool read_scoring(JsonReader *reader, const cJSON *document, Plan *plan) {
    const cJSON *object = cJSON_GetObjectItemCaseSensitive(document, "scoring");
    if (!object) {
        return true;
    }
    if (!cJSON_IsObject(object)) {
        return json_bad_format(reader, "scoring", "expected an object");
    }
    PlanScoring scoring;
    memset(&scoring, 0, sizeof(scoring));
    if (!read_text(reader, object, "scoring", "ensemble", false, scoring.ensemble, sizeof(scoring.ensemble))) {
        return false;
    }
    const cJSON *parts = cJSON_GetObjectItemCaseSensitive(object, "parts");
    if (parts) {
        if (!cJSON_IsArray(parts)) {
            return json_bad_format(reader, "scoring.parts", "expected an array");
        }
        if ((size_t)cJSON_GetArraySize(parts) > PLAN_SCORING_PARTS_MAX) {
            return json_bad_format(reader, "scoring.parts", "more than 16 parts");
        }
        const cJSON *item;
        cJSON_ArrayForEach(item, parts) {
            char at[PLAN_JSON_PATH_MAX];
            json_index_path(at, "scoring.parts", scoring.part_count);
            if (!read_scoring_part(reader, item, at, &scoring.parts[scoring.part_count])) {
                return false;
            }
            scoring.part_count++;
        }
    }
    const cJSON *assign = cJSON_GetObjectItemCaseSensitive(object, "assign");
    if (assign) {
        if (!cJSON_IsArray(assign)) {
            return json_bad_format(reader, "scoring.assign", "expected an array");
        }
        if ((size_t)cJSON_GetArraySize(assign) > PLAN_SCORING_ASSIGN_MAX) {
            return json_bad_format(reader, "scoring.assign", "more than 32 assignments");
        }
        const cJSON *item;
        cJSON_ArrayForEach(item, assign) {
            char at[PLAN_JSON_PATH_MAX];
            json_index_path(at, "scoring.assign", scoring.assign_count);
            if (!cJSON_IsObject(item)) {
                return json_bad_format(reader, at, "expected an object");
            }
            PlanScoringAssign *out = &scoring.assign[scoring.assign_count];
            if (!read_text(reader, item, at, "line", true, out->line, sizeof(out->line)) ||
                !read_text(reader, item, at, "part", true, out->part, sizeof(out->part))) {
                return false;
            }
            scoring.assign_count++;
        }
    }
    char where[PLAN_JSON_PATH_MAX];
    const char *problem = plan_scoring_problem(&scoring, where, sizeof(where));
    if (problem != NULL) {
        return json_bad_format(reader, where, problem);
    }
    return plan_set_scoring(plan, &scoring) == PLAN_OK || json_bad_format(reader, "scoring", "could not be set");
}

static const char *const KEYBOARD_HANDS[] = {"lines", "fit"};
static const char *const KEYBOARD_PEDALS[] = {"none", "chords", "pattern"};

cJSON *plan_json_keyboard_json(const PlanKeyboard *keyboard) {
    cJSON *object = cJSON_CreateObject();
    if (!object || !(plan_json_add(object, "hands", cJSON_CreateString(KEYBOARD_HANDS[keyboard->hands])) &&
                     plan_json_add(object, "pedal", cJSON_CreateString(KEYBOARD_PEDALS[keyboard->pedal])))) {
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

/* The word of a member of the keyboard object: its index in `words`, or false after reporting the member missing or not one of them. */
static bool read_keyboard_word(JsonReader *reader, const cJSON *object, const char *key, const char *const *words, size_t count, int *out) {
    const cJSON *item = plan_json_member(reader, object, "keyboard", key, true);
    if (!item) {
        return false;
    }
    char at[PLAN_JSON_PATH_MAX];
    json_child_path(at, "keyboard", key);
    if (!cJSON_IsString(item)) {
        return json_bad_format(reader, at, "expected a string");
    }
    for (size_t i = 0; i < count; i++) {
        if (strcmp(item->valuestring, words[i]) == 0) {
            *out = (int)i;
            return true;
        }
    }
    return json_bad_format(reader, at, "not a known word");
}

static bool read_keyboard(JsonReader *reader, const cJSON *document, Plan *plan) {
    const cJSON *object = cJSON_GetObjectItemCaseSensitive(document, "keyboard");
    if (!object) {
        return true;
    }
    if (!cJSON_IsObject(object)) {
        return json_bad_format(reader, "keyboard", "expected an object");
    }
    int hands = 0;
    int pedal = 0;
    if (!read_keyboard_word(reader, object, "hands", KEYBOARD_HANDS, 2, &hands) ||
        !read_keyboard_word(reader, object, "pedal", KEYBOARD_PEDALS, 3, &pedal)) {
        return false;
    }
    PlanKeyboard keyboard = {(PlanKeyboardHands)hands, (PlanKeyboardPedal)pedal};
    return plan_set_keyboard(plan, &keyboard) == PLAN_OK || json_bad_format(reader, "keyboard", "could not be set");
}

bool plan_json_read_lines_and_scoring(JsonReader *reader, const cJSON *document, Plan *plan) {
    if (reader->version < 6) {
        return true;
    }
    return read_lines(reader, document, plan) && read_scoring(reader, document, plan) && read_keyboard(reader, document, plan) &&
           plan_json_read_passes(reader, document, plan);
}
