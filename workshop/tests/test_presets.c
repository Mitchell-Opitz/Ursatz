/* Her transformation presets (R-809, R-810): a preset entry kept by knowledge.add and listed by knowledge.presets, a bad content refused where the Composer's
 * path points, item.apply-preset on a motif and on a theme (the theme body, the lineage, the uses) and a compose of the new theme, which the Composer reads
 * the preset for from the workshop's snapshot. Runs in its own working directory. */

#include "api_harness.h"

#include <ursatz_test.h>

static const char *kMotifBody =
    "{\"uses\":[],\"motif\":{\"role\":\"melodic\",\"form\":\"full\",\"notes\":\"C4:e Eb4:e G4:e Eb4:e C4:q G4:q\","
    "\"meter\":\"4/4\",\"key\":\"C minor\",\"pickup\":\"0\",\"features\":[],\"analysis\":null,\"derived\":null}}";

#define BOSS_CONTENT                                                                                                                      \
    "{\"mode\":\"phrygian\",\"tempo\":168,\"operations\":[],\"preferences\":{\"blueprint\":{\"chords\":{\"sus4\":6,\"add9\":0,\"maj7\":0}}},"      \
    "\"accompaniment\":{\"pattern\":\"michelle.pattern.octave-pulse\"}}"

static char g_project[64], g_motif[64], g_theme[64], g_again[64];

static void entry_text(char *out, size_t size, const char *id, const char *subtype, const char *content) {
    snprintf(out, size,
             "{\"entry\":{\"id\":\"%s\",\"kind\":\"preset\",\"subtype\":\"%s\",\"name\":\"boss\",\"content\":%s,\"citations\":[],\"status\":\"reference\",\"version\":1}}",
             id, subtype, content);
}

static const cJSON *preset_listed(const cJSON *reply, const char *id) {
    const cJSON *preset;
    cJSON_ArrayForEach(preset, member(reply, "presets")) {
        if (strcmp(str(preset, "id"), id) == 0) {
            return preset;
        }
    }
    return NULL;
}

static void test_entries(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[2048];
    check(query("knowledge.presets", NULL, &reply, &error) == URSATZ_OK && cJSON_IsArray(member(reply.json, "presets")) &&
              preset_listed(reply.json, "user.preset.boss") == NULL,
          "knowledge.presets answers, with none of hers yet");
    workshop_reply_destroy(&reply);
    entry_text(params, sizeof params, "user.preset.boss", "transformation", BOSS_CONTENT);
    check(command("knowledge.add", NULL, params, -1, &reply, &error) == URSATZ_OK, "knowledge.add keeps a transformation preset");
    workshop_reply_destroy(&reply);
    check(query("knowledge.presets", NULL, &reply, &error) == URSATZ_OK, "knowledge.presets answers again");
    const cJSON *boss = preset_listed(reply.json, "user.preset.boss");
    check(boss != NULL && cJSON_IsTrue(member(boss, "user")) && strcmp(str(boss, "name"), "boss") == 0 && num(member(boss, "content"), "tempo") == 168,
          "her preset is listed with its name, its content and user true");
    workshop_reply_destroy(&reply);

    entry_text(params, sizeof params, "user.preset.bad-register", "transformation", "{\"register\":3}");
    check(command("knowledge.add", NULL, params, -1, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/entry/content/register") == 0,
          "a register of 3 is refused at /entry/content/register");
    entry_text(params, sizeof params, "user.preset.bad-step", "transformation", "{\"operations\":[{\"op\":\"nope\"}]}");
    check(command("knowledge.add", NULL, params, -1, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/entry/content/operations/0") == 0,
          "an unknown operation is refused at /entry/content/operations/0");
    entry_text(params, sizeof params, "user.preset.bad-subtype", "style", "{}");
    check(command("knowledge.add", NULL, params, -1, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/entry/subtype") == 0,
          "another subtype is refused at /entry/subtype");
}

static const cJSON *version_body(const char *id, int version, WorkshopReply *reply) {
    char params[128];
    UrsatzError error;
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":%d}", id, version);
    return query("item.version", params, reply, &error) == URSATZ_OK ? member(reply->json, "body") : NULL;
}

static const cJSON *version_lineage(const char *id, int version, WorkshopReply *reply) {
    char params[128];
    UrsatzError error;
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":%d}", id, version);
    return query("item.version", params, reply, &error) == URSATZ_OK ? member(reply->json, "lineage") : NULL;
}

static void test_apply(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[2048];
    check(command("project.create", NULL, "{\"name\":\"Presets\"}", -1, &reply, &error) == URSATZ_OK, "a project is made");
    snprintf(g_project, sizeof g_project, "%s", str(member(reply.json, "project"), "id"));
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof params, "{\"type\":\"motif\",\"name\":\"Hook\",\"project_id\":\"%s\",\"body\":%s}", g_project, kMotifBody);
    check(command("item.create", NULL, params, -1, &reply, &error) == URSATZ_OK, "a motif is made");
    snprintf(g_motif, sizeof g_motif, "%s", str(member(reply.json, "item"), "id"));
    workshop_reply_destroy(&reply);

    /* On a motif: a theme in its project that takes the motif as its basic motive and the preset as its transform. */
    check(command("item.apply-preset", g_motif, "{\"preset\":\"user.preset.boss\",\"name\":\"Boss hook\",\"into\":\"period\",\"bars\":8}", 1, &reply, &error) == URSATZ_OK,
          "item.apply-preset on a motif makes a theme");
    snprintf(g_theme, sizeof g_theme, "%s", str(member(reply.json, "item"), "id"));
    check(strcmp(str(member(reply.json, "item"), "type"), "theme") == 0 && strcmp(str(member(reply.json, "item"), "name"), "Boss hook") == 0 &&
              strcmp(str(member(reply.json, "item"), "project_id"), g_project) == 0,
          "it is a theme named as asked, in the motif's project");
    workshop_reply_destroy(&reply);
    const cJSON *body = version_body(g_theme, 1, &reply);
    const cJSON *request = member(body, "request");
    check(strcmp(str(request, "transform"), "user.preset.boss") == 0 && strcmp(str(request, "into"), "period") == 0 && num(request, "bars") == 8 &&
              strcmp(str(member(request, "slots"), "basic"), "m") == 0 && member(body, "result") == NULL,
          "its request names the preset and the form and has no result");
    const cJSON *derived = member(body, "derived");
    check(strcmp(str(derived, "source_item"), g_motif) == 0 && num(derived, "source_version") == 1 && strcmp(str(derived, "preset"), "user.preset.boss") == 0,
          "its derived record names the motif, its version and the preset");
    check(cJSON_GetArraySize(member(body, "uses")) == 1 && strcmp(str(cJSON_GetArrayItem(member(body, "uses"), 0), "item_id"), g_motif) == 0, "it uses the motif");
    workshop_reply_destroy(&reply);
    const cJSON *lineage = version_lineage(g_theme, 1, &reply);
    check(strcmp(str(member(lineage, "derived_from"), "item_id"), g_motif) == 0 && strcmp(str(lineage, "preset"), "user.preset.boss") == 0,
          "its lineage is derived_from the motif and names the preset");
    workshop_reply_destroy(&reply);

    /* On a theme: its request with the transform replaced; the form is the theme's own. */
    check(command("item.apply-preset", g_theme, "{\"preset\":\"user.preset.boss\"}", 1, &reply, &error) == URSATZ_OK, "item.apply-preset on a theme makes a theme");
    snprintf(g_again, sizeof g_again, "%s", str(member(reply.json, "item"), "id"));
    check(strcmp(str(member(reply.json, "item"), "name"), "Boss hook boss") == 0, "its name is the theme's and the preset's");
    workshop_reply_destroy(&reply);
    body = version_body(g_again, 1, &reply);
    check(strcmp(str(member(body, "request"), "transform"), "user.preset.boss") == 0 && strcmp(str(member(body, "request"), "into"), "period") == 0 &&
              strcmp(str(member(body, "derived"), "source_item"), g_theme) == 0,
          "the new theme keeps the request and names the first theme as its source");
    workshop_reply_destroy(&reply);

    /* The new theme composes: the Composer reads the preset from the workshop's snapshot. */
    check(command("item.compose", g_theme, "{\"seed\":1}", 1, &reply, &error) == URSATZ_OK, "item.compose of the new theme queues its job");
    cJSON *job = finish_job(&reply);
    check(job && num(job, "http_status") == 200, "the theme composes");
    cJSON_Delete(job);
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 2, &reply);
    const cJSON *transform = member(member(member(body, "result"), "summary"), "transform");
    check(transform != NULL && strcmp(str(transform, "id"), "user.preset.boss") == 0, "the result's transform is the preset");
    check(num(member(member(member(body, "result"), "summary"), "tempo"), "qpm") == 168, "and the theme was composed at the preset's tempo");
    workshop_reply_destroy(&reply);
}

static void test_refusals(void) {
    WorkshopReply reply;
    UrsatzError error;
    check(command("item.apply-preset", g_motif, "{\"preset\":\"user.preset.nothing\"}", 1, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/preset") == 0,
          "an unknown preset is refused at /params/preset");
    check(command("item.apply-preset", g_motif, "{\"preset\":\"michelle.pattern.octave-pulse\"}", 1, &reply, &error) == URSATZ_ERR_REQUEST &&
              strcmp(error.path, "/params/preset") == 0,
          "a pattern id is not a preset");
    check(command("item.apply-preset", g_theme, "{\"preset\":\"user.preset.boss\",\"into\":\"sentence\"}", 2, &reply, &error) == URSATZ_ERR_REQUEST &&
              strcmp(error.path, "/params/into") == 0,
          "into is refused for a theme");
    check(command("item.apply-preset", g_theme, "{\"preset\":\"user.preset.boss\",\"bars\":8}", 2, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/bars") == 0,
          "bars is refused for a theme");
}

int main(void) {
    if (!harness_open(18997)) {
        return 1;
    }
    test_entries();
    test_apply();
    test_refusals();
    harness_close();
    return test_finish("workshop_presets");
}
