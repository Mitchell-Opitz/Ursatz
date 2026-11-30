#include "composition/forms.h"

#include <stdio.h>
#include <string.h>

#include <model/pitch/pitch_arithmetic.h>
#include <model/pitch/region.h>
#include <plan/section.h>
#include <plan/section_json.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <theory/tonality/region_relation.h>

#include "base/knowledge.h"

#define FORM_SECTIONS_MAX 32

static bool refuse(char *path, size_t path_size, char *message, size_t message_size, const char *where, const char *text) {
    snprintf(path, path_size, "%s", where);
    snprintf(message, message_size, "%s", text);
    return false;
}

bool workshop_form_entry_check(const cJSON *entry, char *path, size_t path_size, char *message, size_t message_size) {
    const cJSON *kind = cJSON_GetObjectItemCaseSensitive(entry, "kind");
    if (!cJSON_IsString(kind) || strcmp(kind->valuestring, "form") != 0) {
        return true;
    }
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(entry, "content");
    const cJSON *meter = cJSON_GetObjectItemCaseSensitive(content, "meter");
    const cJSON *sections = cJSON_GetObjectItemCaseSensitive(content, "sections");
    static const char *const meters[] = {"2/4", "3/4", "4/4", "6/8"};
    bool meter_ok = false;
    for (size_t i = 0; cJSON_IsString(meter) && i < sizeof meters / sizeof meters[0]; i++) {
        meter_ok = meter_ok || strcmp(meter->valuestring, meters[i]) == 0;
    }
    if (!meter_ok) {
        return refuse(path, path_size, message, message_size, "/content/meter", "a form's meter is 2/4, 3/4, 4/4 or 6/8");
    }
    if (!cJSON_IsArray(sections) || cJSON_GetArraySize(sections) < 1 || cJSON_GetArraySize(sections) > FORM_SECTIONS_MAX) {
        return refuse(path, path_size, message, message_size, "/content/sections", "a form has 1 to 32 sections");
    }
    int index = 0;
    const cJSON *section;
    cJSON_ArrayForEach(section, sections) {
        char where[96];
        SectionDescription description;
        SectionError refused;
        snprintf(where, sizeof where, "/content/sections/%d", index);
        if (!cJSON_IsObject(section)) {
            return refuse(path, path_size, message, message_size, where, "a section is an object");
        }
        if (!section_from_json(section, SECTION_USE_REQUEST, NULL, 0, &description, &refused)) {
            snprintf(path, path_size, "%s%s", where, refused.path);
            snprintf(message, message_size, "%s", refused.message);
            return false;
        }
        int earlier = 0;
        const cJSON *other;
        cJSON_ArrayForEach(other, sections) {
            const cJSON *id = cJSON_GetObjectItemCaseSensitive(other, "id");
            const cJSON *mine = cJSON_GetObjectItemCaseSensitive(section, "id");
            if (earlier < index && cJSON_IsString(id) && cJSON_IsString(mine) && strcmp(id->valuestring, mine->valuestring) == 0) {
                snprintf(path, path_size, "%s/id", where);
                snprintf(message, message_size, "section id '%.15s' is used twice", mine->valuestring);
                return false;
            }
            earlier++;
        }
        index++;
    }
    return true;
}

/* The pitch class of a tonic written as a letter and any sharps or flats ("D", "F#", "Eb"); -1 for anything else. */
static int tonic_class(const char *text) {
    static const PitchLetter LETTERS[7] = {PITCH_LETTER_A, PITCH_LETTER_B, PITCH_LETTER_C, PITCH_LETTER_D, PITCH_LETTER_E, PITCH_LETTER_F, PITCH_LETTER_G};
    if (!text || text[0] < 'A' || text[0] > 'G') {
        return -1;
    }
    int accidental = 0;
    for (const char *mark = text + 1; *mark; mark++) {
        if (*mark != '#' && *mark != 'b') {
            return -1;
        }
        accidental += *mark == '#' ? 1 : -1;
    }
    return pitch_class_of_letter(LETTERS[text[0] - 'A'], accidental);
}

static const char *word_of(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsString(item) ? item->valuestring : "";
}

/* The id of the first relation (in id order) that resolves from the home region to the target, or NULL. */
static const char *relation_between(const KnowledgeSnapshot *snapshot, const Region *home, const Region *target) {
    for (size_t i = 0; i < knowledge_snapshot_entry_count(snapshot); i++) {
        const KnowledgeEntry *entry = knowledge_snapshot_entry_at(snapshot, i);
        const Relation *relation = entry ? knowledge_snapshot_relation(snapshot, entry->id) : NULL;
        Region resolved;
        if (relation && region_resolve(snapshot, relation, home, &resolved, NULL, 0) == REGION_RELATION_OK && region_equals(&resolved, target)) {
            return entry->id;
        }
    }
    return NULL;
}

/* A section's {tonic, material} region as {relation, anchor: "home"} when a relation of the snapshot from the home key gives it. */
static void relate_region(cJSON *section, const KnowledgeSnapshot *snapshot, const Region *home) {
    const cJSON *region = cJSON_GetObjectItemCaseSensitive(section, "region");
    const int center = tonic_class(word_of(region, "tonic"));
    const PitchMaterial *material = knowledge_snapshot_material_named(snapshot, word_of(region, "material"));
    if (!snapshot || !home || center < 0 || !material) {
        return;
    }
    Region target = region_tonal(center, material);
    const char *id = relation_between(snapshot, home, &target);
    cJSON *replacement = id ? cJSON_CreateObject() : NULL;
    if (replacement && cJSON_AddStringToObject(replacement, "relation", id) && cJSON_AddStringToObject(replacement, "anchor", "home")) {
        cJSON_ReplaceItemInObjectCaseSensitive(section, "region", replacement);
    } else {
        cJSON_Delete(replacement);
    }
}

bool workshop_form_content_from_request(const cJSON *request, cJSON **content, char *path, size_t path_size, char *message, size_t message_size) {
    *content = NULL;
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(request, "schema_version");
    const cJSON *form = cJSON_GetObjectItemCaseSensitive(request, "form");
    const cJSON *sections = cJSON_GetObjectItemCaseSensitive(request, "sections");
    bool loop = (cJSON_IsNumber(version) && version->valuedouble == 1) || (cJSON_IsString(form) && strcmp(form->valuestring, "game-loop") == 0);
    if (!loop || !cJSON_IsArray(sections) || cJSON_GetArraySize(sections) == 0) {
        return refuse(path, path_size, message, message_size, "/params/item", "only a game loop's sections make a form");
    }
    const KnowledgeSnapshot *snapshot = workshop_knowledge_snapshot();
    const char *key = word_of(request, "key");
    const char *material_word = word_of(request, cJSON_GetObjectItemCaseSensitive(request, "material") ? "material" : "mode");
    const int home_center = tonic_class(key);
    const PitchMaterial *home_material = snapshot ? knowledge_snapshot_material_named(snapshot, material_word) : NULL;
    Region home = region_tonal(home_center < 0 ? 0 : home_center, home_material);
    bool relate = snapshot && home_center >= 0 && home_material;
    cJSON *made = cJSON_CreateObject();
    cJSON *list = made ? cJSON_AddArrayToObject(made, "sections") : NULL;
    if (!list || !cJSON_AddStringToObject(made, "meter", word_of(request, "meter"))) {
        cJSON_Delete(made);
        return refuse(path, path_size, message, message_size, "", "out of memory");
    }
    int index = 0;
    const cJSON *section;
    cJSON_ArrayForEach(section, sections) {
        static const char *const SKIPPED[] = {"fill", "preferences"};
        SectionDescription description;
        SectionError refused;
        /* `part` is the old name of `role`, and a member given as null is a member not given, as the piece request reads them */
        cJSON *named = cJSON_Duplicate(section, true);
        for (cJSON *member = named ? named->child : NULL; member;) {
            cJSON *next = member->next;
            if (cJSON_IsNull(member)) {
                cJSON_Delete(cJSON_DetachItemViaPointer(named, member));
            }
            member = next;
        }
        cJSON *part = named ? cJSON_DetachItemFromObjectCaseSensitive(named, "part") : NULL;
        if (part && !cJSON_AddItemToObject(named, "role", part)) {
            cJSON_Delete(part);
        }
        const bool copied = named != NULL;
        bool read = copied && section_from_json(named, SECTION_USE_REQUEST, SKIPPED, 2, &description, &refused);
        cJSON_Delete(named);
        if (!read) {
            cJSON_Delete(made);
            snprintf(path, path_size, "/params/item");
            snprintf(message, message_size, "section %d of the piece: %s", index, copied ? refused.message : "out of memory");
            return false;
        }
        cJSON *written = section_to_json(&description, SECTION_USE_REQUEST);
        if (!written || !cJSON_AddItemToArray(list, written)) {
            cJSON_Delete(written);
            cJSON_Delete(made);
            return refuse(path, path_size, message, message_size, "", "out of memory");
        }
        if (relate) {
            relate_region(written, snapshot, &home);
        }
        index++;
    }
    *content = made;
    return true;
}

bool workshop_form_apply(const char *id, cJSON *body, char *message, size_t message_size) {
    const KnowledgeSnapshot *snapshot = workshop_knowledge_snapshot();
    const cJSON *entry = snapshot ? knowledge_snapshot_entry_json(snapshot, id) : NULL;
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(entry, "content");
    if (!cJSON_IsObject(entry) || strcmp(word_of(entry, "kind"), "form") != 0 || strcmp(word_of(entry, "subtype"), "loop") != 0 ||
        !cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(content, "sections"))) {
        snprintf(message, message_size, "'%.80s' is not a form of hers", id);
        return false;
    }
    cJSON *request = cJSON_GetObjectItemCaseSensitive(body, "request");
    if (!cJSON_IsObject(request)) {
        cJSON_DeleteItemFromObjectCaseSensitive(body, "request");
        request = cJSON_AddObjectToObject(body, "request");
    }
    cJSON *sections = cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(content, "sections"), true);
    cJSON *section = NULL;
    bool ok = request && sections;
    cJSON *to_fill = ok ? sections : NULL;
    cJSON_ArrayForEach(section, to_fill) {
        cJSON *fill = cJSON_CreateObject();
        ok = fill && cJSON_AddStringToObject(fill, "kind", "empty") && cJSON_AddItemToObject(section, "fill", fill);
        if (!ok) {
            cJSON_Delete(fill);
        }
    }
    cJSON_DeleteItemFromObjectCaseSensitive(request, "form");
    cJSON_DeleteItemFromObjectCaseSensitive(request, "schema_version");
    cJSON_DeleteItemFromObjectCaseSensitive(request, "meter");
    cJSON_DeleteItemFromObjectCaseSensitive(request, "sections");
    cJSON_DeleteItemFromObjectCaseSensitive(body, "form_entry");
    ok = ok && cJSON_AddNumberToObject(request, "schema_version", 1) && cJSON_AddStringToObject(request, "meter", word_of(content, "meter")) &&
         cJSON_AddItemToObject(request, "sections", sections) && cJSON_AddStringToObject(body, "form_entry", id);
    if (!ok) {
        if (sections && !cJSON_GetObjectItemCaseSensitive(request, "sections")) {
            cJSON_Delete(sections);
        }
        snprintf(message, message_size, "out of memory");
    }
    return ok;
}

cJSON *workshop_form_list(void) {
    const KnowledgeSnapshot *snapshot = workshop_knowledge_snapshot();
    cJSON *list = cJSON_CreateArray();
    for (size_t i = 0; list && snapshot && i < knowledge_snapshot_entry_count(snapshot); i++) {
        const KnowledgeEntry *entry = knowledge_snapshot_entry_at(snapshot, i);
        if (!entry || strcmp(entry->kind, "form") != 0) {
            continue;
        }
        const cJSON *json = knowledge_snapshot_entry_json(snapshot, entry->id);
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(json, "content");
        cJSON *item = cJSON_CreateObject();
        cJSON *rows = item ? cJSON_AddArrayToObject(item, "sections") : NULL;
        bool ok = rows && cJSON_AddStringToObject(item, "id", entry->id) && cJSON_AddStringToObject(item, "name", entry->name) &&
                  cJSON_AddStringToObject(item, "meter", word_of(content, "meter"));
        const cJSON *section;
        const cJSON *source = ok ? cJSON_GetObjectItemCaseSensitive(content, "sections") : NULL;
        cJSON_ArrayForEach(section, source) {
            const cJSON *bars = cJSON_GetObjectItemCaseSensitive(section, "bars");
            const cJSON *letter = cJSON_GetObjectItemCaseSensitive(section, "letter");
            cJSON *row = cJSON_CreateObject();
            ok = row && cJSON_AddStringToObject(row, "id", word_of(section, "id")) && cJSON_AddStringToObject(row, "role", word_of(section, "role")) &&
                 cJSON_AddItemToObject(row, "letter", letter ? cJSON_Duplicate(letter, true) : cJSON_CreateNull()) &&
                 cJSON_AddItemToObject(row, "bars", bars ? cJSON_Duplicate(bars, true) : cJSON_CreateNull()) && cJSON_AddItemToArray(rows, row);
            if (!ok) {
                cJSON_Delete(row);
            }
        }
        if (!ok || !cJSON_AddItemToArray(list, item)) {
            cJSON_Delete(item);
            cJSON_Delete(list);
            return NULL;
        }
    }
    return list;
}
