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
 * The request member `keyboard` and the response member `playability` (R-833, API 4.16): the theme fixture keyboard/theme-block.json and the piece
 * fixture keyboard/ternary-alberti.json at seed 1. A theme takes about 5 s to compose, so the theme is composed once and its other choices are exports
 * of its plan; the piece composes in under a second.
 *   - the theme with `keyboard {}` reads as {fit, pattern}: `playability` is [], its MIDI holds controller 64 and its plan file the choices;
 *   - an export of its plan with {lines, none} lists hand_stretch findings, each with a filled message and a rational beat, and writes no pedal;
 *     the other words are written as given; a plan without the member renders with no pedal and no `playability`, and an export that leaves
 *     `keyboard` out keeps the plan's own choices (the bytes of the theme's MIDI);
 *   - the ternary piece with {pedal: chords} has `playability` [] and a pedal, with {} (Alberti asks for none) no pedal; without the member, or
 *     with null, it has no `playability`, no plan member and the same bytes; an export of its plan with {lines, none} lists findings;
 *   - every refusal of the member, on the theme, the piece and the export.
 * The requests and responses are written beside the test, for the schema test.
 */

#define THEME_FIXTURE COMPOSER_FIXTURE_DIR "/keyboard/theme-block.json"
#define PIECE_FIXTURE COMPOSER_FIXTURE_DIR "/keyboard/ternary-alberti.json"

/* The fixture as a request: a theme (the seed beside the members) or a piece (wrapped, with the seed), MIDI on, with `keyboard` (JSON text, NULL for none). */
static char *make_request(bool piece, const char *keyboard) {
    char *text = test_must_read_file(piece ? PIECE_FIXTURE : THEME_FIXTURE, NULL);
    cJSON *body = cJSON_Parse(text);
    free(text);
    assert(body != NULL);
    cJSON *request = body;
    if (piece) {
        request = cJSON_CreateObject();
        assert(request && cJSON_AddItemToObject(request, "request", body));
    }
    assert(cJSON_AddNumberToObject(request, "seed", 1) && cJSON_AddBoolToObject(request, "midi", true) && cJSON_AddFalseToObject(request, "check"));
    if (keyboard != NULL) {
        cJSON *parsed = cJSON_Parse(keyboard);
        assert(parsed != NULL && cJSON_AddItemToObject(piece ? body : request, "keyboard", parsed));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    return printed;
}

static void run(bool piece, const char *request, ComposerResponse *response) {
    UrsatzStatus status = piece ? composer_api_piece(test_context(), request, NULL, response) : composer_api_theme(test_context(), request, NULL, response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "%s: %s at %s\n", piece ? "piece" : "theme", response->error.message, response->error.path);
    }
    assert(status == URSATZ_OK);
}

/* Controller 64 messages in a MIDI file: those with value 127 and those with value 0. */
static void count_pedal_messages(const unsigned char *data, size_t size, size_t *down, size_t *up) {
    *down = *up = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        if ((data[i] & 0xF0) == 0xB0 && data[i + 1] == 0x40) {
            *down += data[i + 2] == 0x7F ? 1 : 0;
            *up += data[i + 2] == 0x00 ? 1 : 0;
        }
    }
}

/* The response's `playability` array; asserts it is there. */
static const cJSON *playability_of(const cJSON *document) {
    const cJSON *found = test_json_member(document, "playability");
    assert(cJSON_IsArray(found));
    return found;
}

/* Every finding names its part, a K13 code, a bar, a rational beat, a staff and a message with no placeholder left. Returns how many have `rule`. */
static size_t check_findings(const cJSON *findings, const char *rule) {
    size_t matching = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, findings) {
        const cJSON *code = test_json_member(item, "rule");
        assert(cJSON_IsString(code) && cJSON_IsString(test_json_member(item, "part")) && cJSON_IsNumber(test_json_member(item, "bar")));
        const cJSON *beat = test_json_member(item, "beat");
        assert(cJSON_IsNumber(test_json_member(beat, "numerator")) && test_json_member(beat, "denominator")->valueint >= 1);
        assert(test_json_member(item, "staff")->valueint >= 1);
        const cJSON *message = test_json_member(item, "message");
        assert(cJSON_IsString(message) && message->valuestring[0] != '\0' && strchr(message->valuestring, '{') == NULL);
        matching += strcmp(code->valuestring, rule) == 0 ? 1 : 0;
    }
    return matching;
}

static void expect_plan_keyboard(const char *plan_json, const char *hands, const char *pedal) {
    cJSON *plan = cJSON_Parse(plan_json);
    assert(plan != NULL);
    const cJSON *keyboard = test_json_member(plan, "keyboard");
    assert(cJSON_IsObject(keyboard) && strcmp(test_json_member(keyboard, "hands")->valuestring, hands) == 0 &&
           strcmp(test_json_member(keyboard, "pedal")->valuestring, pedal) == 0);
    cJSON_Delete(plan);
}

/* An export of `plan_json` with `keyboard` (JSON text, NULL for none) and MIDI, and with the plan file when `plan_file`. */
static void export_plan(const char *plan_json, const char *keyboard, bool plan_file, ComposerResponse *response) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "plan", cJSON_Parse(plan_json)) && cJSON_AddBoolToObject(request, "midi", true) &&
           cJSON_AddBoolToObject(request, "plan_file", plan_file));
    if (keyboard != NULL) {
        cJSON *parsed = cJSON_Parse(keyboard);
        assert(parsed && cJSON_AddItemToObject(request, "keyboard", parsed));
    }
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(text);
    UrsatzStatus status = composer_api_export(test_context(), text, NULL, response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "export: %s at %s\n", response->error.message, response->error.path);
    }
    assert(status == URSATZ_OK);
    free(text);
}

/* The plan file of `plan_json` without its keyboard member. */
static char *plan_without_keyboard(const char *plan_json) {
    cJSON *plan = cJSON_Parse(plan_json);
    assert(plan != NULL && test_json_member(plan, "keyboard") != NULL);
    cJSON_DeleteItemFromObjectCaseSensitive(plan, "keyboard");
    char *text = cJSON_PrintUnformatted(plan);
    cJSON_Delete(plan);
    assert(text);
    return text;
}

/* One theme run (about 5 s) keeps this test in the fast set: the other choices are exports of its plan. */
static void test_theme(void) {
    size_t down, up;

    /* keyboard {}: the defaults, fit and pattern; the block pattern asks for a pedal on each chord, and nothing is unplayable */
    char *request = make_request(false, "{}");
    ComposerResponse response;
    run(false, request, &response);
    cJSON *document = cJSON_Parse(response.json);
    assert(cJSON_GetArraySize(playability_of(document)) == 0);
    count_pedal_messages(response.midi, response.midi_size, &down, &up);
    assert(down > 0 && up > 0);
    expect_plan_keyboard(response.plan_json, "fit", "pattern");
    test_write_text("api_theme_request_keyboard.json", request);
    test_write_text("api_theme_response_keyboard.json", response.json);
    cJSON_Delete(document);
    free(request);

    /* {lines, none}: the hands stay where the scoring puts them, so a hand is stretched; no pedal */
    ComposerResponse exported;
    export_plan(response.plan_json, "{\"hands\": \"lines\", \"pedal\": \"none\"}", true, &exported);
    document = cJSON_Parse(exported.json);
    const cJSON *findings = playability_of(document);
    assert(cJSON_GetArraySize(findings) > 0 && check_findings(findings, "hand_stretch") > 0);
    count_pedal_messages(exported.midi, exported.midi_size, &down, &up);
    assert(down == 0 && up == 0);
    expect_plan_keyboard(exported.plan_json, "lines", "none");
    cJSON_Delete(document);
    composer_response_destroy(&exported);

    /* the other words read as written */
    export_plan(response.plan_json, "{\"pedal\": \"chords\"}", true, &exported);
    expect_plan_keyboard(exported.plan_json, "fit", "chords");
    composer_response_destroy(&exported);
    export_plan(response.plan_json, "{\"hands\": \"lines\"}", true, &exported);
    expect_plan_keyboard(exported.plan_json, "lines", "pattern");
    composer_response_destroy(&exported);

    /* a plan without the member renders as it always did: no pedal; an export without the member keeps the plan's own */
    char *bare = plan_without_keyboard(response.plan_json);
    export_plan(bare, NULL, false, &exported);
    document = cJSON_Parse(exported.json);
    assert(test_json_member(document, "playability") == NULL);
    count_pedal_messages(exported.midi, exported.midi_size, &down, &up);
    assert(down == 0 && up == 0);
    cJSON_Delete(document);
    composer_response_destroy(&exported);
    free(bare);
    export_plan(response.plan_json, NULL, false, &exported);
    count_pedal_messages(exported.midi, exported.midi_size, &down, &up);
    assert(down > 0 && up > 0);
    assert(exported.midi_size == response.midi_size && memcmp(exported.midi, response.midi, response.midi_size) == 0);
    composer_response_destroy(&exported);
    composer_response_destroy(&response);
}

static void test_piece_and_export(void) {
    size_t down, up;
    char *request = make_request(true, "{\"pedal\": \"chords\"}");
    ComposerResponse response;
    run(true, request, &response);
    cJSON *document = cJSON_Parse(response.json);
    assert(cJSON_GetArraySize(playability_of(document)) == 0);
    count_pedal_messages(response.midi, response.midi_size, &down, &up);
    assert(down > 0 && up > 0);
    expect_plan_keyboard(response.plan_json, "fit", "chords");
    test_write_text("api_piece_request_keyboard.json", request);
    test_write_text("api_piece_response_keyboard.json", response.json);
    cJSON_Delete(document);
    free(request);

    /* the pattern pedal: an Alberti bass asks for none, so the same piece has no marking */
    ComposerResponse other;
    request = make_request(true, "{}");
    run(true, request, &other);
    count_pedal_messages(other.midi, other.midi_size, &down, &up);
    assert(down == 0 && up == 0);
    document = cJSON_Parse(other.json);
    assert(cJSON_GetArraySize(playability_of(document)) == 0);
    cJSON_Delete(document);
    expect_plan_keyboard(other.plan_json, "fit", "pattern");
    composer_response_destroy(&other);
    free(request);

    /* without keyboard, and with null: no playability, no plan member, no pedal, the same bytes */
    ComposerResponse bare;
    request = make_request(true, NULL);
    run(true, request, &bare);
    document = cJSON_Parse(bare.json);
    assert(test_json_member(document, "playability") == NULL && strstr(bare.plan_json, "\"keyboard\"") == NULL);
    cJSON_Delete(document);
    count_pedal_messages(bare.midi, bare.midi_size, &down, &up);
    assert(down == 0 && up == 0);
    free(request);
    request = make_request(true, "null");
    run(true, request, &other);
    assert(other.midi_size == bare.midi_size && memcmp(other.midi, bare.midi, bare.midi_size) == 0);
    assert(strstr(other.json, "\"playability\"") == NULL && strstr(other.plan_json, "\"keyboard\"") == NULL);
    composer_response_destroy(&other);
    composer_response_destroy(&bare);
    free(request);

    /* an export of the plan with {lines, none}: the Alberti bass reaches over one hand */
    ComposerResponse exported;
    export_plan(response.plan_json, "{\"hands\": \"lines\", \"pedal\": \"none\"}", false, &exported);
    document = cJSON_Parse(exported.json);
    const cJSON *findings = playability_of(document);
    assert(cJSON_GetArraySize(findings) > 0);
    check_findings(findings, "hand_stretch");
    count_pedal_messages(exported.midi, exported.midi_size, &down, &up);
    assert(down == 0 && up == 0);
    test_write_text("api_export_response_keyboard.json", exported.json);
    cJSON_Delete(document);
    composer_response_destroy(&exported);

    /* keyboard left out: the plan's own choices (fit, chords) are written, and there is no playability */
    export_plan(response.plan_json, NULL, false, &exported);
    document = cJSON_Parse(exported.json);
    assert(test_json_member(document, "playability") == NULL);
    count_pedal_messages(exported.midi, exported.midi_size, &down, &up);
    assert(down > 0 && up > 0);
    cJSON_Delete(document);
    composer_response_destroy(&exported);
    composer_response_destroy(&response);
}

static void expect_refused(bool piece, const char *keyboard, const char *path, const char *message_part) {
    char *request = make_request(piece, keyboard);
    ComposerResponse response;
    UrsatzStatus status = piece ? composer_api_piece(test_context(), request, NULL, &response) : composer_api_theme(test_context(), request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || strstr(response.error.message, message_part) == NULL) {
        fprintf(stderr, "%s: status %d, path '%s', message '%s'\n", keyboard, (int)status, response.error.path, response.error.message);
        assert(false);
    }
    composer_response_destroy(&response);
    free(request);
}

static void test_refusals(void) {
    expect_refused(false, "5", "/keyboard", "an object");
    expect_refused(false, "[]", "/keyboard", "an object");
    expect_refused(false, "{\"fingers\": 1}", "/keyboard", "takes hands and pedal");
    expect_refused(false, "{\"hands\": \"both\"}", "/keyboard/hands", "lines or fit");
    expect_refused(false, "{\"hands\": 4}", "/keyboard/hands", "lines or fit");
    expect_refused(false, "{\"pedal\": \"loud\"}", "/keyboard/pedal", "none, chords or pattern");
    expect_refused(false, "{\"pedal\": true}", "/keyboard/pedal", "none, chords or pattern");
    expect_refused(true, "{\"hands\": \"both\"}", "/request/keyboard/hands", "lines or fit");
    expect_refused(true, "{\"pedal\": \"loud\"}", "/request/keyboard/pedal", "none, chords or pattern");
    expect_refused(true, "7", "/request/keyboard", "an object");

    /* the export refuses at the same paths */
    char *piece = make_request(true, NULL);
    ComposerResponse made, response;
    run(true, piece, &made);
    cJSON *export_request = cJSON_CreateObject();
    assert(export_request && cJSON_AddItemToObject(export_request, "plan", cJSON_Parse(made.plan_json)) && cJSON_AddBoolToObject(export_request, "midi", true));
    assert(cJSON_AddItemToObject(export_request, "keyboard", cJSON_Parse("{\"pedal\": \"loud\"}")));
    char *text = cJSON_PrintUnformatted(export_request);
    assert(composer_api_export(test_context(), text, NULL, &response) == URSATZ_ERR_REQUEST);
    assert(strcmp(response.error.path, "/keyboard/pedal") == 0);
    composer_response_destroy(&response);
    free(text);
    cJSON_Delete(export_request);
    composer_response_destroy(&made);
    free(piece);
}

int main(void) {
    test_theme();
    test_piece_and_export();
    test_refusals();
    puts("test_keyboard: all tests passed");
    return 0;
}
