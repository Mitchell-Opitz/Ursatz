#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * The dynamic of a section (R-844, docs/piece-request.md): the knight loop of fixtures/loop with `a` mp and `c` f composes as without them (the plan's lanes are
 * equal); the MIDI file's note velocities are 64 in `a`, 96 in `c` and 64 elsewhere, and in `c` written with accents the accented notes are 127; the MusicXML holds
 * `<mp/>` and `<f/>`; the section rows carry `dynamic`; "loud" is refused at /request/sections/0/dynamic; a rounded binary with an overlay `dynamic` ff plays and
 * writes that section at ff; the vocabulary lists the six levels.
 */

#define FIXTURE(name) COMPOSER_FIXTURE_DIR "/" name

/* --- requests ------------------------------------------------------------------------------------- */

static cJSON *knight(const char *a, const char *c, bool accented_c) {
    char *text = test_must_read_file(FIXTURE("loop/knight-example.json"), NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request);
    const cJSON *section = NULL;
    cJSON_ArrayForEach(section, cJSON_GetObjectItemCaseSensitive(request, "sections")) {
        const char *id = cJSON_GetObjectItemCaseSensitive(section, "id")->valuestring;
        const char *level = strcmp(id, "a") == 0 ? a : strcmp(id, "c") == 0 ? c : NULL;
        if (level) {
            assert(cJSON_AddStringToObject((cJSON *)section, "dynamic", level));
        }
        if (strcmp(id, "c") == 0 && accented_c) {
            cJSON *accents = cJSON_CreateArray();
            assert(accents && cJSON_AddItemToArray(accents, cJSON_CreateNumber(0)) && cJSON_AddItemToObject((cJSON *)section, "accents", accents));
        }
    }
    return request;
}

/* The API request for a piece, asking for the MIDI file and the MusicXML. */
static char *api_request(cJSON *piece) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", 1));
    assert(cJSON_AddBoolToObject(request, "midi", true) && cJSON_AddBoolToObject(request, "musicxml", true));
    char *printed = cJSON_PrintUnformatted(request);
    assert(printed);
    cJSON_Delete(request);
    return printed;
}

typedef struct {
    ComposerResponse response;
    cJSON *document;
} Run;

static UrsatzStatus compose(cJSON *piece, Run *run) {
    char *printed = api_request(piece);
    memset(run, 0, sizeof *run);
    UrsatzStatus status = composer_api_piece(test_context(), printed, NULL, &run->response);
    free(printed);
    if (status == URSATZ_OK) {
        run->document = cJSON_Parse(run->response.json);
        assert(run->document);
    }
    return status;
}

static void compose_ok(cJSON *piece, Run *run) {
    UrsatzStatus status = compose(piece, run);
    if (status != URSATZ_OK) {
        fprintf(stderr, "piece: %s: %s (%s)\n", test_status_name(status), run->response.error.message, run->response.error.path);
    }
    assert(status == URSATZ_OK);
}

static void release(Run *run) {
    cJSON_Delete(run->document);
    composer_response_destroy(&run->response);
}

/* --- the MIDI file ---------------------------------------------------------------------------------- */

typedef struct {
    double bar; /* the onset in whole notes (a bar in 4/4) */
    int velocity;
} Hit;

#define MAX_HITS 8192

static unsigned long vlq(const unsigned char *data, size_t *at) {
    unsigned long value = 0;
    unsigned char byte;
    do {
        byte = data[(*at)++];
        value = (value << 7) | (byte & 0x7Fu);
    } while (byte & 0x80u);
    return value;
}

/* The note-ons of the pitched channels of an SMF without running status, in the order of the tracks. Returns the count. */
static size_t hits_of(const unsigned char *data, size_t size, Hit *hits) {
    assert(size >= 14 && memcmp(data, "MThd", 4) == 0);
    double quarter = (double)(((unsigned)data[12] << 8) | data[13]);
    size_t at = 14, count = 0;
    while (at + 8 <= size) {
        assert(memcmp(data + at, "MTrk", 4) == 0);
        size_t length = ((size_t)data[at + 4] << 24) | ((size_t)data[at + 5] << 16) | ((size_t)data[at + 6] << 8) | data[at + 7];
        size_t end = at + 8 + length, position = at + 8;
        unsigned long ticks = 0;
        while (position < end) {
            ticks += vlq(data, &position);
            unsigned char status = data[position++];
            if (status == 0xFF) {
                position++;
                position += vlq(data, &position);
            } else if ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0) {
                position++;
            } else {
                if ((status & 0xF0) == 0x90 && data[position + 1] != 0 && (status & 0x0F) != 9) {
                    assert(count < MAX_HITS);
                    hits[count].bar = (double)ticks / (quarter * 4.0);
                    hits[count].velocity = data[position + 1];
                    count++;
                }
                position += 2;
            }
        }
        at = end;
    }
    return count;
}

/* Whether every hit in the bars [from, to) has the velocity (`only`), or at least one has it. */
static bool all_in(const Hit *hits, size_t count, double from, double to, int velocity) {
    size_t seen = 0;
    for (size_t i = 0; i < count; i++) {
        if (hits[i].bar >= from - 1e-9 && hits[i].bar < to - 1e-9) {
            seen++;
            if (hits[i].velocity != velocity) {
                return false;
            }
        }
    }
    return seen > 0;
}

static bool any_in(const Hit *hits, size_t count, double from, double to, int velocity) {
    for (size_t i = 0; i < count; i++) {
        if (hits[i].bar >= from - 1e-9 && hits[i].bar < to - 1e-9 && hits[i].velocity == velocity) {
            return true;
        }
    }
    return false;
}

/* --- the cases -------------------------------------------------------------------------------------- */

static const cJSON *loop_rows(const cJSON *document) {
    return cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(document, "versions"), "loop"), "sections");
}

static const char *dynamic_of(const cJSON *rows, const char *id) {
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, rows) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, id) == 0) {
            const cJSON *dynamic = cJSON_GetObjectItemCaseSensitive(row, "dynamic");
            return dynamic ? dynamic->valuestring : NULL;
        }
    }
    assert(!"a row of the section");
    return NULL;
}

static bool same_lanes(const cJSON *a, const cJSON *b) {
    static const char *const LANES[] = {"melody", "texture", "chords"};
    for (size_t i = 0; i < sizeof LANES / sizeof LANES[0]; i++) {
        if (!cJSON_Compare(cJSON_GetObjectItemCaseSensitive(a, LANES[i]), cJSON_GetObjectItemCaseSensitive(b, LANES[i]), true)) {
            return false;
        }
    }
    return true;
}

static void test_loop(void) {
    static Hit hits[MAX_HITS];
    Run plain, leveled;
    compose_ok(knight(NULL, NULL, false), &plain);
    compose_ok(knight("mp", "f", false), &leveled);

    /* The same piece, written at other levels. */
    cJSON *a = cJSON_Parse(plain.response.plan_json);
    cJSON *b = cJSON_Parse(leveled.response.plan_json);
    assert(a && b && same_lanes(a, b));
    cJSON_Delete(a);
    cJSON_Delete(b);

    size_t count = hits_of(leveled.response.midi, leveled.response.midi_size, hits);
    assert(all_in(hits, count, 0, 20, 64) && all_in(hits, count, 20, 28, 96) && all_in(hits, count, 28, 1e9, 64));
    size_t plain_count = hits_of(plain.response.midi, plain.response.midi_size, hits);
    assert(all_in(hits, plain_count, 0, 1e9, 64));
    assert(leveled.response.musicxml && strstr(leveled.response.musicxml, "<mp/>") && strstr(leveled.response.musicxml, "<f/>"));
    assert(!strstr(plain.response.musicxml, "<mp/>") && !strstr(plain.response.musicxml, "<f/>"));

    /* The rows. */
    const cJSON *rows = loop_rows(leveled.document);
    assert(cJSON_IsArray(rows));
    assert(strcmp(dynamic_of(rows, "a"), "mp") == 0 && strcmp(dynamic_of(rows, "c"), "f") == 0);
    assert(!dynamic_of(rows, "b") && !dynamic_of(rows, "t") && !dynamic_of(rows, "r"));
    assert(!dynamic_of(loop_rows(plain.document), "a"));
    release(&plain);
    release(&leveled);
}

/* In a section written with accents the accented notes sound 36 above its level, at most 127. */
static void test_accents(void) {
    static Hit hits[MAX_HITS];
    Run run;
    compose_ok(knight("mp", "f", true), &run);
    size_t count = hits_of(run.response.midi, run.response.midi_size, hits);
    assert(any_in(hits, count, 20, 28, 127) && any_in(hits, count, 20, 28, 96));
    assert(all_in(hits, count, 0, 20, 64) && all_in(hits, count, 28, 1e9, 64));
    release(&run);
}

static void test_refused(void) {
    Run run;
    cJSON *piece = knight("loud", NULL, false);
    UrsatzStatus status = compose(piece, &run);
    assert(status == URSATZ_ERR_REQUEST);
    assert(strcmp(run.response.error.path, "/request/sections/0/dynamic") == 0);
    assert(strstr(run.response.error.message, "dynamic must be pp, p, mp, mf, f or ff"));
    release(&run);
}

/* An overlay of a form with sizes: the section plays at its level. */
static void test_overlay(void) {
    static Hit hits[MAX_HITS];
    cJSON *piece = cJSON_CreateObject();
    cJSON *sections = cJSON_CreateArray();
    cJSON *overlay = cJSON_CreateObject();
    assert(piece && sections && overlay);
    assert(cJSON_AddStringToObject(piece, "schema", "ursatz-piece-request") && cJSON_AddNumberToObject(piece, "schema_version", 2));
    assert(cJSON_AddStringToObject(piece, "form", "rounded-binary") && cJSON_AddStringToObject(piece, "key", "C") && cJSON_AddStringToObject(piece, "mode", "major"));
    assert(cJSON_AddStringToObject(piece, "meter", "4/4") && cJSON_AddNullToObject(piece, "motive") && cJSON_AddNumberToObject(piece, "bars", 16));
    assert(cJSON_AddStringToObject(overlay, "name", "B") && cJSON_AddStringToObject(overlay, "dynamic", "ff"));
    assert(cJSON_AddItemToArray(sections, overlay) && cJSON_AddItemToObject(piece, "sections", sections));
    Run run;
    compose_ok(piece, &run);
    size_t count = hits_of(run.response.midi, run.response.midi_size, hits);
    assert(any_in(hits, count, 0, 1e9, 112) && any_in(hits, count, 0, 1e9, 64));
    assert(strstr(run.response.musicxml, "<ff/>"));
    const cJSON *rows = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(run.document, "versions"), "piece"), "sections");
    assert(cJSON_IsArray(rows) && strcmp(dynamic_of(rows, "B"), "ff") == 0 && !dynamic_of(rows, "A"));
    release(&run);
}

static void test_vocabulary(void) {
    static const char *const NAMES[] = {"pp", "p", "mp", "mf", "f", "ff"};
    ComposerResponse response;
    assert(composer_api_vocabulary(test_context(), &response) == URSATZ_OK);
    cJSON *vocabulary = cJSON_Parse(response.json);
    assert(vocabulary);
    const cJSON *dynamics = cJSON_GetObjectItemCaseSensitive(vocabulary, "dynamics");
    assert(cJSON_IsArray(dynamics) && cJSON_GetArraySize(dynamics) == 6);
    for (int i = 0; i < 6; i++) {
        assert(strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(dynamics, i), "name")->valuestring, NAMES[i]) == 0);
    }
    cJSON_Delete(vocabulary);
    composer_response_destroy(&response);
}

int main(void) {
    test_loop();
    test_accents();
    test_refused();
    test_overlay();
    test_vocabulary();
    printf("ok\n");
    return 0;
}
