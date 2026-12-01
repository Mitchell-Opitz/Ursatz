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
 * The arrangement (R-819): the knight theme (fixtures/lines/knight.json) at seed 1 with the horn band gives a MIDI file of the
 * conductor and three tracks named Trumpets, Bass and Piano with program changes 56, 33 and 0 on three channels, a MusicXML of three
 * parts and a plan file with the scoring; the same request without an arrangement is the piano file it always was; an export of that plan
 * with `part` writes one track, with `parts` lists the three parts, with `realization` returns a realization of three parts; every
 * refusal of the member and of `part`. The requests and responses are written beside the test, for the schema test.
 */

#define KNIGHT COMPOSER_FIXTURE_DIR "/lines/knight.json"

typedef struct {
    char name[32];
    int programs[16];  /* the program of each program change, by channel */
    bool changed[16];  /* a program change on the channel */
    bool sounds[16];   /* a note-on on the channel */
    size_t note_ons;
} Track;

static unsigned long vlq(const unsigned char *data, size_t *at) {
    unsigned long value = 0;
    unsigned char byte;
    do {
        byte = data[(*at)++];
        value = (value << 7) | (byte & 0x7Fu);
    } while (byte & 0x80u);
    return value;
}

/* The tracks of an SMF without running status: the conductor first. Returns the track count (at most `max`). */
static size_t scan(const unsigned char *data, size_t size, Track *tracks, size_t max) {
    assert(size >= 14 && memcmp(data, "MThd", 4) == 0);
    size_t at = 14, count = 0;
    while (at + 8 <= size && count < max) {
        assert(memcmp(data + at, "MTrk", 4) == 0);
        size_t length = ((size_t)data[at + 4] << 24) | ((size_t)data[at + 5] << 16) | ((size_t)data[at + 6] << 8) | data[at + 7];
        size_t end = at + 8 + length, position = at + 8;
        Track *track = &tracks[count++];
        memset(track, 0, sizeof(*track));
        while (position < end) {
            vlq(data, &position);
            unsigned char status = data[position++];
            if (status == 0xFF) {
                unsigned char type = data[position++];
                unsigned long n = vlq(data, &position);
                if (type == 0x03 && n < sizeof(track->name) && track->name[0] == '\0') {
                    memcpy(track->name, data + position, n);
                    track->name[n] = '\0';
                }
                position += n;
            } else if ((status & 0xF0) == 0xC0) {
                track->programs[status & 0x0F] = data[position++];
                track->changed[status & 0x0F] = true;
            } else if ((status & 0xF0) == 0xD0) {
                position++;
            } else {
                if ((status & 0xF0) == 0x90 && data[position + 1] != 0) {
                    track->sounds[status & 0x0F] = true;
                    track->note_ons++;
                }
                position += 2;
            }
        }
        at = end;
    }
    return count;
}

static char *knight_request(unsigned seed, const char *arrangement) {
    char *text = test_must_read_file(KNIGHT, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request && cJSON_AddNumberToObject(request, "seed", seed) && cJSON_AddBoolToObject(request, "midi", true) &&
           cJSON_AddBoolToObject(request, "musicxml", true));
    if (arrangement != NULL) {
        cJSON *parsed = cJSON_Parse(arrangement);
        assert(parsed && cJSON_AddItemToObject(request, "arrangement", parsed));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    return printed;
}

static size_t count_of(const char *haystack, const char *needle) {
    size_t n = 0;
    for (const char *at = strstr(haystack, needle); at != NULL; at = strstr(at + strlen(needle), needle)) {
        n++;
    }
    return n;
}

/* The channel the track's notes sound on: the one channel with note-ons. */
static int channel_of(const Track *track) {
    int found = -1;
    for (int c = 0; c < 16; c++) {
        if (track->sounds[c]) {
            assert(found == -1); /* one channel a part */
            found = c;
        }
    }
    return found;
}

static char *run_theme(const char *request, ComposerResponse *response) {
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "theme: %s at %s\n", response->error.message, response->error.path);
    }
    assert(status == URSATZ_OK);
    return response->plan_json;
}

static void test_horn_band_theme(void) {
    char *request = knight_request(1, "{\"ensemble\": \"general-midi.instrument.horn-band\"}");
    ComposerResponse response;
    char *plan_json = run_theme(request, &response);
    Track tracks[8];
    size_t count = scan(response.midi, response.midi_size, tracks, 8);
    assert(count == 4); /* the conductor and three parts: the melody, the bass and the piano (chords and accompaniment) */
    assert(strcmp(tracks[1].name, "Trumpets") == 0 && strcmp(tracks[2].name, "Bass") == 0 && strcmp(tracks[3].name, "Piano") == 0);
    assert(tracks[1].programs[channel_of(&tracks[1])] == 56 && tracks[2].programs[channel_of(&tracks[2])] == 33 &&
           tracks[3].programs[channel_of(&tracks[3])] == 0);
    int channels[3] = {channel_of(&tracks[1]), channel_of(&tracks[2]), channel_of(&tracks[3])};
    assert(channels[0] != channels[1] && channels[1] != channels[2] && channels[0] != channels[2]);
    for (int i = 0; i < 3; i++) {
        assert(channels[i] >= 0 && channels[i] != 9 && tracks[i + 1].changed[channels[i]]);
    }
    assert(count_of(response.musicxml, "<score-part id=\"") == 3);
    assert(strstr(response.musicxml, "<part-name>Trumpets</part-name>") != NULL && strstr(response.musicxml, "<midi-program>57</midi-program>") != NULL);
    cJSON *plan = cJSON_Parse(plan_json);
    const cJSON *scoring = test_json_member(plan, "scoring");
    assert(scoring != NULL && strcmp(test_json_member(scoring, "ensemble")->valuestring, "general-midi.instrument.horn-band") == 0);
    cJSON_Delete(plan);
    test_write_text("api_theme_request_arranged.json", request);
    test_write_text("api_theme_response_arranged.json", response.json);

    /* the export of that plan: one part, the list of parts, the realization */
    cJSON *plan_object = cJSON_Parse(plan_json);
    cJSON *export_request = cJSON_CreateObject();
    assert(export_request && cJSON_AddItemToObject(export_request, "plan", plan_object) && cJSON_AddBoolToObject(export_request, "midi", true) &&
           cJSON_AddBoolToObject(export_request, "musicxml", true));
    char *whole_request = cJSON_PrintUnformatted(export_request);
    ComposerResponse whole;
    assert(composer_api_export(test_context(), whole_request, NULL, &whole) == URSATZ_OK);
    assert(whole.midi_size == response.midi_size && memcmp(whole.midi, response.midi, whole.midi_size) == 0); /* the plan carries its arrangement */
    composer_response_destroy(&whole);

    assert(cJSON_AddStringToObject(export_request, "part", "trumpets"));
    char *part_request = cJSON_PrintUnformatted(export_request);
    ComposerResponse part;
    assert(composer_api_export(test_context(), part_request, NULL, &part) == URSATZ_OK);
    Track one[4];
    assert(scan(part.midi, part.midi_size, one, 4) == 2 && strcmp(one[1].name, "Trumpets") == 0 && one[1].programs[channel_of(&one[1])] == 56);
    assert(count_of(part.musicxml, "<score-part id=\"") == 1);
    composer_response_destroy(&part);
    free(part_request);

    cJSON_DeleteItemFromObjectCaseSensitive(export_request, "part");
    assert(cJSON_AddBoolToObject(export_request, "parts", true) && cJSON_AddBoolToObject(export_request, "realization", true));
    char *listed_request = cJSON_PrintUnformatted(export_request);
    ComposerResponse listed;
    assert(composer_api_export(test_context(), listed_request, NULL, &listed) == URSATZ_OK);
    cJSON *document = cJSON_Parse(listed.json);
    const cJSON *parts = test_json_member(document, "parts");
    assert(cJSON_IsArray(parts) && cJSON_GetArraySize(parts) == 3);
    static const char *const IDS[3] = {"trumpets", "bass", "piano"};
    static const int PROGRAMS[3] = {56, 33, 0};
    for (int i = 0; i < 3; i++) {
        const cJSON *item = cJSON_GetArrayItem(parts, i);
        assert(strcmp(test_json_member(item, "id")->valuestring, IDS[i]) == 0 && test_json_member(item, "program")->valueint == PROGRAMS[i]);
        assert(cJSON_IsFalse(test_json_member(item, "percussion")));
        assert(strcmp(test_json_member(item, "name")->valuestring, i == 0 ? "Trumpets" : i == 1 ? "Bass" : "Piano") == 0);
    }
    const cJSON *realization = test_json_member(document, "realization");
    assert(cJSON_IsObject(realization) && count_of(listed.json, "\"instrument\":\"general-midi.instrument") >= 2);
    const cJSON *movement = cJSON_GetArrayItem(test_json_member(test_json_member(realization, "work"), "movements"), 0);
    assert(cJSON_GetArraySize(test_json_member(movement, "parts")) == 3);
    test_write_text("api_export_response_arranged.json", listed.json);
    cJSON_Delete(document);
    composer_response_destroy(&listed);
    free(listed_request);
    free(whole_request);
    cJSON_Delete(export_request);
    composer_response_destroy(&response);
    free(request);
}

static void test_without_arrangement(void) {
    char *request = knight_request(1, NULL);
    ComposerResponse first, second;
    run_theme(request, &first);
    run_theme(request, &second);
    Track tracks[4];
    assert(scan(first.midi, first.midi_size, tracks, 4) == 2 && strcmp(tracks[1].name, "Piano") == 0 && tracks[1].programs[0] == 0);
    assert(first.midi_size == second.midi_size && memcmp(first.midi, second.midi, first.midi_size) == 0);
    assert(strstr(first.plan_json, "\"scoring\"") == NULL && strstr(first.plan_json, "\"lines\"") == NULL);
    /* an arrangement of null is no arrangement */
    char *with_null = knight_request(1, "null");
    ComposerResponse nulled;
    run_theme(with_null, &nulled);
    assert(nulled.midi_size == first.midi_size && memcmp(nulled.midi, first.midi, first.midi_size) == 0);
    composer_response_destroy(&nulled);
    composer_response_destroy(&first);
    composer_response_destroy(&second);
    free(with_null);
    free(request);
}

static void test_parts_list_theme(void) {
    char *request = knight_request(
        1, "{\"parts\": [{\"id\": \"lead\", \"instrument\": \"general-midi.instrument.flute\", \"name\": \"Lead\", \"lines\": [\"melody\"]},"
           " {\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"bass\", \"accompaniment\"]}]}");
    ComposerResponse response;
    run_theme(request, &response);
    Track tracks[4];
    assert(scan(response.midi, response.midi_size, tracks, 4) == 3 && strcmp(tracks[1].name, "Lead") == 0 && strcmp(tracks[2].name, "Piano") == 0);
    assert(tracks[1].programs[channel_of(&tracks[1])] == 73);
    composer_response_destroy(&response);
    free(request);
    /* an assign moves the bass line to the flute */
    request = knight_request(
        1, "{\"parts\": [{\"id\": \"lead\", \"instrument\": \"general-midi.instrument.flute\", \"lines\": [\"melody\"]},"
           " {\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"accompaniment\"]}],"
           " \"assign\": [{\"line\": \"bass\", \"part\": \"lead\"}]}");
    run_theme(request, &response);
    assert(scan(response.midi, response.midi_size, tracks, 4) == 3);
    assert(strstr(response.plan_json, "\"assign\"") != NULL);
    composer_response_destroy(&response);
    free(request);
}

static void expect_refused(const char *arrangement, const char *path, const char *message_part) {
    char *request = knight_request(1, arrangement);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || strstr(response.error.message, message_part) == NULL) {
        fprintf(stderr, "%s: status %d, path '%s', message '%s'\n", arrangement, (int)status, response.error.path, response.error.message);
        assert(false);
    }
    composer_response_destroy(&response);
    free(request);
}

static void test_refusals(void) {
    expect_refused("5", "/arrangement", "an object");
    expect_refused("{}", "/arrangement", "ensemble or a list of parts");
    expect_refused("{\"ensemble\": \"x.instrument.y\", \"parts\": []}", "/arrangement", "not both");
    expect_refused("{\"ensemble\": \"x.instrument.y\"}", "/arrangement/ensemble", "no ensemble 'x.instrument.y'");
    expect_refused("{\"ensemble\": 4}", "/arrangement/ensemble", "ensemble id");
    expect_refused("{\"ensemble\": \"omt.instrument.solo-piano\", \"bands\": 1}", "/arrangement/bands", "takes ensemble, parts and assign");
    expect_refused("{\"parts\": []}", "/arrangement/parts", "1 to 16");
    expect_refused("{\"parts\": 4}", "/arrangement/parts", "1 to 16");
    expect_refused("{\"parts\": [4]}", "/arrangement/parts/0", "an object");
    expect_refused("{\"parts\": [{\"instrument\": \"omt.instrument.piano\", \"lines\": [\"melody\"]}]}", "/arrangement/parts/0/id", "id");
    expect_refused("{\"parts\": [{\"id\": \"Keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"melody\"]}]}", "/arrangement/parts/0/id", "lowercase");
    expect_refused("{\"parts\": [{\"id\": \"keys\", \"instrument\": \"omt.instrument.harp\", \"lines\": [\"melody\"]}]}", "/arrangement/parts/0/instrument",
                   "no instrument 'omt.instrument.harp'");
    expect_refused("{\"parts\": [{\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": []}]}", "/arrangement/parts/0/lines", "1 to 16");
    expect_refused("{\"parts\": [{\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"\"]}]}", "/arrangement/parts/0/lines/0", "non-empty");
    expect_refused("{\"parts\": [{\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"melody\"]},"
                   " {\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"bass\"]}]}",
                   "/arrangement/parts/1/id", "two parts have the id 'keys'");
    expect_refused("{\"parts\": [{\"id\": \"keys\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"melody\"], \"x\": 1}]}",
                   "/arrangement/parts/0/x", "takes");
    expect_refused("{\"ensemble\": \"general-midi.instrument.horn-band\", \"assign\": [{\"line\": \"bass\", \"part\": \"tuba\"}]}",
                   "/arrangement/assign/0/part", "no part 'tuba'");
    expect_refused("{\"ensemble\": \"general-midi.instrument.horn-band\", \"assign\": [{\"line\": \"\", \"part\": \"bass\"}]}", "/arrangement/assign/0/line",
                   "non-empty");
    expect_refused("{\"ensemble\": \"general-midi.instrument.horn-band\", \"assign\": 3}", "/arrangement/assign", "0 to 32");
    /* a line with no part: the plan has a melody, a bass and accompaniment lines, and this arrangement plays only the melody */
    char *request = knight_request(1, "{\"parts\": [{\"id\": \"lead\", \"instrument\": \"general-midi.instrument.flute\", \"lines\": [\"melody\"]}]}");
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
    assert(status == URSATZ_ERR_REQUEST && strcmp(response.error.path, "/midi") == 0 && strstr(response.error.message, "has no part") != NULL);
    composer_response_destroy(&response);
    free(request);
}

static void test_export_part_refusals(void) {
    char *request = knight_request(1, "{\"ensemble\": \"general-midi.instrument.horn-band\"}");
    ComposerResponse response;
    char *plan_json = run_theme(request, &response);
    cJSON *export_request = cJSON_CreateObject();
    assert(cJSON_AddItemToObject(export_request, "plan", cJSON_Parse(plan_json)) && cJSON_AddBoolToObject(export_request, "midi", true) &&
           cJSON_AddStringToObject(export_request, "part", "horns"));
    char *text = cJSON_PrintUnformatted(export_request);
    ComposerResponse refused;
    assert(composer_api_export(test_context(), text, NULL, &refused) == URSATZ_ERR_REQUEST);
    assert(strcmp(refused.error.path, "/part") == 0 && strstr(refused.error.message, "no part 'horns'") != NULL); /* the horns have no line to play */
    composer_response_destroy(&refused);
    free(text);
    cJSON_DeleteItemFromObjectCaseSensitive(export_request, "part");
    assert(cJSON_AddNumberToObject(export_request, "part", 4));
    text = cJSON_PrintUnformatted(export_request);
    assert(composer_api_export(test_context(), text, NULL, &refused) == URSATZ_ERR_REQUEST && strcmp(refused.error.path, "/part") == 0);
    composer_response_destroy(&refused);
    free(text);
    /* an arrangement in the export request wins over the plan's and is kept by plan_file */
    cJSON_DeleteItemFromObjectCaseSensitive(export_request, "part");
    cJSON *arrangement = cJSON_Parse("{\"parts\": [{\"id\": \"all\", \"instrument\": \"omt.instrument.piano\", \"lines\": [\"melody\", \"bass\", \"accompaniment\"]}]}");
    assert(cJSON_AddItemToObject(export_request, "arrangement", arrangement) && cJSON_AddBoolToObject(export_request, "plan_file", true));
    text = cJSON_PrintUnformatted(export_request);
    ComposerResponse again;
    assert(composer_api_export(test_context(), text, NULL, &again) == URSATZ_OK);
    Track tracks[4];
    assert(scan(again.midi, again.midi_size, tracks, 4) == 2 && strcmp(tracks[1].name, "Piano") == 0);
    assert(again.plan_json != NULL && strstr(again.plan_json, "\"id\": \"all\"") != NULL && strstr(again.plan_json, "horn-band") == NULL);
    composer_response_destroy(&again);
    free(text);
    cJSON_Delete(export_request);
    composer_response_destroy(&response);
    free(request);
}

int main(void) {
    test_horn_band_theme();
    test_without_arrangement();
    test_parts_list_theme();
    test_refusals();
    test_export_part_refusals();
    puts("test_arrangement: all tests passed");
    return 0;
}
