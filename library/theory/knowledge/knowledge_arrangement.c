#include <stdbool.h>
#include <string.h>

#include "theory/knowledge/knowledge_internal.h"

/* K7 arrangement role (kind function, subtype arrangement-role, R-841): the lines a section role rests, and the pass each line enters in. */

static const char *const CODES[] = {"intro", "body", "turnaround", "ending"};
static const char *const SECTIONS[] = {"core", "auxiliary"};

/* The twelve line role words (library/realization/line.c ROLE_NAMES; the theory cannot include the realization). */
static const char *const ROLES[] = {"melody",        "counter-melody", "harmony-line", "bass",   "chords",  "pad",
                                    "accompaniment", "drums",          "pedal",        "subject", "answer", "countersubject"};
#define ROLE_TOTAL (sizeof(ROLES) / sizeof(ROLES[0]))

/* The owned copy of a role word of the array item, or NULL after a refusal that names `field`. */
static const char *read_role(Slot *slot, const cJSON *item, const char *field, const char *path, char *message, size_t message_size,
                             KnowledgeStatus *status) {
    const char *text = knowledge_string_of(item);
    int index = knowledge_word_index(text, ROLES, ROLE_TOTAL);
    if (index < 0) {
        knowledge_fail(message, message_size, path, slot->entry.id, field, "not one of the twelve line role words");
        *status = KNOWLEDGE_ERR_FIELD;
        return NULL;
    }
    return ROLES[index];
}

static bool has_role(const char *const *roles, size_t count, const char *role) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(roles[i], role) == 0) {
            return true;
        }
    }
    return false;
}

KnowledgeStatus knowledge_arrangement_read(Slot *slot, const cJSON *entry, const char *path, char *message, size_t message_size) {
    const char *id = slot->entry.id;
    const cJSON *content = knowledge_member(entry, "content");
    if (!cJSON_IsObject(content)) {
        knowledge_fail(message, message_size, path, id, "content", "not an object");
        return KNOWLEDGE_ERR_FIELD;
    }
    ArrangementRole *role = &slot->arrangement_role;
    memset(role, 0, sizeof(*role));
    role->id = slot->entry.id;
    role->name = slot->entry.name;
    int index = 0;
    KnowledgeStatus status = knowledge_read_word(slot, content, "code", CODES, sizeof(CODES) / sizeof(CODES[0]), "not intro, body, turnaround or ending",
                                                 &index, path, message, message_size);
    if (status != KNOWLEDGE_OK) {
        return status;
    }
    role->code = CODES[index];
    status = knowledge_read_word(slot, content, "section", SECTIONS, sizeof(SECTIONS) / sizeof(SECTIONS[0]), "not core or auxiliary", &index, path,
                                 message, message_size);
    if (status != KNOWLEDGE_OK) {
        return status;
    }
    role->core = index == 0;
    const cJSON *rests = knowledge_member(content, "rests");
    if (!cJSON_IsArray(rests) || cJSON_GetArraySize(rests) > ARRANGEMENT_ROLES_MAX) {
        knowledge_fail(message, message_size, path, id, "content.rests", "not an array of 0 to 12 line role words");
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, rests) {
        const char *word = read_role(slot, item, "content.rests", path, message, message_size, &status);
        if (word == NULL) {
            return status;
        }
        if (has_role(role->rests, role->rest_count, word)) {
            knowledge_fail(message, message_size, path, id, "content.rests", "a role is named twice");
            return KNOWLEDGE_ERR_FIELD;
        }
        role->rests[role->rest_count++] = word;
    }
    const cJSON *enter = knowledge_member(content, "enter");
    if (enter == NULL) {
        slot->has_arrangement_role = true;
        return KNOWLEDGE_OK;
    }
    if (!cJSON_IsArray(enter) || cJSON_GetArraySize(enter) > ARRANGEMENT_ROLES_MAX) {
        knowledge_fail(message, message_size, path, id, "content.enter", "not an array of 0 to 12 rows");
        return KNOWLEDGE_ERR_FIELD;
    }
    const char *entered[ARRANGEMENT_ROLES_MAX];
    cJSON_ArrayForEach(item, enter) {
        if (!cJSON_IsObject(item)) {
            knowledge_fail(message, message_size, path, id, "content.enter", "a row is not an object");
            return KNOWLEDGE_ERR_FIELD;
        }
        const char *word = read_role(slot, knowledge_member(item, "role"), "content.enter.role", path, message, message_size, &status);
        if (word == NULL) {
            return status;
        }
        if (has_role(entered, role->enter_count, word)) {
            knowledge_fail(message, message_size, path, id, "content.enter.role", "a role is named twice");
            return KNOWLEDGE_ERR_FIELD;
        }
        const cJSON *pass = knowledge_member(item, "pass");
        if (!knowledge_in_range(pass, 1, 4)) {
            knowledge_fail(message, message_size, path, id, "content.enter.pass", "not an integer from 1 to 4");
            return KNOWLEDGE_ERR_FIELD;
        }
        entered[role->enter_count] = word;
        role->enter[role->enter_count].role = word;
        role->enter[role->enter_count].pass = pass->valueint;
        role->enter_count++;
    }
    slot->has_arrangement_role = true;
    return KNOWLEDGE_OK;
}

const ArrangementRole *knowledge_snapshot_arrangement_role(const KnowledgeSnapshot *snapshot, const char *code) {
    for (size_t i = 0; snapshot != NULL && code != NULL && i < snapshot->count; i++) {
        const Slot *slot = &snapshot->slots[i];
        if (slot->has_arrangement_role && strcmp(slot->arrangement_role.code, code) == 0) {
            return &slot->arrangement_role;
        }
    }
    return NULL;
}

size_t knowledge_snapshot_arrangement_role_count(const KnowledgeSnapshot *snapshot) {
    size_t count = 0;
    for (size_t i = 0; snapshot != NULL && i < snapshot->count; i++) {
        count += snapshot->slots[i].has_arrangement_role ? 1 : 0;
    }
    return count;
}

const ArrangementRole *knowledge_snapshot_arrangement_role_at(const KnowledgeSnapshot *snapshot, size_t index) {
    for (size_t i = 0; snapshot != NULL && i < snapshot->count; i++) {
        if (snapshot->slots[i].has_arrangement_role && index-- == 0) {
            return &snapshot->slots[i].arrangement_role;
        }
    }
    return NULL;
}
