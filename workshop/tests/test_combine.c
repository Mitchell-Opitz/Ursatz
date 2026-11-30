#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <cJSON.h>

#include "composition/combine.h"
#include "composition/motifs.h"
#include "items/store.h"
#include "test_knowledge.h"
#include "ursatz_check.h"
#include "command_context_support.h"

/*
 * Combined motifs through the workshop functions (R-808, B2 of P72): the Knight and the Hornet in C minor 4/4 (the motives of the Composer's
 * join test), a motif in 3/4 and a rhythm. The preview, the save with its derived record and lineage, and every refusal.
 */

static char g_dir[512];

static const char *str(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsString(item) ? item->valuestring : "";
}

static const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

/* Saves an analyzed motif with the notes, the form and the meter, in the project; its id (malloc'd). */
static char *new_motif(const char *project_id, const char *name, const char *notes, const char *form, const char *meter) {
    char text[512];
    snprintf(text, sizeof(text),
             "{\"uses\":[],\"motif\":{\"role\":\"melodic\",\"form\":\"%s\",\"notes\":\"%s\",\"meter\":\"%s\",\"key\":\"C minor\","
             "\"pickup\":\"0\",\"features\":[],\"analysis\":null,\"derived\":null}}",
             form, notes, meter);
    cJSON *body = cJSON_Parse(text);
    char analysis_error[WORKSHOP_MOTIF_ANALYSIS_ERROR_SIZE];
    char refusal[512] = "";
    char refusal_path[128] = "";
    cJSON *item = NULL;
    char *id = NULL;
    if (workshop_motif_analyze_body(body, NULL, analysis_error, refusal, sizeof(refusal), refusal_path, sizeof(refusal_path)) ==
            WORKSHOP_MOTIF_ANALYSIS_DONE &&
        workshop_material_item_create_noted("motif", name, project_id, body, "Created", &item) == URSATZ_OK) {
        id = strdup(str(item, "id"));
    }
    cJSON_Delete(item);
    cJSON_Delete(body);
    return id;
}

/* params {parts: [first, second], name?} from the two part texts (JSON objects without item_id's value). */
static cJSON *params_of(const char *first_id, const char *first_extra, const char *second_id, const char *second_extra) {
    char text[512];
    snprintf(text, sizeof(text), "{\"parts\":[{\"item_id\":\"%s\"%s},{\"item_id\":\"%s\"%s}]}", first_id, first_extra, second_id, second_extra);
    return cJSON_Parse(text);
}

static bool refused_at(const cJSON *params, const char *path, const char *message_part, int http_status) {
    cJSON *document = NULL;
    int status = 0;
    UrsatzError error = {{0}, {0}};
    UrsatzStatus result = workshop_combine_preview(params, &document, &status, &error);
    bool ok = result != URSATZ_OK && document == NULL && status == http_status && strcmp(error.path, path) == 0 &&
              strstr(error.message, message_part) != NULL;
    if (!ok) {
        fprintf(stderr, "refusal: status %d http %d path \"%s\" message \"%s\"\n", (int)result, status, error.path, error.message);
    }
    cJSON_Delete(document);
    return ok;
}

/* How many motifs the project holds (the store keeps what an earlier run left in it, so the checks count from here). */
static int motif_count(const char *project_id) {
    cJSON *listed = NULL;
    int count = workshop_material_item_list(project_id, "motif", &listed) == URSATZ_OK ? cJSON_GetArraySize(listed) : -1;
    cJSON_Delete(listed);
    return count;
}

static void remove_store(void) {
    cJSON *projects = NULL;
    if (workshop_material_project_list(&projects) == URSATZ_OK) {
        const cJSON *project = NULL;
        cJSON_ArrayForEach(project, projects) {
            workshop_material_project_delete(str(project, "id"));
        }
        cJSON_Delete(projects);
    }
    workshop_material_service_shutdown();
    char path[540];
    snprintf(path, sizeof(path), "%s/projects", g_dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/items", g_dir);
    rmdir(path);
    rmdir(g_dir);
}

int main(void) {
    command_context_support_begin();
    test_knowledge();
    snprintf(g_dir, sizeof(g_dir), "%s/materials_%d", URSATZ_GUI_TEST_STORE_DIR, (int)getpid());
    check_quiet(workshop_material_service_init(), "init");
    cJSON *projects = NULL;
    check_quiet(workshop_material_project_list(&projects) == URSATZ_OK && cJSON_GetArraySize(projects) > 0, "a project exists");
    char project[64];
    snprintf(project, sizeof(project), "%s", str(cJSON_GetArrayItem(projects, 0), "id"));
    cJSON_Delete(projects);

    int before = motif_count(project);
    char *knight = new_motif(project, "Knight", "C4:e Eb4:e G4:e Eb4:e C4:q G4:q", "full", "4/4");
    char *hornet = new_motif(project, "Hornet", "G4:q Ab4:e G4:e F4:q Eb4:q D4:e Eb4:e F4:e D4:e Bb3:h", "full", "4/4");
    char *waltz = new_motif(project, "Waltz", "C4:q Eb4:q G4:q", "full", "3/4");
    char *rhythm = new_motif(project, "Rhythm", "x:q x:q x:h", "rhythm", "4/4");
    check(knight && hornet && waltz && rhythm, "the Knight, the Hornet, a motif in 3/4 and a rhythm are saved");
    if (!(knight && hornet && waltz && rhythm)) {
        free(knight);
        free(hornet);
        free(waltz);
        free(rhythm);
        remove_store();
        return test_finish("workshop_combine");
    }

    /* The preview of the Knight whole and the Hornet's notes 5 to 9: the body of a motif, nothing saved. */
    cJSON *params = params_of(knight, "", hornet, ",\"segment\":{\"first\":5,\"last\":9}");
    cJSON *document = NULL;
    int http_status = 0;
    UrsatzError error = {{0}, {0}};
    check(workshop_combine_preview(params, &document, &http_status, &error) == URSATZ_OK && http_status == 200, "the preview of two parts answers");
    const cJSON *body = member(document, "body");
    const cJSON *motif = member(body, "motif");
    check(strcmp(str(motif, "degrees"), "1:e 3:e 5:e 3:e 1:q 5:q 2:e 3:e 4:e 2:e 7,:h") == 0, "the joined degrees are the Knight and the Hornet's second bar");
    check(strcmp(str(motif, "role"), "melodic") == 0 && strcmp(str(motif, "form"), "full") == 0 && strcmp(str(motif, "meter"), "4/4") == 0,
          "the body is a full melodic motif in 4/4");
    check(cJSON_GetArraySize(member(motif, "features")) == 2 && member(member(motif, "analysis"), "analysis") != NULL, "it carries its features and analysis");
    const cJSON *derived = member(motif, "derived");
    const cJSON *sources = member(derived, "sources");
    check(strcmp(str(derived, "source_item"), knight) == 0 && cJSON_GetArraySize(sources) == 2 && cJSON_IsTrue(member(derived, "standalone")) &&
              strcmp(str(derived, "kind"), "variant") == 0 && strcmp(str(cJSON_GetArrayItem(sources, 1), "item_id"), hornet) == 0,
          "the derived record names both sources and is standalone");
    check(strcmp(str(cJSON_GetArrayItem(member(derived, "operations"), 0), "op"), "join") == 0 &&
              strstr(str(document, "derivation"), "all of part 1 then notes 5 to 9 of part 2") != NULL,
          "the record's operation is the join and the preview says how");
    check(motif_count(project) == before + 4, "a preview saves nothing");
    cJSON_Delete(document);

    /* The same join by label gives the same notes. */
    cJSON *by_label = params_of(knight, "", hornet, ",\"segment\":\"b\"");
    check(workshop_combine_preview(by_label, &document, &http_status, &error) == URSATZ_OK &&
              strcmp(str(member(member(document, "body"), "motif"), "degrees"), "1:e 3:e 5:e 3:e 1:q 5:q 2:e 3:e 4:e 2:e 7,:h") == 0,
          "a label names the same segment");
    cJSON_Delete(document);
    cJSON_Delete(by_label);

    /* The save: a motif of its own (not a variant), whose envelope's lineage is derived_from the Knight and combined_with the Hornet. */
    cJSON_AddStringToObject(params, "name", "Knight vs Hornet");
    cJSON *item = NULL;
    check(workshop_combine_save(params, &item, &error) == URSATZ_OK && item != NULL, "the join is saved");
    char *joined = item ? strdup(str(item, "id")) : NULL;
    cJSON_Delete(item);
    cJSON *meta = NULL;
    cJSON *saved = NULL;
    check(joined && workshop_material_item_get(joined, &meta, &saved) == URSATZ_OK, "the saved motif is read");
    check(strcmp(str(meta, "name"), "Knight vs Hornet") == 0 && strcmp(str(meta, "type"), "motif") == 0 &&
              !workshop_material_item_is_variant(saved),
          "it is a motif of its own, not a variant");
    const cJSON *lineage = member(cJSON_GetArrayItem(member(meta, "versions"), 0), "lineage");
    check(strcmp(str(member(lineage, "derived_from"), "item_id"), knight) == 0 && cJSON_GetArraySize(member(lineage, "combined_with")) == 1 &&
              strcmp(str(cJSON_GetArrayItem(member(lineage, "combined_with"), 0), "item_id"), hornet) == 0,
          "its lineage is derived_from the Knight and combined_with the Hornet");
    cJSON *listed = NULL;
    bool found = false;
    check_quiet(workshop_material_item_list(project, "motif", &listed) == URSATZ_OK, "the motifs are listed");
    const cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, listed) {
        found = found || strcmp(str(entry, "id"), joined ? joined : "") == 0;
    }
    check(motif_count(project) == before + 5 && found, "item.list lists it");
    cJSON_Delete(listed);
    cJSON_Delete(meta);
    cJSON_Delete(saved);

    /* The refusals. */
    cJSON *one = cJSON_Parse("{\"parts\":[{\"item_id\":\"x\"}]}");
    check(refused_at(one, "/params/parts", "2 to 4 parts", 400), "one part is refused");
    cJSON_Delete(one);
    cJSON *waltz_params = params_of(knight, "", waltz, "");
    check(refused_at(waltz_params, "/params/parts/1", "full melodic motif in 4/4", 400), "a part in 3/4 is refused at its path");
    cJSON_Delete(waltz_params);
    cJSON *rhythm_params = params_of(knight, "", rhythm, "");
    check(refused_at(rhythm_params, "/params/parts/1", "", 400), "a rhythm is refused at its path");
    cJSON_Delete(rhythm_params);
    cJSON *label_params = params_of(knight, "", hornet, ",\"segment\":\"z\"");
    check(refused_at(label_params, "/params/parts/1/segment", "no segment 'z'", 400), "an unknown label is refused at the Composer's path under /params");
    cJSON_Delete(label_params);
    cJSON *gone_params = params_of(knight, "", "mot-missing", "");
    check(refused_at(gone_params, "/params/parts/1", "not found", 404), "a motif that is not there is refused");
    cJSON_Delete(gone_params);
    cJSON *nameless = params_of(knight, "", hornet, "");
    check(workshop_combine_save(nameless, &item, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/name") == 0 && item == NULL,
          "a save with no name is refused");
    cJSON_Delete(nameless);
    check(motif_count(project) == before + 5, "no refusal saved a motif");

    cJSON_Delete(params);
    free(joined);
    free(knight);
    free(hornet);
    free(waltz);
    free(rhythm);
    remove_store();
    return test_finish("workshop_combine");
}
