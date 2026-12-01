#include "realization/arrangement.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void say(char *message, size_t message_size, const char *format, ...) __attribute__((format(printf, 3, 4)));

static void say(char *message, size_t message_size, const char *format, ...) {
    if (message == NULL || message_size == 0) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(message, message_size, format, args);
    va_end(args);
}

/* The staff of a line in a part with two staves or more: 2 for a bass or accompaniment line, else by the mean pitch (as staff_of in
   piano_reduction.c). */
static int staff_of(const Line *line) {
    if (line_role(line) == LINE_ROLE_MELODY) {
        return 1;
    }
    if (line_role(line) == LINE_ROLE_BASS || line_role(line) == LINE_ROLE_ACCOMPANIMENT) {
        return 2;
    }
    size_t count = line_note_count(line);
    long long sum = 0;
    for (size_t i = 0; i < count; i++) {
        sum += line_note_at(line, i)->midi;
    }
    return count == 0 || sum >= 60 * (long long)count ? 1 : 2;
}

static bool lists(const ArrangementPart *part, const char *name) {
    for (size_t i = 0; i < part->line_count; i++) {
        if (part->lines[i] != NULL && strcmp(part->lines[i], name) == 0) {
            return true;
        }
    }
    return false;
}

static size_t part_named(const ArrangementPart *parts, size_t part_count, const char *id) {
    for (size_t p = 0; p < part_count; p++) {
        if (strcmp(parts[p].id, id) == 0) {
            return p;
        }
    }
    return part_count;
}

static size_t first_listing(const ArrangementPart *parts, size_t part_count, const char *name) {
    for (size_t p = 0; p < part_count; p++) {
        if (lists(&parts[p], name)) {
            return p;
        }
    }
    return part_count;
}

/* The index of the part a line goes to, part_count for none; UNKNOWN_REFERENCE through *refused when an assign names an unknown part. */
static size_t part_of_line(const Line *line, const ArrangementPart *parts, size_t part_count, const ArrangementAssign *assign,
                           size_t assign_count, bool *unknown, const char **unknown_part) {
    const char *role = line_role_name(line_role(line));
    const char *id = line_id(line);
    for (int by_role = 0; by_role < 2; by_role++) { /* an assign by the line's id wins over one by its role */
        for (size_t a = 0; a < assign_count; a++) {
            if (assign[a].line != NULL && strcmp(assign[a].line, by_role ? role : id) == 0) {
                size_t part = part_named(parts, part_count, assign[a].part);
                if (part == part_count) {
                    *unknown = true;
                    *unknown_part = assign[a].part;
                }
                return part;
            }
        }
    }
    size_t part = first_listing(parts, part_count, id);
    if (part == part_count) {
        part = first_listing(parts, part_count, role);
    }
    if (part == part_count) {
        part = first_listing(parts, part_count, "accompaniment");
    }
    return part;
}

RealizationResult movement_arrange(Movement *movement, const ArrangementPart *parts, size_t part_count, const ArrangementAssign *assign,
                                   size_t assign_count, const char *only_part, const char *run, char *message, size_t message_size) {
    if (message != NULL && message_size > 0) {
        message[0] = '\0';
    }
    if (movement == NULL || run == NULL || (part_count > 0 && parts == NULL) || (assign_count > 0 && assign == NULL)) {
        return REALIZATION_ERR_NULL;
    }
    if (movement_part_count(movement) > 0 || movement_assignment_count(movement) > 0 || part_count == 0) {
        say(message, message_size, "the movement already holds parts or assignments, or no part is given");
        return REALIZATION_ERR_BAD_VALUE;
    }
    for (size_t p = 0; p < part_count; p++) {
        if (parts[p].id == NULL || !realization_id_valid(parts[p].id) || parts[p].instrument == NULL || parts[p].players < 1 ||
            (parts[p].line_count > 0 && parts[p].lines == NULL) ||
            (parts[p].name != NULL && (parts[p].name[0] == '\0' || strlen(parts[p].name) > 63))) {
            say(message, message_size, "part %zu has a bad id, instrument, player count or name", p + 1);
            return REALIZATION_ERR_BAD_VALUE;
        }
    }
    size_t only = part_count;
    if (only_part != NULL) {
        only = part_named(parts, part_count, only_part);
        if (only == part_count) {
            say(message, message_size, "no part '%s'", only_part);
            return REALIZATION_ERR_UNKNOWN_REFERENCE;
        }
    }
    size_t lines = movement_line_count(movement);
    size_t *target = lines > 0 ? (size_t *)calloc(lines, sizeof(size_t)) : NULL;
    if (lines > 0 && target == NULL) {
        return REALIZATION_ERR_ALLOC;
    }
    bool *used = (bool *)calloc(part_count, sizeof(bool));
    int *voices = (int *)calloc(part_count, sizeof(int));
    if (used == NULL || voices == NULL) {
        free(target);
        free(used);
        free(voices);
        return REALIZATION_ERR_ALLOC;
    }
    RealizationResult result = REALIZATION_OK;
    for (size_t i = 0; i < lines && result == REALIZATION_OK; i++) {
        const Line *line = movement_line_at(movement, i);
        bool unknown = false;
        const char *unknown_part = "";
        target[i] = part_of_line(line, parts, part_count, assign, assign_count, &unknown, &unknown_part);
        if (unknown) {
            say(message, message_size, "no part '%s'", unknown_part);
            result = REALIZATION_ERR_UNKNOWN_REFERENCE;
        } else if (target[i] == part_count) {
            say(message, message_size, "line %s (%s) has no part", line_id(line), line_role_name(line_role(line)));
            result = REALIZATION_ERR_BAD_VALUE;
        } else if (only == part_count || target[i] == only) {
            used[target[i]] = true;
        }
    }
    if (result == REALIZATION_OK && only != part_count && !used[only]) {
        say(message, message_size, "no part '%s'", only_part); /* a part no line goes to is not made */
        result = REALIZATION_ERR_UNKNOWN_REFERENCE;
    }
    /* The parts a line goes to, in the order given. */
    for (size_t p = 0; p < part_count && result == REALIZATION_OK; p++) {
        if (!used[p]) {
            continue;
        }
        PerformerPart *part = NULL;
        const Instrument *instrument = parts[p].instrument;
        result = performer_part_create(parts[p].id, instrument->id, parts[p].name != NULL ? parts[p].name : instrument->name, 1,
                                       parts[p].players, instrument->staff_count, instrument->general_midi_program, &part);
        if (result == REALIZATION_OK) {
            performer_part_set_percussion(part, instrument->percussion);
            result = movement_add_part(movement, part);
            if (result != REALIZATION_OK) {
                performer_part_destroy(part);
            }
        }
        if (result != REALIZATION_OK) {
            say(message, message_size, "part '%s' cannot be made", parts[p].id);
        }
    }
    for (size_t i = 0; i < lines && result == REALIZATION_OK; i++) {
        size_t p = target[i];
        if (!used[p] || (only != part_count && p != only)) {
            continue;
        }
        const Line *line = movement_line_at(movement, i);
        ScoringAssignment assignment;
        memset(&assignment, 0, sizeof(assignment));
        if (snprintf(assignment.id, sizeof(assignment.id), "a-%s", line_id(line)) > REALIZATION_ID_MAX - 1) {
            say(message, message_size, "line %s has an id too long to assign", line_id(line));
            result = REALIZATION_ERR_BAD_VALUE;
            break;
        }
        snprintf(assignment.line, sizeof(assignment.line), "%s", line_id(line));
        snprintf(assignment.part, sizeof(assignment.part), "%s", parts[p].id);
        assignment.whole = true;
        assignment.staff = parts[p].instrument->staff_count >= 2 && !parts[p].instrument->percussion ? staff_of(line) : 1;
        assignment.voice = ++voices[p];
        result = movement_add_assignment(movement, &assignment);
        if (result != REALIZATION_OK) {
            say(message, message_size, "line %s cannot be assigned to part '%s'", line_id(line), parts[p].id);
        }
    }
    free(target);
    free(used);
    free(voices);
    if (result != REALIZATION_OK) {
        return result;
    }
    result = movement_score(movement, run);
    if (result != REALIZATION_OK) {
        say(message, message_size, "the lines cannot be scored into the parts");
    }
    return result;
}
