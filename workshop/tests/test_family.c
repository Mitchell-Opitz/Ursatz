/* The family of a motif (R-812, B6 of P72): item.family over a project holding the Knight, a saved variant of it and a variant of that variant, a promoted
 * variant, the Hornet, the Knight joined to the Hornet (item.combine), a theme using the Knight and the variant, a theme made from the Knight by a preset
 * (item.apply-preset), a piece whose section b takes the joined motif (section.set motive) at a version the motif has moved past, and a theme of another
 * project that uses the Knight. Runs in its own working directory. */

#include "api_harness.h"

#include <ursatz_test.h>

#include "theme_body.h"

static const char *const kKnight = "C4:e Eb4:e G4:e Eb4:e C4:q G4:q";
static const char *const kHornet = "G4:q Ab4:e G4:e F4:q Eb4:q D4:e Eb4:e F4:e D4:e Bb3:h";

static char g_project[64], g_other[64], g_knight[64], g_hornet[64], g_variant[64], g_again[64], g_promoted[64], g_joined[64], g_theme[64], g_preset_theme[64],
    g_far_theme[64], g_piece[64];

static char *quoted_derived(const char *source, const char *extra) {
    static char text[512];
    snprintf(text, sizeof text,
             "\"derived\":{\"source_item\":\"%s\",\"source_version\":1,\"operations\":[{\"op\":\"invert\"}],\"seed\":1,\"kind\":\"variant\",\"kept\":[],"
             "\"changed\":[\"intervals\"],\"functions\":[\"beginning\"],\"flag\":\"unflagged\"%s}",
             source, extra);
    return text;
}

static bool create(const char *type, const char *name, const char *project, const char *body, char *id, size_t size) {
    WorkshopReply reply;
    UrsatzError error;
    char params[4096];
    snprintf(params, sizeof params, "{\"type\":\"%s\",\"name\":\"%s\",\"project_id\":\"%s\",\"body\":%s}", type, name, project, body);
    bool ok = command("item.create", NULL, params, -1, &reply, &error) == URSATZ_OK;
    if (ok) {
        snprintf(id, size, "%s", str(member(reply.json, "item"), "id"));
    } else {
        fprintf(stderr, "item.create %s: %s %s\n", name, error.path, error.message);
    }
    workshop_reply_destroy(&reply);
    return ok;
}

static bool create_motif_in(const char *project, const char *name, const char *notes, const char *derived, char *id, size_t size) {
    char body[2048];
    snprintf(body, sizeof body,
             "{\"uses\":[],\"motif\":{\"role\":\"melodic\",\"form\":\"full\",\"notes\":\"%s\",\"meter\":\"4/4\",\"key\":\"C minor\",\"pickup\":\"0\","
             "\"features\":[],\"analysis\":null,%s}}",
             notes, derived ? derived : "\"derived\":null");
    return create("motif", name, project, body, id, size);
}

static bool create_motif(const char *name, const char *notes, const char *derived, char *id, size_t size) {
    return create_motif_in(g_project, name, notes, derived, id, size);
}

static char *theme_body(const char *first, const char *second) {
    static char text[1024];
    snprintf(text, sizeof text,
             "{\"uses\":[],\"request\":{\"schema\":\"ursatz-theme-request\",\"schema_version\":2,\"key\":\"C\",\"into\":\"sentence\","
             "\"motives\":[{\"id\":\"M1\",\"$item\":{\"item_id\":\"%s\",\"version\":1}}%s%s%s],"
             "\"slots\":{\"basic\":\"M1\"%s}}}",
             first, second ? ",{\"id\":\"M2\",\"$item\":{\"item_id\":\"" : "", second ? second : "", second ? "\",\"version\":1}}" : "",
             second ? ",\"contrasting\":\"M2\"" : "");
    return text;
}

static const cJSON *member_by_id(const cJSON *answer, const char *id) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(answer, "members")) {
        if (strcmp(str(entry, "id"), id) == 0) {
            return entry;
        }
    }
    return NULL;
}

static int count_of_type(const cJSON *answer, const char *type) {
    int count = 0;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, member(answer, "members")) {
        count += strcmp(str(entry, "type"), type) == 0;
    }
    return count;
}

static bool place_is(const cJSON *entry, const char *place) {
    const cJSON *places = member(member(entry, "how"), "where");
    return cJSON_GetArraySize(places) == 1 && cJSON_IsString(cJSON_GetArrayItem(places, 0)) && strcmp(cJSON_GetArrayItem(places, 0)->valuestring, place) == 0;
}

static void build(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[4096];
    check(command("project.create", NULL, "{\"name\":\"Family\"}", -1, &reply, &error) == URSATZ_OK, "a project is made");
    snprintf(g_project, sizeof g_project, "%s", str(member(reply.json, "project"), "id"));
    workshop_reply_destroy(&reply);
    check(command("project.create", NULL, "{\"name\":\"Elsewhere\"}", -1, &reply, &error) == URSATZ_OK, "a second project is made");
    snprintf(g_other, sizeof g_other, "%s", str(member(reply.json, "project"), "id"));
    workshop_reply_destroy(&reply);

    check(create_motif("Knight", kKnight, NULL, g_knight, sizeof g_knight) && create_motif("Hornet", kHornet, NULL, g_hornet, sizeof g_hornet),
          "the Knight and the Hornet are saved");
    check(create_motif("Knight inverted", kKnight, quoted_derived(g_knight, ""), g_variant, sizeof g_variant), "a variant of the Knight is saved");
    check(create_motif("Knight inverted again", kKnight, quoted_derived(g_variant, ""), g_again, sizeof g_again), "a variant of the variant is saved");
    check(create_motif("Knight promoted", kKnight, quoted_derived(g_knight, ",\"standalone\":true"), g_promoted, sizeof g_promoted),
          "a variant saved as a motif of its own is saved");

    snprintf(params, sizeof params,
             "{\"name\":\"Knight vs Hornet\",\"parts\":[{\"item_id\":\"%s\"},{\"item_id\":\"%s\",\"segment\":{\"first\":5,\"last\":9}}]}", g_knight, g_hornet);
    check(command("item.combine", NULL, params, -1, &reply, &error) == URSATZ_OK, "item.combine joins the Knight and the Hornet");
    snprintf(g_joined, sizeof g_joined, "%s", str(member(reply.json, "item"), "id"));
    workshop_reply_destroy(&reply);

    check(create("theme", "Knight theme", g_project, theme_body(g_knight, g_variant), g_theme, sizeof g_theme),
          "a theme uses the Knight in basic and the variant in contrasting");
    check(create("theme", "Far theme", g_other, theme_body(g_knight, NULL), g_far_theme, sizeof g_far_theme), "a theme of another project uses the Knight");

    static const char *const boss =
        "{\"entry\":{\"id\":\"user.preset.boss\",\"kind\":\"preset\",\"subtype\":\"transformation\",\"name\":\"boss\",\"content\":{\"mode\":\"phrygian\","
        "\"tempo\":168,\"operations\":[]},\"citations\":[],\"status\":\"reference\",\"version\":1}}";
    check(command("knowledge.add", NULL, boss, -1, &reply, &error) == URSATZ_OK, "knowledge.add keeps a preset");
    workshop_reply_destroy(&reply);
    check(command("item.apply-preset", g_knight, "{\"preset\":\"user.preset.boss\",\"name\":\"Boss Knight\"}", 1, &reply, &error) == URSATZ_OK,
          "item.apply-preset makes a theme from the Knight");
    snprintf(g_preset_theme, sizeof g_preset_theme, "%s", str(member(reply.json, "item"), "id"));
    workshop_reply_destroy(&reply);

    static const char *const piece =
        "{\"uses\":[],\"request\":{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"game-loop\",\"key\":\"C\",\"material\":\"major\","
        "\"meter\":\"4/4\",\"motive\":null,\"seed\":1,\"sections\":["
        "{\"id\":\"a\",\"role\":\"body\",\"letter\":\"A\",\"bars\":8,\"fill\":{\"kind\":\"motif\",\"into\":\"sentence\"}},"
        "{\"id\":\"b\",\"role\":\"body\",\"letter\":\"B\",\"bars\":8,\"region\":{\"relation\":\"subdominant\",\"anchor\":\"home\"},"
        "\"fill\":{\"kind\":\"motif\",\"into\":\"period\"}}]}}";
    check(create("piece", "Knight piece", g_project, piece, g_piece, sizeof g_piece), "a piece is made");
    snprintf(params, sizeof params, "{\"id\":\"b\",\"motive\":{\"item_id\":\"%s\",\"version\":1}}", g_joined);
    check(command("section.set", g_piece, params, 1, &reply, &error) == URSATZ_OK, "section.set gives section b the joined motif");
    workshop_reply_destroy(&reply);

    /* the joined motif moves to version 2; the piece keeps using version 1 */
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":1}", g_joined);
    check(query("item.version", params, &reply, &error) == URSATZ_OK, "the joined motif's body is read");
    cJSON *save = cJSON_CreateObject();
    cJSON_AddItemToObject(save, "body", cJSON_DetachItemFromObjectCaseSensitive(reply.json, "body"));
    cJSON_AddStringToObject(save, "note", "A second version");
    char *save_text = cJSON_PrintUnformatted(save);
    cJSON_Delete(save);
    workshop_reply_destroy(&reply);
    check(command("item.save", g_joined, save_text, 1, &reply, &error) == URSATZ_OK, "the joined motif gets a second version");
    free(save_text);
    workshop_reply_destroy(&reply);
}

static void test_knight(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[256];
    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", g_knight);
    check(query("item.family", params, &reply, &error) == URSATZ_OK, "item.family of the Knight answers");
    check(strcmp(str(reply.json, "root"), g_knight) == 0 && strcmp(str(reply.json, "project_id"), g_project) == 0, "its root is the Knight, in the Knight's project");
    check(cJSON_GetArraySize(member(reply.json, "members")) == 8 && num(reply.json, "elsewhere") == 1, "it lists eight members and counts one in another project");
    const cJSON *root = cJSON_GetArrayItem(member(reply.json, "members"), 0);
    check(strcmp(str(root, "id"), g_knight) == 0 && cJSON_IsNull(member(root, "parent")) && num(root, "depth") == 0 && !cJSON_IsTrue(member(root, "variant")) &&
              strcmp(str(member(root, "how"), "kind"), "root") == 0,
          "the Knight comes first with no parent at depth 0");
    const cJSON *variant = member_by_id(reply.json, g_variant);
    check(variant && strcmp(str(variant, "parent"), g_knight) == 0 && num(variant, "depth") == 1 && cJSON_IsTrue(member(variant, "variant")) &&
              !cJSON_IsTrue(member(variant, "promoted")) && strcmp(str(member(variant, "how"), "kind"), "derived") == 0 &&
              cJSON_GetArraySize(member(member(variant, "how"), "operations")) == 1 && strcmp(str(member(variant, "how"), "flag"), "unflagged") == 0 &&
              strcmp(str(member(variant, "how"), "derivation_kind"), "variant") == 0,
          "the variant is at depth 1 with its operations");
    const cJSON *again = member_by_id(reply.json, g_again);
    check(again && strcmp(str(again, "parent"), g_variant) == 0 && num(again, "depth") == 2 && cJSON_IsTrue(member(again, "variant")), "the variant of the variant is at depth 2");
    const cJSON *promoted = member_by_id(reply.json, g_promoted);
    check(promoted && strcmp(str(promoted, "parent"), g_knight) == 0 && cJSON_IsTrue(member(promoted, "promoted")) && !cJSON_IsTrue(member(promoted, "variant")),
          "the promoted variant is promoted and not a variant");
    const cJSON *joined = member_by_id(reply.json, g_joined);
    const cJSON *sources = member(member(joined, "how"), "sources");
    check(joined && strcmp(str(joined, "parent"), g_knight) == 0 && num(joined, "version") == 2 && strcmp(str(member(joined, "how"), "kind"), "combined") == 0 &&
              cJSON_GetArraySize(sources) == 2 && strcmp(str(cJSON_GetArrayItem(sources, 1), "name"), "Hornet") == 0 &&
              num(member(cJSON_GetArrayItem(sources, 1), "segment"), "first") == 5,
          "the joined motif is combined, with both sources named");
    check(member_by_id(reply.json, g_hornet) == NULL, "the Hornet is not in the Knight's family");
    const cJSON *theme = member_by_id(reply.json, g_theme);
    check(theme && strcmp(str(theme, "type"), "theme") == 0 && strcmp(str(theme, "parent"), g_knight) == 0 && strcmp(str(member(theme, "how"), "kind"), "uses") == 0 &&
              num(member(theme, "how"), "version") == 1 && !cJSON_IsTrue(member(member(theme, "how"), "behind")) && place_is(theme, "basic"),
          "the theme is listed once, under the Knight, in basic");
    const cJSON *preset = member_by_id(reply.json, g_preset_theme);
    check(preset && strcmp(str(preset, "parent"), g_knight) == 0 && strcmp(str(member(preset, "how"), "kind"), "preset") == 0 &&
              strcmp(str(member(preset, "how"), "preset"), "user.preset.boss") == 0 && strcmp(str(member(preset, "how"), "preset_name"), "boss") == 0,
          "the preset theme names its preset");
    const cJSON *piece = member_by_id(reply.json, g_piece);
    check(piece && strcmp(str(piece, "type"), "piece") == 0 && strcmp(str(piece, "parent"), g_joined) == 0 && num(piece, "depth") == 2 &&
              strcmp(str(member(piece, "how"), "kind"), "uses") == 0 && num(member(piece, "how"), "version") == 1 &&
              cJSON_IsTrue(member(member(piece, "how"), "behind")) && place_is(piece, "b"),
          "the piece is under the joined motif at depth 2, in section b, at an older version");
    check(member_by_id(reply.json, g_far_theme) == NULL && count_of_type(reply.json, "theme") == 2 && count_of_type(reply.json, "motif") == 5,
          "the other project's theme is not a member");
    workshop_reply_destroy(&reply);

    snprintf(params, sizeof params, "{\"item_id\":\"%s\",\"scope\":\"all\"}", g_knight);
    check(query("item.family", params, &reply, &error) == URSATZ_OK && cJSON_GetArraySize(member(reply.json, "members")) == 9 && num(reply.json, "elsewhere") == 0 &&
              member_by_id(reply.json, g_far_theme) != NULL,
          "with scope all the other project's theme is a member and elsewhere is 0");
    workshop_reply_destroy(&reply);
}

static void test_other_roots(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[256];
    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", g_again);
    check(query("item.family", params, &reply, &error) == URSATZ_OK && strcmp(str(reply.json, "root"), g_knight) == 0 &&
              cJSON_GetArraySize(member(reply.json, "members")) == 8,
          "a variant's family is the Knight's");
    workshop_reply_destroy(&reply);

    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", g_hornet);
    check(query("item.family", params, &reply, &error) == URSATZ_OK && strcmp(str(reply.json, "root"), g_hornet) == 0 &&
              cJSON_GetArraySize(member(reply.json, "members")) == 3 && member_by_id(reply.json, g_joined) != NULL &&
              strcmp(str(member_by_id(reply.json, g_joined), "parent"), g_hornet) == 0 && member_by_id(reply.json, g_piece) != NULL,
          "the joined motif is also in the Hornet's family, with the piece under it");
    workshop_reply_destroy(&reply);

    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", g_promoted);
    check(query("item.family", params, &reply, &error) == URSATZ_OK && strcmp(str(reply.json, "root"), g_promoted) == 0 &&
              cJSON_GetArraySize(member(reply.json, "members")) == 1,
          "a promoted variant is its own root");
    workshop_reply_destroy(&reply);
}

static void test_refusals(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[256];
    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", g_theme);
    check(query("item.family", params, &reply, &error) == URSATZ_ERR_REQUEST && strstr(error.message, "only a motif has a family") != NULL, "a theme id is refused");
    check(query("item.family", "{\"item_id\":\"mot-missing\"}", &reply, &error) == URSATZ_ERR_NOT_FOUND, "an item that is not there is not found");
    snprintf(params, sizeof params, "{\"item_id\":\"%s\",\"scope\":\"world\"}", g_knight);
    check(query("item.family", params, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/scope") == 0, "a scope other than project or all is refused");
    check(query("item.family", "{}", &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/item_id") == 0, "item_id is required");
}

/* The motifs of a project (P76 B9, R-848): a project holding a motif, a variant of it and a second motif, a theme from the first with developments, a piece
 * whose section c is filled by that theme and section d by the second motif, and a theme using a motif of the first project. */
static void test_project_motifs(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[2048], third[64], variant[64], second[64], theme[64], piece[64], far_theme[64];
    check(command("project.create", NULL, "{\"name\":\"Motifs\"}", -1, &reply, &error) == URSATZ_OK, "a third project is made");
    char project[64];
    snprintf(project, sizeof project, "%s", str(member(reply.json, "project"), "id"));
    workshop_reply_destroy(&reply);
    check(create_motif_in(project, "Third", kKnight, NULL, third, sizeof third) && create_motif_in(project, "Second", kHornet, NULL, second, sizeof second) &&
              create_motif_in(project, "Third inverted", kKnight, quoted_derived(third, ""), variant, sizeof variant),
          "two motifs and a variant of the first are saved");
    char body[2048];
    theme_body_text(body, sizeof body, third, third, -1);
    check(create("theme", "Third theme", project, body, theme, sizeof theme), "a theme uses the first motif");
    check(command("item.compose", theme, "{\"seed\":1}", 1, &reply, &error) == URSATZ_OK, "the theme is composed");
    cJSON *job = finish_job(&reply);
    workshop_reply_destroy(&reply);
    check(job && strcmp(str(job, "state"), "done") == 0, "the compose job is done");
    cJSON_Delete(job);
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":2}", theme);
    check(query("item.version", params, &reply, &error) == URSATZ_OK, "the composed version is read");
    const cJSON *result = member(member(reply.json, "body"), "result");
    const cJSON *summary = member(result, "summary");
    const cJSON *composed_developments = member(cJSON_GetArrayItem(member(summary, "themes"), 0), "developments");
    char *developments_text = cJSON_PrintUnformatted(composed_developments);
    check(cJSON_IsArray(composed_developments) && cJSON_GetArraySize(composed_developments) > 0, "the compose result has developments");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof params,
             "{\"uses\":[],\"request\":{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"game-loop\",\"key\":\"C\",\"material\":\"major\","
             "\"meter\":\"4/4\",\"motive\":null,\"seed\":1,\"sections\":["
             "{\"id\":\"c\",\"role\":\"body\",\"letter\":\"C\",\"bars\":8,\"fill\":{\"kind\":\"theme\",\"plan\":{\"$item\":{\"item_id\":\"%s\",\"version\":2}}}},"
             "{\"id\":\"d\",\"role\":\"body\",\"letter\":\"D\",\"bars\":8,\"fill\":{\"kind\":\"motif\",\"motive\":{\"$item\":{\"item_id\":\"%s\",\"version\":1}}}}]}}",
             theme, second);
    check(create("piece", "Third piece", project, params, piece, sizeof piece), "a piece fills section c with the theme and section d with the second motif");
    check(create("theme", "Far theme two", g_other, theme_body(g_hornet, NULL), far_theme, sizeof far_theme), "a theme of another project uses the Hornet");
    snprintf(params, sizeof params, "{\"uses\":[],\"request\":{\"schema\":\"ursatz-theme-request\",\"schema_version\":2,\"key\":\"C\",\"into\":\"sentence\","
             "\"motives\":[{\"id\":\"M1\",\"$item\":{\"item_id\":\"%s\",\"version\":1}}],\"slots\":{\"basic\":\"M1\"}}}", g_hornet);
    char borrowing[64];
    check(create("theme", "Borrowing theme", project, params, borrowing, sizeof borrowing), "a theme of the project uses the Hornet of the first project");

    /* item.family: the piece is under the theme, with its section; the theme carries its developments */
    snprintf(params, sizeof params, "{\"item_id\":\"%s\"}", third);
    check(query("item.family", params, &reply, &error) == URSATZ_OK, "item.family of the third motif answers");
    const cJSON *member_theme = member_by_id(reply.json, theme);
    const cJSON *developments = member(member(member_theme, "how"), "developments");
    char *how_text = developments ? cJSON_PrintUnformatted(developments) : NULL;
    check(member_theme && how_text && strcmp(how_text, developments_text) == 0 && cJSON_GetArraySize(member(member(member_theme, "how"), "where")) == 2,
          "the theme carries how.developments as its compose result has them");
    free(how_text);
    free(developments_text);
    const cJSON *member_piece = member_by_id(reply.json, piece);
    check(member_piece && strcmp(str(member_piece, "parent"), theme) == 0 && place_is(member_piece, "c") && !member(member(member_piece, "how"), "developments"),
          "the piece fills section c with the theme: the section is in where, and a piece has no developments");
    workshop_reply_destroy(&reply);

    /* project.motifs */
    snprintf(params, sizeof params, "{\"project_id\":\"%s\"}", project);
    check(query("project.motifs", params, &reply, &error) == URSATZ_OK && strcmp(str(reply.json, "project_id"), project) == 0, "project.motifs answers");
    const cJSON *tracks = member(reply.json, "tracks");
    int theme_tracks = 0, piece_tracks = 0;
    const cJSON *track;
    cJSON_ArrayForEach(track, tracks) {
        theme_tracks += strcmp(str(track, "type"), "theme") == 0;
        piece_tracks += strcmp(str(track, "type"), "piece") == 0;
        check(str(track, "item_id")[0] != '\0' && str(track, "name")[0] != '\0' && num(track, "version") >= 1, "a track has its id, name and version");
    }
    check(cJSON_GetArraySize(tracks) == 3 && theme_tracks == 2 && piece_tracks == 1, "there are three tracks: two themes and the piece");
    const cJSON *motifs = member(reply.json, "motifs");
    check(cJSON_GetArraySize(motifs) == 3, "the third motif, the second and the Hornet of the first project have a family each");
    const cJSON *first = cJSON_GetArrayItem(motifs, 0);
    const cJSON *third_family = NULL, *second_family = NULL, *hornet_family = NULL;
    const cJSON *family;
    cJSON_ArrayForEach(family, motifs) {
        const char *root = str(member(family, "root"), "item_id");
        third_family = strcmp(root, third) == 0 ? family : third_family;
        second_family = strcmp(root, second) == 0 ? family : second_family;
        hornet_family = strcmp(root, g_hornet) == 0 ? family : hornet_family;
    }
    check(first && third_family && second_family && hornet_family, "each root is named once");
    check(third_family && strcmp(str(member(third_family, "root"), "name"), "Third") == 0 && strcmp(str(member(third_family, "root"), "project_id"), project) == 0 &&
              cJSON_GetArraySize(member(third_family, "members")) == 4 && member_by_id(third_family, variant) != NULL && member_by_id(third_family, theme) != NULL &&
              member_by_id(third_family, piece) != NULL && place_is(member_by_id(third_family, piece), "c"),
          "the third motif's family holds the variant, the theme and the piece under it, in section c");
    check(second_family && cJSON_GetArraySize(member(second_family, "members")) == 2 && member_by_id(second_family, piece) != NULL &&
              place_is(member_by_id(second_family, piece), "d") && strcmp(str(member_by_id(second_family, piece), "parent"), second) == 0,
          "the piece is also listed under the second motif, in section d");
    check(hornet_family && strcmp(str(member(hornet_family, "root"), "project_id"), g_project) == 0 && cJSON_GetArraySize(member(hornet_family, "members")) == 1 &&
              member_by_id(hornet_family, borrowing) != NULL && member_by_id(hornet_family, far_theme) == NULL && member_by_id(hornet_family, g_joined) == NULL,
          "a motif of another project used by a track joins with its root's project, and only this project's members are kept");
    workshop_reply_destroy(&reply);

    check(query("project.motifs", "{\"project_id\":\"prj-missing\"}", &reply, &error) == URSATZ_ERR_NOT_FOUND, "an unknown project is not found");
    check(query("project.motifs", "{}", &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/project_id") == 0, "project_id is required");
}

int main(void) {
    if (!harness_open(18989)) {
        return 1;
    }
    build();
    test_knight();
    test_other_roots();
    test_refusals();
    test_project_motifs();
    harness_close();
    return test_finish("workshop_family");
}
