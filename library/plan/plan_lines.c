#include "plan/plan_lines.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plan/plan_internal.h"

static void say(char *where, size_t where_size, const char *format, ...) __attribute__((format(printf, 3, 4)));

static void say(char *where, size_t where_size, const char *format, ...) {
    if (where == NULL || where_size == 0) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(where, where_size, format, args);
    va_end(args);
}

/* True when text[0..max) holds a NUL before max: it fits an array of `max` characters. */
static bool fits(const char *text, size_t max) {
    return memchr(text, '\0', max) != NULL;
}

/* Lowercase words joined by single hyphens: ^[a-z]+(-[a-z]+)*$ . */
static bool role_valid(const char *role) {
    size_t length = strlen(role);
    if (length == 0 || length >= PLAN_LINE_ROLE_MAX) {
        return false;
    }
    bool word = false;
    for (size_t i = 0; i < length; i++) {
        if (role[i] >= 'a' && role[i] <= 'z') {
            word = true;
        } else if (role[i] == '-' && word && i + 1 < length) {
            word = false;
        } else {
            return false;
        }
    }
    return word;
}

/* ^[a-z][a-z0-9-]*$ */
static bool part_id_valid(const char *id) {
    if (id[0] < 'a' || id[0] > 'z') {
        return false;
    }
    for (size_t i = 1; id[i] != '\0'; i++) {
        bool ok = (id[i] >= 'a' && id[i] <= 'z') || (id[i] >= '0' && id[i] <= '9') || id[i] == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

const char *plan_lines_problem(const PlanLines *lines, char *where, size_t where_size) {
    if (lines->count > PLAN_LINES_MAX) {
        say(where, where_size, "lines");
        return "more than 32 lines";
    }
    for (size_t i = 0; i < lines->count; i++) {
        const PlanLine *line = &lines->lines[i];
        if (line->voice < 1 || line->voice > 63) {
            say(where, where_size, "lines[%zu].voice", i);
            return "a line's voice is a whole number from 1 to 63";
        }
        for (size_t j = 0; j < i; j++) {
            if (lines->lines[j].voice == line->voice) {
                say(where, where_size, "lines[%zu].voice", i);
                return "two lines have the same voice";
            }
        }
        if (!fits(line->role, sizeof(line->role)) || !role_valid(line->role)) {
            say(where, where_size, "lines[%zu].role", i);
            return "a role is lowercase words joined by hyphens, under 24 characters";
        }
        if (!fits(line->name, sizeof(line->name)) || line->name[0] == '\0') {
            say(where, where_size, "lines[%zu].name", i);
            return "a name is 1 to 47 characters";
        }
    }
    return NULL;
}

const char *plan_scoring_problem(const PlanScoring *scoring, char *where, size_t where_size) {
    if (!fits(scoring->ensemble, sizeof(scoring->ensemble))) {
        say(where, where_size, "scoring.ensemble");
        return "an ensemble id is under 64 characters";
    }
    bool ensemble = scoring->ensemble[0] != '\0';
    if (ensemble == (scoring->part_count > 0)) {
        say(where, where_size, "scoring");
        return "a scoring names an ensemble or a list of parts, not both and not neither";
    }
    if (scoring->part_count > PLAN_SCORING_PARTS_MAX) {
        say(where, where_size, "scoring.parts");
        return "more than 16 parts";
    }
    for (size_t p = 0; p < scoring->part_count; p++) {
        const PlanScoringPart *part = &scoring->parts[p];
        if (!fits(part->id, sizeof(part->id)) || !part_id_valid(part->id)) {
            say(where, where_size, "scoring.parts[%zu].id", p);
            return "a part id is a lowercase letter then lowercase letters, digits and hyphens, under 64 characters";
        }
        if (!fits(part->instrument, sizeof(part->instrument)) || part->instrument[0] == '\0') {
            say(where, where_size, "scoring.parts[%zu].instrument", p);
            return "a part names an instrument of under 64 characters";
        }
        if (!fits(part->name, sizeof(part->name))) {
            say(where, where_size, "scoring.parts[%zu].name", p);
            return "a part name is under 64 characters";
        }
        if (part->line_count < 1 || part->line_count > PLAN_SCORING_PART_LINES_MAX) {
            say(where, where_size, "scoring.parts[%zu].lines", p);
            return "a part plays 1 to 16 lines";
        }
        for (size_t l = 0; l < part->line_count; l++) {
            if (!fits(part->lines[l], sizeof(part->lines[l])) || part->lines[l][0] == '\0') {
                say(where, where_size, "scoring.parts[%zu].lines[%zu]", p, l);
                return "a line is a line id or a role name of under 64 characters";
            }
        }
    }
    if (scoring->assign_count > PLAN_SCORING_ASSIGN_MAX) {
        say(where, where_size, "scoring.assign");
        return "more than 32 assignments";
    }
    for (size_t a = 0; a < scoring->assign_count; a++) {
        const PlanScoringAssign *assign = &scoring->assign[a];
        if (!fits(assign->line, sizeof(assign->line)) || assign->line[0] == '\0') {
            say(where, where_size, "scoring.assign[%zu].line", a);
            return "an assignment names a line of under 64 characters";
        }
        if (!fits(assign->part, sizeof(assign->part)) || assign->part[0] == '\0') {
            say(where, where_size, "scoring.assign[%zu].part", a);
            return "an assignment names a part of under 64 characters";
        }
    }
    return NULL;
}

PlanResult plan_set_lines(Plan *plan, const PlanLines *lines) {
    if (!plan) {
        return PLAN_ERR_NULL;
    }
    if (!lines || lines->count == 0) {
        free(plan->lines);
        plan->lines = NULL;
        return PLAN_OK;
    }
    if (plan_lines_problem(lines, NULL, 0) != NULL) {
        return PLAN_ERR_BAD_PAYLOAD;
    }
    PlanLines *copy = (PlanLines *)malloc(sizeof(*copy));
    if (!copy) {
        return PLAN_ERR_ALLOC;
    }
    *copy = *lines;
    free(plan->lines);
    plan->lines = copy;
    return PLAN_OK;
}

const PlanLines *plan_lines(const Plan *plan) {
    return plan ? plan->lines : NULL;
}

PlanResult plan_set_scoring(Plan *plan, const PlanScoring *scoring) {
    if (!plan) {
        return PLAN_ERR_NULL;
    }
    if (!scoring) {
        free(plan->scoring);
        plan->scoring = NULL;
        return PLAN_OK;
    }
    if (plan_scoring_problem(scoring, NULL, 0) != NULL) {
        return PLAN_ERR_BAD_PAYLOAD;
    }
    PlanScoring *copy = (PlanScoring *)malloc(sizeof(*copy));
    if (!copy) {
        return PLAN_ERR_ALLOC;
    }
    *copy = *scoring;
    free(plan->scoring);
    plan->scoring = copy;
    return PLAN_OK;
}

const PlanScoring *plan_scoring(const Plan *plan) {
    return plan ? plan->scoring : NULL;
}

PlanResult plan_set_keyboard(Plan *plan, const PlanKeyboard *keyboard) {
    if (!plan) {
        return PLAN_ERR_NULL;
    }
    if (!keyboard) {
        free(plan->keyboard);
        plan->keyboard = NULL;
        return PLAN_OK;
    }
    if ((int)keyboard->hands < PLAN_KEYBOARD_HANDS_LINES || (int)keyboard->hands > PLAN_KEYBOARD_HANDS_FIT ||
        (int)keyboard->pedal < PLAN_KEYBOARD_PEDAL_NONE || (int)keyboard->pedal > PLAN_KEYBOARD_PEDAL_PATTERN) {
        return PLAN_ERR_BAD_PAYLOAD;
    }
    PlanKeyboard *copy = (PlanKeyboard *)malloc(sizeof(*copy));
    if (!copy) {
        return PLAN_ERR_ALLOC;
    }
    *copy = *keyboard;
    free(plan->keyboard);
    plan->keyboard = copy;
    return PLAN_OK;
}

const PlanKeyboard *plan_keyboard(const Plan *plan) {
    return plan ? plan->keyboard : NULL;
}
