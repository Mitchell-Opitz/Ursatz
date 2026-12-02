#include "store_internal.h"
#include "base/knowledge.h"

/*
 * The family of a motif (R-812): its root, the motifs derived from or joined from the family's members, the themes made from them by a
 * preset, and the themes and pieces that use them. One pass over the current version of every item, under the store lock.
 */

#define FAMILY_HOPS_MAX 32

typedef enum { HOW_ROOT, HOW_DERIVED, HOW_COMBINED, HOW_PRESET, HOW_USES } HowKind;

typedef struct {
    const char *id;
    cJSON *item;
    cJSON *body;
    int version;
    bool member;
    bool counted;
} Record;

typedef struct {
    size_t record;
    int parent; /* index in the members, -1 for the root */
    int depth;
    HowKind how;
} Member;

static const cJSON *member_of(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

static bool is_type(const Record *record, const char *type) {
    return strcmp(common_json_string(record->item, "type"), type) == 0;
}

static const cJSON *motif_derived(const Record *record) {
    const cJSON *derived = member_of(member_of(record->body, "motif"), "derived");
    return cJSON_IsObject(derived) ? derived : NULL;
}

static bool is_variant(const Record *record) {
    const cJSON *derived = motif_derived(record);
    return derived && !cJSON_IsTrue(member_of(derived, "standalone"));
}

static const cJSON *sources_of(const cJSON *derived) {
    const cJSON *sources = member_of(derived, "sources");
    return cJSON_IsArray(sources) ? sources : NULL;
}

static Record *find_record(Record *records, size_t count, const char *id) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(records[i].id, id) == 0) {
            return &records[i];
        }
    }
    return NULL;
}

/* The use of id in the record's current version, or NULL. */
static const cJSON *use_of(const Record *record, const char *id) {
    const cJSON *use = NULL;
    cJSON_ArrayForEach(use, member_of(record->body, "uses")) {
        if (strcmp(common_json_string(use, "item_id"), id) == 0) {
            return use;
        }
    }
    return NULL;
}

/* How the record comes from the member id: HOW_ROOT when it does not. */
static HowKind relation(const Record *record, const char *id) {
    if (is_type(record, "motif")) {
        const cJSON *derived = motif_derived(record);
        const cJSON *sources = derived ? sources_of(derived) : NULL;
        const cJSON *source = NULL;
        cJSON_ArrayForEach(source, sources) {
            if (strcmp(common_json_string(source, "item_id"), id) == 0) {
                return HOW_COMBINED;
            }
        }
        if (derived && !sources && strcmp(common_json_string(derived, "source_item"), id) == 0) {
            return HOW_DERIVED;
        }
        return HOW_ROOT;
    }
    if (is_type(record, "theme")) {
        const cJSON *derived = member_of(record->body, "derived");
        if (cJSON_IsObject(derived) && strcmp(common_json_string(derived, "source_item"), id) == 0) {
            return HOW_PRESET;
        }
    }
    return (is_type(record, "theme") || is_type(record, "piece")) && use_of(record, id) ? HOW_USES : HOW_ROOT;
}

static bool reference_names(const cJSON *wrapper, const char *id) {
    const cJSON *inner = cJSON_IsObject(wrapper) ? member_of(wrapper, "$item") : NULL;
    return inner && strcmp(common_json_string(inner, "item_id"), id) == 0;
}

/* The motive id (of request.motives) that names id, or NULL. */
static bool motive_ids_name(const cJSON *request, const char *motive_id, const char *id) {
    const cJSON *motive = NULL;
    cJSON_ArrayForEach(motive, member_of(request, "motives")) {
        if (strcmp(common_json_string(motive, "id"), motive_id) == 0 && reference_names(motive, id)) {
            return true;
        }
    }
    return false;
}

static bool add_place(cJSON *places, const char *name) {
    cJSON *entry = cJSON_CreateString(name);
    if (!entry) {
        return false;
    }
    cJSON_AddItemToArray(places, entry);
    return true;
}

/* The places of a theme or piece that name id: slots and ideas and the accompaniment, or the sections (a motive or a theme plan fills them) and the piece's own motive. */
static bool collect_places(const Record *record, const char *id, cJSON *places) {
    const cJSON *request = member_of(record->body, "request");
    bool ok = true;
    if (is_type(record, "theme")) {
        const cJSON *entry = NULL;
        cJSON_ArrayForEach(entry, member_of(request, "slots")) {
            if (ok && cJSON_IsString(entry) && motive_ids_name(request, entry->valuestring, id)) {
                ok = add_place(places, entry->string);
            }
        }
        cJSON_ArrayForEach(entry, member_of(request, "ideas")) {
            if (ok && cJSON_IsString(entry) && motive_ids_name(request, entry->valuestring, id)) {
                ok = add_place(places, entry->string);
            }
        }
        if (ok && reference_names(member_of(member_of(request, "accompaniment"), "motive"), id)) {
            ok = add_place(places, "accompaniment");
        }
        return ok;
    }
    const cJSON *section = NULL;
    cJSON_ArrayForEach(section, member_of(request, "sections")) {
        const cJSON *fill = member_of(section, "fill");
        if (ok && (reference_names(member_of(fill, "motive"), id) || reference_names(member_of(fill, "plan"), id))) {
            const char *name = common_json_string(section, "id");
            ok = add_place(places, name[0] != '\0' ? name : common_json_string(section, "name"));
        }
    }
    if (ok && reference_names(member_of(request, "motive"), id)) {
        ok = add_place(places, "piece");
    }
    return ok;
}

static bool add_copy(cJSON *object, const char *name, const cJSON *value) {
    cJSON *copy = cJSON_IsNull(value) || !value ? cJSON_CreateNull() : cJSON_Duplicate(value, true);
    if (!copy || !cJSON_AddItemToObject(object, name, copy)) {
        cJSON_Delete(copy);
        return false;
    }
    return true;
}

static bool how_derived(cJSON *how, const cJSON *derived) {
    return cJSON_AddStringToObject(how, "kind", "derived") && add_copy(how, "operations", member_of(derived, "operations")) &&
           add_copy(how, "derivation_kind", member_of(derived, "kind")) && add_copy(how, "kept", member_of(derived, "kept")) &&
           add_copy(how, "changed", member_of(derived, "changed")) && add_copy(how, "flag", member_of(derived, "flag"));
}

static bool how_combined(cJSON *how, const cJSON *derived, Record *records, size_t count) {
    cJSON *sources = cJSON_AddArrayToObject(how, "sources");
    bool ok = cJSON_AddStringToObject(how, "kind", "combined") && sources;
    const cJSON *source = NULL;
    cJSON_ArrayForEach(source, sources_of(derived)) {
        const Record *named = find_record(records, count, common_json_string(source, "item_id"));
        cJSON *entry = ok ? cJSON_CreateObject() : NULL;
        ok = entry && cJSON_AddStringToObject(entry, "item_id", common_json_string(source, "item_id")) &&
             cJSON_AddStringToObject(entry, "name", named ? common_json_string(named->item, "name") : "") &&
             add_copy(entry, "segment", member_of(source, "segment")) && add_copy(entry, "transpose", member_of(source, "transpose"));
        if (ok) {
            cJSON_AddItemToArray(sources, entry);
        } else {
            cJSON_Delete(entry);
        }
    }
    return ok;
}

static bool how_preset(cJSON *how, const Record *record) {
    const char *preset = common_json_string(member_of(record->body, "derived"), "preset");
    const KnowledgeSnapshot *snapshot = workshop_knowledge_snapshot();
    const cJSON *entry = snapshot && preset[0] != '\0' ? knowledge_snapshot_entry_json(snapshot, preset) : NULL;
    const cJSON *name = entry ? member_of(entry, "name") : NULL;
    return cJSON_AddStringToObject(how, "kind", "preset") && cJSON_AddStringToObject(how, "preset", preset) &&
           (cJSON_IsString(name) ? cJSON_AddStringToObject(how, "preset_name", name->valuestring) != NULL
                                 : cJSON_AddNullToObject(how, "preset_name") != NULL);
}

static bool how_uses(cJSON *how, const Record *record, const Record *parent) {
    const cJSON *use = use_of(record, parent->id);
    const cJSON *number = member_of(use, "version");
    int used = cJSON_IsNumber(number) ? number->valueint : 0;
    cJSON *places = cJSON_CreateArray();
    bool ok = places && cJSON_AddStringToObject(how, "kind", "uses") && cJSON_AddNumberToObject(how, "version", used) &&
              cJSON_AddBoolToObject(how, "behind", used < parent->version) && collect_places(record, parent->id, places);
    if (ok) {
        ok = cJSON_AddItemToObject(how, "where", places);
        places = ok ? NULL : places;
    }
    cJSON_Delete(places);
    /* a theme that has been composed says how it developed its motive: the developments of its first theme, as the compose result keeps them */
    const cJSON *summary = member_of(member_of(record->body, "result"), "summary");
    const cJSON *developments = member_of(cJSON_GetArrayItem(member_of(summary, "themes"), 0), "developments");
    if (ok && is_type(record, "theme") && cJSON_IsArray(developments)) {
        ok = add_copy(how, "developments", developments);
    }
    return ok;
}

static cJSON *member_entry(Record *records, size_t count, const Member *members, size_t index) {
    const Member *member = &members[index];
    const Record *record = &records[member->record];
    const Record *parent = member->parent >= 0 ? &records[members[member->parent].record] : NULL;
    const cJSON *derived = is_type(record, "motif") ? motif_derived(record) : NULL;
    bool motif = is_type(record, "motif");
    cJSON *entry = cJSON_CreateObject();
    cJSON *how = entry ? cJSON_CreateObject() : NULL;
    bool ok = entry && how && cJSON_AddStringToObject(entry, "id", record->id) &&
              cJSON_AddStringToObject(entry, "name", common_json_string(record->item, "name")) &&
              cJSON_AddStringToObject(entry, "type", common_json_string(record->item, "type")) &&
              cJSON_AddStringToObject(entry, "project_id", common_json_string(record->item, "project_id")) &&
              cJSON_AddNumberToObject(entry, "version", record->version) &&
              (parent ? cJSON_AddStringToObject(entry, "parent", parent->id) != NULL : cJSON_AddNullToObject(entry, "parent") != NULL) &&
              cJSON_AddNumberToObject(entry, "depth", member->depth) &&
              cJSON_AddBoolToObject(entry, "variant", motif && is_variant(record)) &&
              cJSON_AddBoolToObject(entry, "promoted", derived && cJSON_IsTrue(member_of(derived, "standalone")) && !sources_of(derived));
    HowKind kind = member->how;
    if (kind == HOW_ROOT && derived) {
        kind = sources_of(derived) ? HOW_COMBINED : HOW_DERIVED;
    }
    if (ok) {
        switch (kind) {
        case HOW_DERIVED:
            ok = how_derived(how, derived);
            break;
        case HOW_COMBINED:
            ok = how_combined(how, derived, records, count);
            break;
        case HOW_PRESET:
            ok = how_preset(how, record);
            break;
        case HOW_USES:
            ok = how_uses(how, record, parent);
            break;
        default:
            ok = cJSON_AddStringToObject(how, "kind", "root") != NULL;
            break;
        }
    }
    if (ok) {
        ok = cJSON_AddItemToObject(entry, "how", how);
        how = ok ? NULL : how;
    }
    cJSON_Delete(how);
    if (!ok) {
        cJSON_Delete(entry);
        return NULL;
    }
    return entry;
}

static UrsatzStatus family_locked(const char *id, bool all_projects, cJSON **out) {
    CommonNames names = {0};
    if (!store_is_valid_id(id)) {
        return workshop_fail(URSATZ_ERR_REQUEST, "invalid id");
    }
    if (store_item_ids_locked(&names) != URSATZ_OK) {
        common_names_free(&names);
        return workshop_fail(URSATZ_ERR_INTERNAL, "material store failure");
    }
    Record *records = names.count ? calloc(names.count, sizeof *records) : NULL;
    Member *members = names.count ? calloc(names.count, sizeof *members) : NULL;
    size_t count = 0;
    size_t member_count = 0;
    int elsewhere = 0;
    cJSON *answer = NULL;
    UrsatzStatus result = URSATZ_OK;
    if (names.count && (!records || !members)) {
        result = workshop_fail(URSATZ_ERR_ALLOC, "out of memory");
    }
    for (size_t i = 0; result == URSATZ_OK && i < names.count; i++) {
        Record record = {names.items[i], NULL, NULL, 0, false, false};
        if (store_load_item_locked(record.id, &record.item) != URSATZ_OK) {
            continue;
        }
        const char *type = common_json_string(record.item, "type");
        record.version = store_current_version_of(record.item);
        if ((strcmp(type, "motif") != 0 && strcmp(type, "theme") != 0 && strcmp(type, "piece") != 0) ||
            store_read_version_locked(record.id, record.version, &record.body) != URSATZ_OK) {
            cJSON_Delete(record.item);
            continue;
        }
        records[count++] = record;
    }
    Record *start = result == URSATZ_OK ? find_record(records, count, id) : NULL;
    if (result == URSATZ_OK && !start) {
        result = workshop_fail(URSATZ_ERR_NOT_FOUND, "not found");
    } else if (result == URSATZ_OK && !is_type(start, "motif")) {
        result = workshop_fail(URSATZ_ERR_REQUEST, "only a motif has a family");
    }
    Record *root = start;
    for (int hops = 0; result == URSATZ_OK && hops < FAMILY_HOPS_MAX && is_variant(root); hops++) {
        Record *up = find_record(records, count, common_json_string(motif_derived(root), "source_item"));
        if (!up || !is_type(up, "motif")) {
            break;
        }
        root = up;
    }
    if (result == URSATZ_OK) {
        root->member = true;
        members[member_count++] = (Member){(size_t)(root - records), -1, 0, HOW_ROOT};
        const char *project = common_json_string(root->item, "project_id");
        for (size_t at = 0; at < member_count; at++) {
            const Record *parent = &records[members[at].record];
            for (size_t r = 0; r < count; r++) {
                if (records[r].member) {
                    continue;
                }
                HowKind how = relation(&records[r], parent->id);
                if (how == HOW_ROOT) {
                    continue;
                }
                if (!all_projects && strcmp(common_json_string(records[r].item, "project_id"), project) != 0) {
                    if (!records[r].counted) {
                        records[r].counted = true;
                        elsewhere++;
                    }
                    continue;
                }
                records[r].member = true;
                members[member_count++] = (Member){r, (int)at, members[at].depth + 1, how};
            }
        }
        answer = cJSON_CreateObject();
        cJSON *list = answer ? cJSON_AddArrayToObject(answer, "members") : NULL;
        bool ok = answer && list && cJSON_AddStringToObject(answer, "root", root->id) &&
                  cJSON_AddStringToObject(answer, "project_id", project) && cJSON_AddNumberToObject(answer, "elsewhere", elsewhere);
        for (size_t m = 0; ok && m < member_count; m++) {
            cJSON *entry = member_entry(records, count, members, m);
            ok = entry != NULL;
            if (ok) {
                cJSON_AddItemToArray(list, entry);
            }
        }
        if (!ok) {
            cJSON_Delete(answer);
            answer = NULL;
            result = workshop_fail(URSATZ_ERR_ALLOC, "out of memory");
        }
    }
    for (size_t i = 0; i < count; i++) {
        cJSON_Delete(records[i].item);
        cJSON_Delete(records[i].body);
    }
    free(records);
    free(members);
    common_names_free(&names);
    *out = result == URSATZ_OK ? answer : NULL;
    return result;
}

UrsatzStatus workshop_material_family(const char *id, bool all_projects, cJSON **out) {
    *out = NULL;
    LOCK();
    UrsatzStatus result = store_ready ? family_locked(id, all_projects, out) : workshop_fail(URSATZ_ERR_INTERNAL, "material store failure");
    UNLOCK();
    return result;
}

/* --- the motifs of a project (R-848) -------------------------------------------------------------------------------------------------- */

#define ID_MAX 96

/* The record of an item's current version: false when the item or its version is not there. The caller frees item and body. */
static bool load_record_locked(const char *id, Record *record) {
    *record = (Record){id, NULL, NULL, 0, false, false};
    if (store_load_item_locked(id, &record->item) != URSATZ_OK) {
        return false;
    }
    record->version = store_current_version_of(record->item);
    if (store_read_version_locked(id, record->version, &record->body) != URSATZ_OK) {
        cJSON_Delete(record->item);
        record->item = NULL;
        return false;
    }
    return true;
}

static void free_record(Record *record) {
    cJSON_Delete(record->item);
    cJSON_Delete(record->body);
}

/* The root of the motif id, as the family finds it: the end of its derived.source_item links while it is a variant, at most FAMILY_HOPS_MAX
 * hops. False when id is no motif. */
static bool root_of_locked(const char *id, char *root, size_t size) {
    char current[ID_MAX];
    snprintf(current, sizeof current, "%s", id);
    bool found = false;
    for (int hops = 0; hops <= FAMILY_HOPS_MAX; hops++) {
        Record record;
        if (!store_is_valid_id(current) || !load_record_locked(current, &record)) {
            break;
        }
        bool motif = is_type(&record, "motif");
        if (motif) {
            snprintf(root, size, "%s", current);
            found = true;
        }
        bool up = motif && is_variant(&record);
        if (up) {
            snprintf(current, sizeof current, "%s", common_json_string(motif_derived(&record), "source_item"));
        }
        free_record(&record);
        if (!up) {
            break;
        }
    }
    return found;
}

/* Adds the root of the motif id to roots, once. False on allocation failure. */
static bool add_root_locked(cJSON *roots, const char *id) {
    char root[ID_MAX];
    if (!root_of_locked(id, root, sizeof root)) {
        return true;
    }
    const cJSON *known = NULL;
    cJSON_ArrayForEach(known, roots) {
        if (strcmp(known->valuestring, root) == 0) {
            return true;
        }
    }
    cJSON *entry = cJSON_CreateString(root);
    if (!entry || !cJSON_AddItemToArray(roots, entry)) {
        cJSON_Delete(entry);
        return false;
    }
    return true;
}

/* A track of the project: {item_id, name, type, version}. */
static bool add_track(cJSON *tracks, const Record *record, const char *id) {
    cJSON *track = cJSON_CreateObject();
    if (!track || !cJSON_AddStringToObject(track, "item_id", id) || !cJSON_AddStringToObject(track, "name", common_json_string(record->item, "name")) ||
        !cJSON_AddStringToObject(track, "type", common_json_string(record->item, "type")) || !cJSON_AddNumberToObject(track, "version", record->version) ||
        !cJSON_AddItemToArray(tracks, track)) {
        cJSON_Delete(track);
        return false;
    }
    return true;
}

/* The family of a root, cut to the members of project_id: {root: {item_id, name, project_id}, members}. */
static cJSON *motif_entry_locked(const char *root, const char *project_id) {
    cJSON *family = NULL;
    if (family_locked(root, true, &family) != URSATZ_OK) {
        return NULL;
    }
    cJSON *entry = cJSON_CreateObject();
    cJSON *head = entry ? cJSON_AddObjectToObject(entry, "root") : NULL;
    cJSON *kept = head ? cJSON_AddArrayToObject(entry, "members") : NULL;
    const cJSON *first = cJSON_GetArrayItem(member_of(family, "members"), 0);
    bool ok = kept && cJSON_AddStringToObject(head, "item_id", root) && cJSON_AddStringToObject(head, "name", common_json_string(first, "name")) &&
              cJSON_AddStringToObject(head, "project_id", common_json_string(first, "project_id"));
    const cJSON *member = NULL;
    cJSON_ArrayForEach(member, member_of(family, "members")) {
        if (ok && strcmp(common_json_string(member, "project_id"), project_id) == 0) {
            cJSON *copy = cJSON_Duplicate(member, true);
            ok = copy && cJSON_AddItemToArray(kept, copy);
            if (!ok) {
                cJSON_Delete(copy);
            }
        }
    }
    cJSON_Delete(family);
    if (!ok) {
        cJSON_Delete(entry);
        return NULL;
    }
    return entry;
}

static UrsatzStatus project_motifs_locked(const char *project_id, cJSON **out) {
    CommonNames names = {0};
    if (store_item_ids_locked(&names) != URSATZ_OK) {
        common_names_free(&names);
        return workshop_fail(URSATZ_ERR_INTERNAL, "material store failure");
    }
    cJSON *answer = cJSON_CreateObject();
    cJSON *tracks = answer ? cJSON_AddArrayToObject(answer, "tracks") : NULL;
    cJSON *motifs = tracks ? cJSON_AddArrayToObject(answer, "motifs") : NULL;
    cJSON *roots = cJSON_CreateArray();
    cJSON *used = cJSON_CreateArray();
    bool ok = motifs && roots && used && cJSON_AddStringToObject(answer, "project_id", project_id);
    for (size_t i = 0; ok && i < names.count; i++) {
        Record record;
        if (!load_record_locked(names.items[i], &record)) {
            continue;
        }
        if (strcmp(common_json_string(record.item, "project_id"), project_id) == 0) {
            if (is_type(&record, "motif")) {
                ok = add_root_locked(roots, names.items[i]);
            } else if (is_type(&record, "theme") || is_type(&record, "piece")) {
                ok = add_track(tracks, &record, names.items[i]);
                const cJSON *use = NULL;
                cJSON_ArrayForEach(use, member_of(record.body, "uses")) {
                    cJSON *id = ok ? cJSON_CreateString(common_json_string(use, "item_id")) : NULL;
                    ok = id && cJSON_AddItemToArray(used, id);
                    if (!ok) {
                        cJSON_Delete(id);
                    }
                }
            }
        }
        free_record(&record);
    }
    const cJSON *id = NULL;
    cJSON_ArrayForEach(id, used) {
        ok = ok && add_root_locked(roots, id->valuestring);
    }
    const cJSON *root = NULL;
    cJSON_ArrayForEach(root, roots) {
        cJSON *entry = ok ? motif_entry_locked(root->valuestring, project_id) : NULL;
        ok = entry && cJSON_AddItemToArray(motifs, entry);
        if (!ok) {
            cJSON_Delete(entry);
        }
    }
    cJSON_Delete(roots);
    cJSON_Delete(used);
    common_names_free(&names);
    if (!ok) {
        cJSON_Delete(answer);
        return workshop_fail(URSATZ_ERR_ALLOC, "out of memory");
    }
    *out = answer;
    return URSATZ_OK;
}

UrsatzStatus workshop_material_project_motifs(const char *project_id, cJSON **out) {
    *out = NULL;
    cJSON *project = NULL;
    UrsatzStatus result = workshop_material_project_get(project_id, &project);
    cJSON_Delete(project);
    if (result != URSATZ_OK) {
        return result;
    }
    LOCK();
    result = store_ready ? project_motifs_locked(project_id, out) : workshop_fail(URSATZ_ERR_INTERNAL, "material store failure");
    UNLOCK();
    return result;
}
