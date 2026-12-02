/* The lines commands (R-824): a theme made from the Knight and composed at seed 1; lines.set writes a version with no result whose request holds the
 * lines, and composing it with the old seed gives a theme with the harmony line (voice 31) and the same melody; lines.arrange with the horn band and a
 * compose give a MIDI file of the conductor and four parts (Trumpets, Horns, Bass, Piano); lines.assign adds an assignment; the refusals (lines on a
 * motif, an unknown ensemble from the Composer's validate at its path, an assignment with no arrangement); item.file answers realization.json;
 * lines.keyboard (R-835) writes a version whose request holds the keyboard member, composing it at the old seed gives a MIDI file with the sustain pedal
 * (controller 64), the command without the param clears it, and on a motif it is refused. Runs in its own working directory. */

#include "api_harness.h"

#include <ursatz_test.h>

#include "theme_body.h"

static char g_project[64], g_knight[64], g_theme[64], g_plain[64], g_piece[64];

static bool create(const char *type, const char *name, const char *body, char *id, size_t size) {
    WorkshopReply reply;
    UrsatzError error;
    char params[4096];
    snprintf(params, sizeof params, "{\"type\":\"%s\",\"name\":\"%s\",\"project_id\":\"%s\",\"body\":%s}", type, name, g_project, body);
    bool ok = command("item.create", NULL, params, -1, &reply, &error) == URSATZ_OK;
    if (ok) {
        snprintf(id, size, "%s", str(member(reply.json, "item"), "id"));
    } else {
        fprintf(stderr, "item.create %s: %s %s\n", name, error.path, error.message);
    }
    workshop_reply_destroy(&reply);
    return ok;
}

static bool build(void) {
    WorkshopReply reply;
    UrsatzError error;
    if (command("project.create", NULL, "{\"name\":\"Lines\"}", -1, &reply, &error) != URSATZ_OK) {
        return false;
    }
    snprintf(g_project, sizeof g_project, "%s", str(member(reply.json, "project"), "id"));
    workshop_reply_destroy(&reply);
    char body[2048];
    snprintf(body, sizeof body,
             "{\"uses\":[],\"motif\":{\"role\":\"melodic\",\"form\":\"full\",\"notes\":\"C4:e Eb4:e G4:e Eb4:e C4:q G4:q\",\"meter\":\"4/4\",\"key\":\"C minor\","
             "\"pickup\":\"0\",\"features\":[],\"analysis\":null,\"derived\":null}}");
    if (!create("motif", "Knight", body, g_knight, sizeof g_knight)) {
        return false;
    }
    theme_body_text(body, sizeof body, g_knight, g_knight, -1);
    char *none = strstr(body, "\"accompaniment\":null");
    if (none) { /* a block accompaniment, so the piano has a part of its own */
        memmove(none + 35, none + 20, strlen(none + 20) + 1);
        memcpy(none, "\"accompaniment\":{\"pattern\":\"block\"}", 35);
    }
    static const char *const kPieceBody =
        "{\"uses\":[],\"request\":{\"schema\":\"ursatz-piece-request\",\"schema_version\":1,\"key\":\"D\",\"mode\":\"major\",\"meter\":\"4/4\",\"motive\":null,"
        "\"sections\":[{\"id\":\"a\",\"part\":\"body\",\"letter\":\"A\",\"beats\":32,\"pickup\":\"0\",\"cadence\":null,\"fill\":{\"kind\":\"empty\"}}]}}";
    return create("theme", "Theme", body, g_theme, sizeof g_theme) && create("theme", "Plain", body, g_plain, sizeof g_plain) &&
           create("piece", "Loop", kPieceBody, g_piece, sizeof g_piece);
}

/* Composes the theme at a seed against a version; the version number it made, or -1. */
static long compose(const char *id, int seed, long base) {
    WorkshopReply reply;
    UrsatzError error;
    char params[64];
    snprintf(params, sizeof params, "{\"seed\":%d}", seed);
    if (command("item.compose", id, params, base, &reply, &error) != URSATZ_OK) {
        fprintf(stderr, "item.compose: %s %s\n", error.path, error.message);
        workshop_reply_destroy(&reply);
        return -1;
    }
    cJSON *job = finish_job(&reply);
    workshop_reply_destroy(&reply);
    bool done = job && strcmp(str(job, "state"), "done") == 0 && num(job, "http_status") == 200;
    if (!done && job) {
        char *text = cJSON_PrintUnformatted(job);
        fprintf(stderr, "compose job: %s\n", text);
        cJSON_free(text);
    }
    cJSON_Delete(job);
    return done ? base + 1 : -1;
}

/* A file of a version: its text (the caller frees it), NULL when it is not there. */
static char *file_of(const char *id, long version, const char *name, size_t *size) {
    WorkshopReply reply;
    UrsatzError error;
    char params[200];
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":%ld,\"name\":\"%s\"}", id, version, name);
    if (query("item.file", params, &reply, &error) != URSATZ_OK || !reply.bytes) {
        workshop_reply_destroy(&reply);
        return NULL;
    }
    char *copy = malloc(reply.size + 1);
    memcpy(copy, reply.bytes, reply.size);
    copy[reply.size] = '\0';
    if (size) {
        *size = reply.size;
    }
    workshop_reply_destroy(&reply);
    return copy;
}

static cJSON *plan_of(const char *id, long version) {
    char *text = file_of(id, version, "plan.json", NULL);
    cJSON *plan = text ? cJSON_Parse(text) : NULL;
    free(text);
    return plan;
}

static size_t voice_notes(const cJSON *plan, int voice) {
    size_t count = 0;
    const cJSON *span;
    cJSON_ArrayForEach(span, member(plan, "texture")) {
        const cJSON *composer = member(span, "composer");
        if ((int)num(composer, "voice") == voice && strcmp(str(composer, "lane"), "inner_voice") == 0) {
            count += (size_t)cJSON_GetArraySize(member(member(composer, "payload"), "notes"));
        }
    }
    return count;
}

/* The melody notes of a plan as "midi@onset" in one string, to compare two plans. */
static void melody_text(const cJSON *plan, char *out, size_t size) {
    out[0] = '\0';
    const cJSON *span;
    cJSON_ArrayForEach(span, member(plan, "melody")) {
        const cJSON *note;
        cJSON_ArrayForEach(note, member(member(member(span, "composer"), "payload"), "notes")) {
            size_t used = strlen(out);
            if (used + 24 < size) {
                snprintf(out + used, size - used, "%d,", (int)num(note, "midi_pitch"));
            }
        }
    }
}

static const cJSON *version_body(const char *id, long number, cJSON **keep) {
    WorkshopReply reply;
    UrsatzError error;
    char params[120];
    snprintf(params, sizeof params, "{\"id\":\"%s\",\"version\":%ld}", id, number);
    if (query("item.version", params, &reply, &error) != URSATZ_OK) {
        return NULL;
    }
    *keep = cJSON_DetachItemFromObjectCaseSensitive(reply.json, "body");
    workshop_reply_destroy(&reply);
    return *keep;
}

static size_t count_of(const char *haystack, size_t size, const char *needle) {
    size_t n = 0, length = strlen(needle);
    for (size_t i = 0; i + length <= size; i++) {
        n += memcmp(haystack + i, needle, length) == 0;
    }
    return n;
}

/* The controller 64 messages of a MIDI file. */
static size_t pedal_messages(const char *midi, size_t size) {
    size_t n = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        n += ((unsigned char)midi[i] & 0xF0u) == 0xB0u && (unsigned char)midi[i + 1] == 0x40u;
    }
    return n;
}

static void test_commands(void) {
    WorkshopReply reply;
    UrsatzError error;
    check(compose(g_theme, 1, 1) == 2, "the theme is composed at seed 1 (version 2)");
    cJSON *plain = plan_of(g_theme, 2);
    check(plain && voice_notes(plain, 31) == 0, "the composed theme has no harmony line");
    char melody[4096];
    melody_text(plain, melody, sizeof melody);

    /* lines.set: a version with no result, whose request holds the lines */
    check(command("lines.set", g_theme, "{\"lines\":{\"harmony\":{\"side\":\"below\"}}}", 2, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 3,
          "lines.set writes version 3");
    workshop_reply_destroy(&reply);
    cJSON *keep = NULL;
    const cJSON *body = version_body(g_theme, 3, &keep);
    check(body && member(member(body, "request"), "lines") && !member(body, "result") &&
              strcmp(str(member(member(member(body, "request"), "lines"), "harmony"), "side"), "below") == 0,
          "version 3 holds the lines in its request and no result");
    cJSON_Delete(keep);
    cJSON *record = last_record();
    check(strcmp(str(record, "command"), "lines.set") == 0 && strcmp(str(record, "actor"), "test") == 0, "the command is journaled with its actor");
    cJSON_Delete(record);

    /* composed with the old seed: the harmony line, the same melody */
    check(compose(g_theme, 1, 3) == 4, "the version is composed at the old seed (version 4)");
    cJSON *lined = plan_of(g_theme, 4);
    char lined_melody[4096];
    melody_text(lined, lined_melody, sizeof lined_melody);
    check(lined && voice_notes(lined, 31) > 20 && strcmp(melody, lined_melody) == 0, "its plan has voice 31 and the same melody");
    cJSON_Delete(plain);
    cJSON_Delete(lined);

    /* lines.arrange with the horn band, then compose: five tracks */
    check(command("lines.arrange", g_theme, "{\"arrangement\":{\"ensemble\":\"general-midi.instrument.horn-band\"}}", 4, &reply, &error) == URSATZ_OK &&
              num(reply.json, "version") == 5,
          "lines.arrange writes version 5");
    workshop_reply_destroy(&reply);
    check(compose(g_theme, 1, 5) == 6, "the arranged version is composed (version 6)");
    size_t size = 0;
    char *midi = file_of(g_theme, 6, "theme.mid", &size);
    check(midi && count_of(midi, size, "MTrk") == 5, "theme.mid has five tracks: the conductor, Trumpets, Horns, Bass and Piano");
    check(midi && count_of(midi, size, "Trumpets") >= 1 && count_of(midi, size, "Horns") >= 1, "the Horns play the harmony line");
    free(midi);
    char *realization = file_of(g_theme, 6, "realization.json", &size);
    check(realization && realization[0] == '{' && strstr(realization, "\"harmony-line\"") != NULL, "item.file serves realization.json");
    free(realization);

    /* lines.assign: the harmony line to the trumpets */
    check(command("lines.assign", g_theme, "{\"line\":\"harmony-line\",\"part\":\"trumpets\"}", 6, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 7,
          "lines.assign writes version 7");
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 7, &keep);
    const cJSON *assign = member(member(member(body, "request"), "arrangement"), "assign");
    check(cJSON_GetArraySize(assign) == 1 && strcmp(str(cJSON_GetArrayItem(assign, 0), "line"), "harmony-line") == 0 &&
              strcmp(str(cJSON_GetArrayItem(assign, 0), "part"), "trumpets") == 0,
          "version 7's request assigns the harmony line to the trumpets");
    cJSON_Delete(keep);
    check(compose(g_theme, 1, 7) == 8, "and it composes (version 8)");
    midi = file_of(g_theme, 8, "theme.mid", &size);
    check(midi && count_of(midi, size, "MTrk") == 4, "with the harmony line in the Trumpets part the Horns have none: four tracks");
    free(midi);
    /* an assignment is replaced, not repeated */
    check(command("lines.assign", g_theme, "{\"line\":\"harmony-line\",\"part\":\"horns\"}", 8, &reply, &error) == URSATZ_OK, "an assignment of the same line is replaced");
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 9, &keep);
    assign = member(member(member(body, "request"), "arrangement"), "assign");
    check(cJSON_GetArraySize(assign) == 1 && strcmp(str(cJSON_GetArrayItem(assign, 0), "part"), "horns") == 0, "one entry, now the horns");
    cJSON_Delete(keep);
    /* lines.arrange with nothing clears it */
    check(command("lines.arrange", g_theme, "{}", 9, &reply, &error) == URSATZ_OK, "lines.arrange with no arrangement clears it");
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 10, &keep);
    check(body && !member(member(body, "request"), "arrangement"), "version 10 has none");
    cJSON_Delete(keep);

    /* lines.keyboard: the pedal at every chord, composed at the old seed */
    check(command("lines.keyboard", g_theme, "{\"keyboard\":{\"pedal\":\"chords\"}}", 10, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 11,
          "lines.keyboard writes version 11");
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 11, &keep);
    check(body && !member(body, "result") && strcmp(str(member(member(body, "request"), "keyboard"), "pedal"), "chords") == 0,
          "version 11 holds the keyboard in its request and no result");
    cJSON_Delete(keep);
    record = last_record();
    check(strcmp(str(record, "command"), "lines.keyboard") == 0, "lines.keyboard is journaled under its name");
    cJSON_Delete(record);
    check(compose(g_theme, 1, 11) == 12, "the version is composed at the old seed (version 12)");
    midi = file_of(g_theme, 12, "theme.mid", &size);
    check(midi && pedal_messages(midi, size) > 0, "its MIDI holds controller 64");
    free(midi);
    /* lines.keyboard with nothing clears it */
    check(command("lines.keyboard", g_theme, "{}", 12, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 13, "lines.keyboard with no keyboard clears it");
    workshop_reply_destroy(&reply);
    body = version_body(g_theme, 13, &keep);
    check(body && !member(member(body, "request"), "keyboard"), "version 13 has none");
    cJSON_Delete(keep);
}

/* lines.set and lines.passes (P76 B8, R-847) on a piece: each writes a version whose request has the member and no result; the command without the param clears. */
static void test_piece(void) {
    WorkshopReply reply;
    UrsatzError error;
    UrsatzStatus made = command("lines.set", g_piece, "{\"lines\":{\"drums\":{\"groove\":\"omt.pattern.rock-beat\"}}}", 1, &reply, &error);
    if (made != URSATZ_OK) {
        fprintf(stderr, "lines.set piece: %s %s\n", error.path, error.message);
    }
    check(made == URSATZ_OK && num(reply.json, "version") == 2, "lines.set on a piece writes version 2");
    workshop_reply_destroy(&reply);
    cJSON *keep = NULL;
    const cJSON *body = version_body(g_piece, 2, &keep);
    check(body && member(member(body, "request"), "lines") && !member(body, "result"), "version 2 has the lines and no result");
    cJSON_Delete(keep);
    check(command("lines.passes", g_piece, "{\"passes\":{\"count\":3,\"energy\":\"rise\"}}", 2, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 3,
          "lines.passes on a piece writes version 3");
    workshop_reply_destroy(&reply);
    body = version_body(g_piece, 3, &keep);
    const cJSON *passes = body ? member(member(body, "request"), "passes") : NULL;
    check(passes && num(passes, "count") == 3 && strcmp(str(passes, "energy"), "rise") == 0 && member(member(body, "request"), "lines"), "version 3 has the passes and keeps the lines");
    cJSON_Delete(keep);
    check(command("lines.passes", g_piece, "{}", 3, &reply, &error) == URSATZ_OK && num(reply.json, "version") == 4, "lines.passes without passes writes version 4");
    workshop_reply_destroy(&reply);
    body = version_body(g_piece, 4, &keep);
    check(body && !member(member(body, "request"), "passes") && member(member(body, "request"), "lines"), "version 4 has no passes and keeps the lines");
    cJSON_Delete(keep);
    UrsatzStatus status = command("lines.passes", g_plain, "{\"passes\":{\"count\":3}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/target") == 0 && strstr(error.message, "game loop piece") != NULL, "lines.passes on a theme is refused");
    status = command("lines.passes", g_knight, "{\"passes\":{\"count\":3}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/target") == 0, "lines.passes on a motif is refused");
}

static void test_refusals(void) {
    WorkshopReply reply;
    UrsatzError error;
    UrsatzStatus status = command("lines.set", g_knight, "{\"lines\":{\"harmony\":{}}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/target") == 0 && strstr(error.message, "lines are set on a theme") != NULL, "lines.set on a motif is refused");
    status = command("lines.arrange", g_plain, "{\"arrangement\":{\"ensemble\":\"x.instrument.none\"}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strncmp(error.path, "/params/arrangement", 19) == 0 && strstr(error.message, "no ensemble") != NULL,
          "an unknown ensemble is refused at the Composer's path under /params");
    status = command("lines.set", g_plain, "{\"lines\":{\"harmony\":{\"side\":\"left\"}}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/lines/harmony/side") == 0, "a bad lines member is refused at its path");
    status = command("lines.assign", g_plain, "{\"line\":\"bass\",\"part\":\"trumpets\"}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/line") == 0, "lines.assign on a theme with no arrangement is refused at /params/line");
    status = command("lines.assign", g_plain, "{\"line\":\"bass\"}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/part") == 0, "lines.assign needs a part");
    status = command("lines.keyboard", g_knight, "{\"keyboard\":{\"pedal\":\"chords\"}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/target") == 0, "lines.keyboard on a motif is refused");
    status = command("lines.keyboard", g_plain, "{\"keyboard\":{\"pedal\":\"loud\"}}", 1, &reply, &error);
    check(status == URSATZ_ERR_REQUEST && strcmp(error.path, "/params/keyboard/pedal") == 0, "a bad pedal is refused at the Composer's path under /params");
    status = command("lines.set", g_plain, "{\"lines\":{}}", 5, &reply, &error);
    check(status == URSATZ_ERR_CONFLICT, "a stale base is refused");
    workshop_reply_destroy(&reply);
}

int main(void) {
    if (!harness_open(18988)) {
        return 1;
    }
    if (!build()) {
        harness_close();
        return 1;
    }
    test_commands();
    test_piece();
    test_refusals();
    harness_close();
    return test_finish("workshop_lines_commands");
}
