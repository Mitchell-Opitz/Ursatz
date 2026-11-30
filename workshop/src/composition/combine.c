#include "composition/combine.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/http_status.h"
#include "base/last_error.h"
#include "base/params.h"
#include "composition/composer_tool.h"
#include "composition/motifs.h"
#include "items/store.h"
#include <common/json.h>
#include <ursatz_composer/composer_api.h>

/* Combined motifs (R-808): the preview and the save of a motif joined from the segments of two to four motifs. */

#define PARTS_MAX 4

typedef struct {
    const cJSON *spec;   /* the part as the request gave it */
    char id[128];
    int version;
    cJSON *body;         /* the version body, owned */
    const cJSON *motif;  /* its motif member */
    cJSON *meta;         /* item.json, kept for the first part only */
} Part;

static void parts_free(Part *parts, size_t count) {
    for (size_t i = 0; i < count; i++) {
        cJSON_Delete(parts[i].body);
        cJSON_Delete(parts[i].meta);
    }
}

static UrsatzStatus fail_part(UrsatzError *error, UrsatzStatus status, size_t index, const char *tail, const char *format, ...) {
    char message[256];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    char path[96];
    snprintf(path, sizeof path, "/params/parts/%zu%s", index, tail);
    return ursatz_error_set(error, status, path, "%s", message);
}

static UrsatzStatus store_failure(UrsatzStatus status, UrsatzError *error) {
    const UrsatzError *last = workshop_last_error();
    ursatz_error_set(error, status, NULL, "%s", last->message[0] != '\0' ? last->message : "material store failure");
    return status;
}

/* Reads one part's item and version into *part. */
static UrsatzStatus read_part(const cJSON *spec, size_t index, Part *part, UrsatzError *error) {
    memset(part, 0, sizeof *part);
    part->spec = spec;
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(spec, "item_id");
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(spec, "version");
    if (!cJSON_IsObject(spec) || !cJSON_IsString(id) || strlen(id->valuestring) >= sizeof part->id) {
        return fail_part(error, URSATZ_ERR_REQUEST, index, "", "a part is {item_id, version, segment, transpose}");
    }
    if (version && !cJSON_IsNull(version) &&
        (!cJSON_IsNumber(version) || version->valuedouble < 1 || version->valuedouble != (int)version->valuedouble)) {
        return fail_part(error, URSATZ_ERR_REQUEST, index, "/version", "version is a whole number from 1");
    }
    snprintf(part->id, sizeof part->id, "%s", id->valuestring);
    UrsatzStatus status;
    if (cJSON_IsNumber(version)) {
        part->version = version->valueint;
        status = workshop_material_item_get_version(part->id, part->version, &part->body);
        if (status == URSATZ_OK && index == 0) {
            status = workshop_material_item_get(part->id, &part->meta, NULL);
        }
    } else {
        status = workshop_material_item_get(part->id, &part->meta, &part->body);
        const cJSON *current = cJSON_GetObjectItemCaseSensitive(part->meta, "current_version");
        part->version = cJSON_IsNumber(current) ? current->valueint : 0;
        if (index != 0) {
            cJSON_Delete(part->meta);
            part->meta = NULL;
        }
    }
    if (status != URSATZ_OK) {
        return fail_part(error, status == URSATZ_ERR_NOT_FOUND ? URSATZ_ERR_NOT_FOUND : status, index, "",
                         "the motif %s or its version was not found", part->id);
    }
    part->motif = cJSON_GetObjectItemCaseSensitive(part->body, "motif");
    const cJSON *degrees = cJSON_GetObjectItemCaseSensitive(part->motif, "degrees");
    if (!cJSON_IsObject(part->motif) || !cJSON_IsString(degrees) || degrees->valuestring[0] == '\0') {
        return fail_part(error, URSATZ_ERR_REQUEST, index, "", "%s v%d is not an analyzed motif", part->id, part->version);
    }
    return URSATZ_OK;
}

/* The Composer's request of the parts, and the first part's meter and key for the checks. NULL on allocation failure. */
static cJSON *composer_request(const Part *parts, size_t count, const char *meter, const char *key) {
    cJSON *request = cJSON_CreateObject();
    cJSON *list = cJSON_CreateArray();
    bool ok = request && list && cJSON_AddStringToObject(request, "meter", meter) &&
              (!key || key[0] == '\0' || cJSON_AddStringToObject(request, "key", key));
    for (size_t i = 0; ok && i < count; i++) {
        const cJSON *motif = parts[i].motif;
        bool bad = false;
        cJSON *part = workshop_motif_motive_request("degrees", NULL, workshop_param_string(motif, "degrees", &bad), NULL, NULL, NULL);
        const cJSON *segment = cJSON_GetObjectItemCaseSensitive(parts[i].spec, "segment");
        const cJSON *transpose = cJSON_GetObjectItemCaseSensitive(parts[i].spec, "transpose");
        ok = part && !bad && workshop_motif_add_extras(part, workshop_motif_harmony(motif), cJSON_GetObjectItemCaseSensitive(motif, "features"), NULL) &&
             common_json_add_string_if(part, "pickup", workshop_param_string(motif, "pickup", &bad)) &&
             (!segment || cJSON_IsNull(segment) || cJSON_AddItemToObject(part, "segment", cJSON_Duplicate(segment, 1))) &&
             (!transpose || cJSON_IsNull(transpose) || cJSON_AddItemToObject(part, "transpose", cJSON_Duplicate(transpose, 1)));
        if (ok) {
            cJSON_AddItemToArray(list, part);
        } else {
            cJSON_Delete(part);
        }
    }
    if (!ok || !cJSON_AddItemToObject(request, "parts", list)) {
        cJSON_Delete(list);
        cJSON_Delete(request);
        return NULL;
    }
    return request;
}

/* The part as the derived record names it: item_id, version, segment (a label, {first, last} or null), transpose. */
static cJSON *source_entry(const Part *part) {
    const cJSON *segment = cJSON_GetObjectItemCaseSensitive(part->spec, "segment");
    const cJSON *transpose = cJSON_GetObjectItemCaseSensitive(part->spec, "transpose");
    cJSON *entry = cJSON_CreateObject();
    cJSON *shown = cJSON_IsString(segment) || cJSON_IsObject(segment) ? cJSON_Duplicate(segment, 1) : cJSON_CreateNull();
    if (!entry || !shown || !cJSON_AddStringToObject(entry, "item_id", part->id) ||
        !cJSON_AddNumberToObject(entry, "version", part->version) || !cJSON_AddItemToObject(entry, "segment", shown) ||
        !cJSON_AddNumberToObject(entry, "transpose", cJSON_IsNumber(transpose) ? transpose->valuedouble : 0)) {
        cJSON_Delete(entry);
        if (shown && !entry) {
            cJSON_Delete(shown);
        }
        return NULL;
    }
    return entry;
}

static cJSON *strings_array(const char *const *names, size_t count) {
    cJSON *array = cJSON_CreateArray();
    for (size_t i = 0; array && i < count; i++) {
        cJSON_AddItemToArray(array, cJSON_CreateString(names[i]));
    }
    return array;
}

static bool part_has_harmony(const Part *part) {
    const char *harmony = workshop_motif_harmony(part->motif);
    return harmony && harmony[0] != '\0';
}

/* The derived record of the join. */
static cJSON *derived_record(const Part *parts, size_t count) {
    cJSON *derived = cJSON_CreateObject();
    cJSON *sources = cJSON_CreateArray();
    cJSON *joined = cJSON_CreateArray();
    cJSON *operations = cJSON_CreateArray();
    bool harmony = false;
    bool ok = derived && sources && joined && operations;
    for (size_t i = 0; ok && i < count; i++) {
        cJSON *source = source_entry(&parts[i]);
        cJSON *again = source ? cJSON_Duplicate(source, 1) : NULL;
        ok = source && again;
        if (ok) {
            cJSON_AddItemToArray(sources, source);
            cJSON_AddItemToArray(joined, again);
        } else {
            cJSON_Delete(source);
            cJSON_Delete(again);
        }
        harmony = harmony || part_has_harmony(&parts[i]);
    }
    cJSON *step = ok ? cJSON_CreateObject() : NULL;
    cJSON *params = step ? cJSON_CreateObject() : NULL;
    ok = ok && step && params && cJSON_AddItemToObject(params, "parts", joined);
    if (ok) {
        joined = NULL;
        ok = cJSON_AddStringToObject(step, "op", "join") && cJSON_AddItemToObject(step, "params", params);
        params = ok ? NULL : params;
    }
    if (ok) {
        cJSON_AddItemToArray(operations, step);
        step = NULL;
    }
    static const char *const changed_plain[] = {"rhythm", "intervals", "contour"};
    static const char *const changed_harmony[] = {"rhythm", "intervals", "contour", "harmony"};
    static const char *const functions[] = {"beginning"};
    ok = ok && cJSON_AddStringToObject(derived, "source_item", parts[0].id) &&
         cJSON_AddNumberToObject(derived, "source_version", parts[0].version) &&
         cJSON_AddItemToObject(derived, "operations", operations);
    if (ok) {
        operations = NULL;
    }
    ok = ok && cJSON_AddNullToObject(derived, "seed") && cJSON_AddStringToObject(derived, "kind", "variant") &&
         cJSON_AddItemToObject(derived, "kept", cJSON_CreateArray()) &&
         cJSON_AddItemToObject(derived, "changed", harmony ? strings_array(changed_harmony, 4) : strings_array(changed_plain, 3)) &&
         cJSON_AddItemToObject(derived, "functions", strings_array(functions, 1)) &&
         cJSON_AddStringToObject(derived, "flag", "unflagged") && cJSON_AddBoolToObject(derived, "standalone", 1);
    if (ok) {
        ok = cJSON_AddItemToObject(derived, "sources", sources);
        sources = ok ? NULL : sources;
    }
    cJSON_Delete(sources);
    cJSON_Delete(joined);
    cJSON_Delete(operations);
    cJSON_Delete(step);
    cJSON_Delete(params);
    if (!ok) {
        cJSON_Delete(derived);
        return NULL;
    }
    return derived;
}

/* The version body of the joined motif from the Composer's document (the response of the combine entry). */
static cJSON *joined_body(const Part *parts, size_t count, const cJSON *document, const cJSON *meter) {
    const cJSON *motive = cJSON_GetObjectItemCaseSensitive(document, "motive");
    const cJSON *analysis = cJSON_GetObjectItemCaseSensitive(motive, "analysis");
    const char *notes = common_json_string(analysis, "notes_text");
    const char *degrees = common_json_string(analysis, "degrees_text");
    const char *pickup = common_json_string(analysis, "pickup");
    const cJSON *base = cJSON_GetObjectItemCaseSensitive(analysis, "base_harmony");
    const cJSON *given = cJSON_GetObjectItemCaseSensitive(base, "given");
    const char *harmony = cJSON_IsTrue(given) ? common_json_string(base, "text") : "";
    const cJSON *material = cJSON_GetObjectItemCaseSensitive(parts[0].motif, "material");
    if (notes[0] == '\0' || degrees[0] == '\0' || !cJSON_IsString(meter)) {
        return NULL;
    }
    cJSON *body = cJSON_CreateObject();
    cJSON *new_motif = cJSON_CreateObject();
    cJSON *features = cJSON_CreateArray();
    const cJSON *feature = NULL;
    cJSON_ArrayForEach(feature, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(motive, "motive"), "features")) {
        cJSON *entry = cJSON_CreateObject();
        if (entry && features && cJSON_AddStringToObject(entry, "label", common_json_string(feature, "label")) &&
            cJSON_AddNumberToObject(entry, "first", cJSON_GetObjectItemCaseSensitive(feature, "first")->valuedouble) &&
            cJSON_AddNumberToObject(entry, "last", cJSON_GetObjectItemCaseSensitive(feature, "last")->valuedouble)) {
            cJSON_AddItemToArray(features, entry);
        } else {
            cJSON_Delete(entry);
        }
    }
    cJSON *derived = derived_record(parts, count);
    cJSON *analysis_copy = cJSON_Duplicate(motive, 1);
    bool ok = body && new_motif && features && derived && analysis_copy && cJSON_AddArrayToObject(body, "uses") &&
              cJSON_AddStringToObject(new_motif, "role", "melodic") && cJSON_AddStringToObject(new_motif, "form", "full") &&
              cJSON_AddStringToObject(new_motif, "notes", notes) && cJSON_AddStringToObject(new_motif, "meter", meter->valuestring) &&
              (cJSON_IsString(material) ? cJSON_AddStringToObject(new_motif, "material", material->valuestring) != NULL
                                        : cJSON_AddNullToObject(new_motif, "material") != NULL) &&
              cJSON_AddStringToObject(new_motif, "pickup", pickup[0] != '\0' ? pickup : "0") &&
              (harmony[0] != '\0' ? cJSON_AddStringToObject(new_motif, "harmony", harmony) != NULL
                                  : cJSON_AddNullToObject(new_motif, "harmony") != NULL) &&
              cJSON_AddItemToObject(new_motif, "features", features);
    if (ok) {
        features = NULL;
        ok = cJSON_AddItemToObject(new_motif, "analysis", analysis_copy);
        analysis_copy = ok ? NULL : analysis_copy;
    }
    ok = ok && cJSON_AddStringToObject(new_motif, "degrees", degrees);
    if (ok) {
        ok = cJSON_AddItemToObject(new_motif, "derived", derived);
        derived = ok ? NULL : derived;
    }
    if (ok) {
        ok = cJSON_AddItemToObject(body, "motif", new_motif);
        new_motif = ok ? NULL : new_motif;
    }
    cJSON_Delete(features);
    cJSON_Delete(derived);
    cJSON_Delete(analysis_copy);
    cJSON_Delete(new_motif);
    if (!ok) {
        cJSON_Delete(body);
        return NULL;
    }
    return body;
}

/* The Composer's refusal as an error under /params: its path points into the combine request, whose parts are the params' parts. */
static void compose_failure(const ComposerResponse *response, UrsatzError *error) {
    char path[192] = "";
    if (response->error.path[0] == '/') {
        snprintf(path, sizeof path, "/params%s", response->error.path);
    }
    ursatz_error_set(error, URSATZ_ERR_REQUEST, path, "%s", response->error.message);
}

/*
 * The join as a version body and its derivation text. *project_id is the first part's project (a copy, "" when none). The parts are read
 * from the store; the checks and the Composer's refusals answer at /params/parts/<i>.
 */
static UrsatzStatus build(const cJSON *params, cJSON **body_out, char *derivation, size_t derivation_size, char *project_id,
                          size_t project_size, int *http_status, UrsatzError *error) {
    *body_out = NULL;
    *http_status = 400;
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(params, "parts");
    int count = cJSON_IsArray(list) ? cJSON_GetArraySize(list) : 0;
    if (count < 2 || count > PARTS_MAX) {
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/params/parts", "a join takes 2 to %d parts", PARTS_MAX);
    }
    Part parts[PARTS_MAX];
    size_t read = 0;
    UrsatzStatus status = URSATZ_OK;
    for (; status == URSATZ_OK && read < (size_t)count; read++) {
        status = read_part(cJSON_GetArrayItem(list, (int)read), read, &parts[read], error);
        if (status != URSATZ_OK) {
            /* A part that failed to read may hold a body: free it with the others. */
            read++;
            break;
        }
    }
    if (status != URSATZ_OK) {
        parts_free(parts, read);
        *http_status = workshop_http_status(status, NULL);
        return status;
    }
    /* Every part: a full melodic motif in the first part's meter and key. */
    bool bad = false;
    const char *meter = workshop_param_string(parts[0].motif, "meter", &bad);
    char first_key[64];
    const char *key = workshop_motif_key_text(parts[0].motif, first_key, sizeof first_key);
    for (size_t i = 0; !bad && meter && i < (size_t)count; i++) {
        const char *form = workshop_param_string(parts[i].motif, "form", &bad);
        const char *role = workshop_param_string(parts[i].motif, "role", &bad);
        const char *part_meter = workshop_param_string(parts[i].motif, "meter", &bad);
        char part_key_text[64];
        const char *part_key = workshop_motif_key_text(parts[i].motif, part_key_text, sizeof part_key_text);
        if (bad || !form || strcmp(form, "full") != 0 || (role && strcmp(role, "melodic") != 0) || !part_meter ||
            strcmp(part_meter, meter) != 0 || (key ? !part_key || strcmp(key, part_key) != 0 : part_key != NULL)) {
            status = fail_part(error, URSATZ_ERR_REQUEST, i, "", "every part needs a full melodic motif in %s%s%s", meter,
                               key && key[0] != '\0' ? " in the key " : "", key && key[0] != '\0' ? key : "");
            parts_free(parts, (size_t)count);
            return status;
        }
    }
    if (bad || !meter) {
        parts_free(parts, (size_t)count);
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/params/parts/0", "the first motif has no meter");
    }
    cJSON *request = composer_request(parts, (size_t)count, meter, key);
    if (!request) {
        parts_free(parts, (size_t)count);
        *http_status = 500;
        return ursatz_error_set(error, URSATZ_ERR_ALLOC, NULL, "out of memory");
    }
    ComposerResponse response;
    status = workshop_composer_tool("combine", request, NULL, NULL, 0, &response, error);
    cJSON_Delete(request);
    if (status != URSATZ_OK) {
        compose_failure(&response, error);
        composer_response_destroy(&response);
        parts_free(parts, (size_t)count);
        *http_status = workshop_http_status(status, NULL);
        return status;
    }
    cJSON *document = response.json ? cJSON_Parse(response.json) : NULL;
    composer_response_destroy(&response);
    cJSON *body = document ? joined_body(parts, (size_t)count, document, cJSON_GetObjectItemCaseSensitive(
                                                                              cJSON_GetObjectItemCaseSensitive(parts[0].body, "motif"), "meter"))
                           : NULL;
    const char *project = common_json_string(parts[0].meta, "project_id");
    snprintf(project_id, project_size, "%s", project);
    snprintf(derivation, derivation_size, "%s", common_json_string(document, "derivation"));
    cJSON_Delete(document);
    parts_free(parts, (size_t)count);
    if (!body) {
        *http_status = 500;
        return ursatz_error_set(error, URSATZ_ERR_INTERNAL, NULL, "the Composer's join could not be read");
    }
    *body_out = body;
    *http_status = 200;
    return URSATZ_OK;
}

UrsatzStatus workshop_combine_preview(const cJSON *params, cJSON **document, int *http_status, UrsatzError *error) {
    *document = NULL;
    cJSON *body = NULL;
    char derivation[501];
    char project_id[128];
    UrsatzStatus status = build(params, &body, derivation, sizeof derivation, project_id, sizeof project_id, http_status, error);
    if (status != URSATZ_OK) {
        return status;
    }
    cJSON *answer = cJSON_CreateObject();
    if (!answer || !cJSON_AddItemToObject(answer, "body", body) || !cJSON_AddStringToObject(answer, "derivation", derivation)) {
        cJSON_Delete(answer);
        if (answer && !cJSON_GetObjectItemCaseSensitive(answer, "body")) {
            cJSON_Delete(body);
        }
        *http_status = 500;
        return ursatz_error_set(error, URSATZ_ERR_ALLOC, NULL, "out of memory");
    }
    *document = answer;
    return URSATZ_OK;
}

/* Code points of a UTF-8 text. */
static size_t text_length(const char *text) {
    size_t length = 0;
    for (; *text; text++) {
        length += ((unsigned char)*text & 0xC0) != 0x80;
    }
    return length;
}

UrsatzStatus workshop_combine_save(const cJSON *params, cJSON **item_out, UrsatzError *error) {
    *item_out = NULL;
    bool bad = false;
    const char *name = workshop_param_string(params, "name", &bad);
    const char *project = workshop_param_string(params, "project_id", &bad);
    const char *note = workshop_param_string(params, "note", &bad);
    if (bad || !name || name[0] == '\0' || text_length(name) > 200) {
        return ursatz_error_set(error, URSATZ_ERR_REQUEST, "/params/name", "name is required, 1 to 200 characters; project_id and note are strings");
    }
    cJSON *body = NULL;
    char derivation[501];
    char first_project[128];
    int http_status = 0;
    UrsatzStatus status = build(params, &body, derivation, sizeof derivation, first_project, sizeof first_project, &http_status, error);
    if (status != URSATZ_OK) {
        return status;
    }
    char text[501];
    snprintf(text, sizeof text, "%s", note && note[0] != '\0' ? note : derivation);
    cJSON *item = NULL;
    status = workshop_material_item_create_noted("motif", name, project ? project : first_project, body, text, &item);
    cJSON_Delete(body);
    if (status != URSATZ_OK) {
        return store_failure(status, error);
    }
    *item_out = item;
    return URSATZ_OK;
}
