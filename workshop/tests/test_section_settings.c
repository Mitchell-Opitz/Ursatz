#include "api_harness.h"

#include <ursatz_test.h>

#include <common/files.h>
#include <common/json.h>

/*
 * The section settings scope (R-802): settings set in section:<item>/<section> reach that section's `preferences` in a piece's request.json and in no
 * other section; a key outside the melody and development groups is refused; a piece with no section scope has no preferences at all; settings.resolve with
 * a section_id names the scope as the source of its values; settings.list names the scope file; the version's settings.json says which sections had one.
 */

static char g_project[96];

static const char *const kPieceBody =
    "{\"uses\":[],\"request\":{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"game-loop\",\"key\":\"D\","
    "\"material\":\"natural minor\",\"meter\":\"4/4\",\"motive\":null,\"seed\":1,\"sections\":["
    "{\"id\":\"intro\",\"part\":\"intro\",\"beats\":8,\"fill\":{\"kind\":\"empty\"}},"
    "{\"id\":\"a\",\"part\":\"body\",\"beats\":16,\"fill\":{\"kind\":\"progression\",\"numerals\":\"i iv V i\",\"cells\":2}},"
    "{\"id\":\"t\",\"part\":\"turnaround\",\"beats\":8,\"fill\":{\"kind\":\"empty\"}}]}}";

static bool make_piece(const char *name, char *out, size_t size) {
    char params[3000];
    snprintf(params, sizeof(params), "{\"type\":\"piece\",\"name\":\"%s\",\"project_id\":\"%s\",\"body\":%s}", name, g_project, kPieceBody);
    WorkshopReply reply;
    UrsatzError error;
    bool ok = command("item.create", NULL, params, -1, &reply, &error) == URSATZ_OK;
    if (ok) {
        snprintf(out, size, "%s", str(member(reply.json, "item"), "id"));
    } else {
        fprintf(stderr, "item.create %s: %s\n", name, error.message);
    }
    workshop_reply_destroy(&reply);
    return ok;
}

static int current_version(const char *id) {
    WorkshopReply reply;
    UrsatzError error;
    char params[96];
    snprintf(params, sizeof(params), "{\"id\":\"%s\"}", id);
    int version = query("item.get", params, &reply, &error) == URSATZ_OK ? (int)num(member(reply.json, "item"), "current_version") : -1;
    workshop_reply_destroy(&reply);
    return version;
}

/* Composes the piece at its current version; the version it made, 0 when it failed. */
static int compose(const char *item) {
    int base = current_version(item);
    WorkshopReply reply;
    UrsatzError error;
    UrsatzStatus status = command("item.compose", item, "{\"seed\":1}", base, &reply, &error);
    cJSON *job = status == URSATZ_OK ? finish_job(&reply) : NULL;
    bool ok = status == URSATZ_OK && job && strcmp(str(job, "state"), "done") == 0;
    if (!ok) {
        { char *dump = job ? cJSON_PrintUnformatted(job) : NULL; fprintf(stderr, "item.compose: %d %s %s\n", (int)status, error.message, dump ? dump : ""); free(dump); }
    }
    cJSON_Delete(job);
    workshop_reply_destroy(&reply);
    return ok ? current_version(item) : 0;
}

static cJSON *version_json(const char *item, int version, const char *name) {
    char path[400];
    char *text = NULL;
    if (!workshop_layout_version_file(g_project, item, version, name, path, sizeof path) || common_file_read(path, &text, NULL, NULL) != URSATZ_OK) {
        return NULL;
    }
    cJSON *json = cJSON_Parse(text);
    free(text);
    return json;
}

static const cJSON *section_of(const cJSON *request, const char *id) {
    const cJSON *section;
    cJSON_ArrayForEach(section, member(request, "sections")) {
        if (strcmp(str(section, "id"), id) == 0) {
            return section;
        }
    }
    return NULL;
}

static bool set(const char *scope, const char *key, const char *value, UrsatzError *error) {
    char params[400];
    WorkshopReply reply;
    snprintf(params, sizeof params, "{\"scope\":\"%s\",\"key\":\"%s\",\"value\":%s}", scope, key, value);
    bool ok = command("settings.set", NULL, params, -1, &reply, error) == URSATZ_OK;
    workshop_reply_destroy(&reply);
    return ok;
}

int main(void) {
    if (!harness_open(19000)) {
        return 1;
    }
    WorkshopReply reply;
    UrsatzError error;
    bool ready = command("project.create", NULL, "{\"name\":\"Sections\"}", -1, &reply, &error) == URSATZ_OK;
    if (ready) {
        snprintf(g_project, sizeof(g_project), "%s", str(member(reply.json, "project"), "id"));
    }
    workshop_reply_destroy(&reply);
    char plain[96];
    char scoped[96];
    ready = ready && make_piece("Plain", plain, sizeof plain) && make_piece("Scoped", scoped, sizeof scoped);
    check(ready, "a project and two pieces are made");
    if (!ready) {
        harness_close();
        return test_finish("workshop_section_settings");
    }

    /* with no section scope the request is as it was: no preferences anywhere and no settings.json */
    int v_plain = compose(plain);
    check(v_plain == 2, "a piece composes with no settings");
    cJSON *plain_request = v_plain > 0 ? version_json(plain, v_plain, "request.json") : NULL;
    check(plain_request && member(plain_request, "preferences") == NULL && member(section_of(plain_request, "a"), "preferences") == NULL,
          "and its request has no preferences");
    cJSON *none = v_plain > 0 ? version_json(plain, v_plain, "settings.json") : NULL;
    check(none == NULL, "and no settings.json");
    cJSON_Delete(none);

    /* a section scope: melody.waive on a */
    char scope_a[160];
    char scope_t[160];
    snprintf(scope_a, sizeof scope_a, "section:%s/a", scoped);
    snprintf(scope_t, sizeof scope_t, "section:%s/t", scoped);
    check(set(scope_a, "melody.waive", "[\"parallel-fifths\"]", &error), "settings.set takes a section scope");
    check(!set(scope_a, "texture.waive", "[\"parallel-fifths\"]", &error) && strcmp(error.path, "/params/key") == 0 &&
              strstr(error.message, "a section scope takes melody and development settings") != NULL,
          "a texture key is refused at /params/key");
    check(!set(scope_a, "harmony.mixture.share", "\"1/2\"", &error) && strcmp(error.path, "/params/key") == 0, "and a harmony key");
    char overrides[400];
    snprintf(overrides, sizeof overrides, "{\"scope\":\"%s\",\"rule\":\"voicing-parallel-fifths\",\"action\":\"waive\"}", scope_a);
    check(command("settings.override", NULL, overrides, -1, &reply, &error) != URSATZ_OK && strcmp(error.path, "/params/rule") == 0,
          "a texture rule override is refused at /params/rule");
    workshop_reply_destroy(&reply);
    char off[400];
    snprintf(off, sizeof off, "{\"scope\":\"%s\",\"off\":[\"taste\"]}", scope_a);
    check(command("settings.switch", NULL, off, -1, &reply, &error) != URSATZ_OK, "a section scope has no switches");
    workshop_reply_destroy(&reply);
    check(!set("section:no-such-item/a", "melody.keep", "3", &error) && error.message[0], "a section of an item that is not there is refused");
    check(!set("section:abcdefghijklmnopq/a", "melody.keep", "3", &error), "and a section id of 16 characters is no id");

    int v_scoped = compose(scoped);
    check(v_scoped == 2, "the piece with a section scope composes");
    cJSON *request = v_scoped > 0 ? version_json(scoped, v_scoped, "request.json") : NULL;
    const cJSON *own = member(section_of(request, "a"), "preferences");
    const cJSON *waive = member(member(own, "melody"), "waive");
    check(cJSON_IsArray(waive) && cJSON_GetArraySize(waive) == 1 && strcmp(cJSON_GetArrayItem(waive, 0)->valuestring, "parallel-fifths") == 0,
          "request.json gives section a its melody.waive");
    check(member(section_of(request, "intro"), "preferences") == NULL && member(section_of(request, "t"), "preferences") == NULL,
          "and no other section any preferences");
    check(member(request, "preferences") == NULL, "nor the piece");
    if (request && plain_request) {
        cJSON_DeleteItemFromObjectCaseSensitive((cJSON *)section_of(request, "a"), "preferences");
        check(cJSON_Compare(request, plain_request, true), "without it the request is the one of the piece with no scope");
    }
    cJSON_Delete(request);
    cJSON_Delete(plain_request);

    cJSON *snapshot = v_scoped > 0 ? version_json(scoped, v_scoped, "settings.json") : NULL;
    const cJSON *sections = member(snapshot, "sections");
    check(sections && member(member(sections, "a"), "values") && member(member(member(sections, "a"), "sources"), "melody.waive") &&
              strcmp(str(member(member(sections, "a"), "sources"), "melody.waive"), scope_a) == 0 && member(sections, "t") == NULL,
          "settings.json says which sections had a scope and where each value came from");
    cJSON_Delete(snapshot);

    /* settings.resolve names the scope as the source */
    char params[300];
    snprintf(params, sizeof params, "{\"item_id\":\"%s\",\"section_id\":\"a\"}", scoped);
    bool named = false;
    if (query("settings.resolve", params, &reply, &error) == URSATZ_OK) {
        const cJSON *row;
        cJSON_ArrayForEach(row, member(reply.json, "values")) {
            named = named || (strcmp(str(row, "key"), "melody.waive") == 0 && strcmp(str(row, "from"), scope_a) == 0);
        }
    }
    check(named, "settings.resolve with a section_id names the section scope as the source");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof params, "{\"item_id\":\"%s\",\"section_id\":\"t\"}", scoped);
    bool absent = query("settings.resolve", params, &reply, &error) == URSATZ_OK && member(reply.json, "values") && cJSON_GetArraySize(member(reply.json, "values")) == 0;
    check(absent, "and a section with no scope has none of its values");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof params, "{\"section_id\":\"a\"}");
    check(query("settings.resolve", params, &reply, &error) != URSATZ_OK && strcmp(error.path, "/params/section_id") == 0, "a section_id without an item_id is refused");
    workshop_reply_destroy(&reply);

    /* the scope and the list */
    snprintf(params, sizeof params, "{\"scope\":\"%s\"}", scope_a);
    check(query("settings.scope", params, &reply, &error) == URSATZ_OK && strcmp(str(reply.json, "scope"), scope_a) == 0, "settings.scope reads the section scope back");
    workshop_reply_destroy(&reply);
    bool listed = false;
    if (query("settings.list", NULL, &reply, &error) == URSATZ_OK) {
        const cJSON *entry;
        char want[160];
        snprintf(want, sizeof want, "%s/a", scoped);
        cJSON_ArrayForEach(entry, member(reply.json, "sections")) {
            listed = listed || (cJSON_IsString(entry) && strcmp(entry->valuestring, want) == 0);
        }
    }
    check(listed, "settings.list names the section scope file");
    workshop_reply_destroy(&reply);
    (void)scope_t;

    harness_close();
    return test_finish("workshop_section_settings");
}
