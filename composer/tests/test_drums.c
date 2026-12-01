#include <assert.h>
#include <math.h>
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
 * The drums (R-823): the knight theme with `lines.drums` of omt.pattern.rock-beat at seed 1 has, in bars 1 to 7, the kick on 0 and 1/2 of each bar, the snare on
 * 1/4 and 3/4 and a closed hat on every eighth, and in bar 8 the fill; its MIDI has a piano part and a drums part on channel 9, and with the horn band the Drums
 * part plays them; the triple backbeat on a 3/4 theme and the compound rock beat on a 6/8 theme; a 4/4 groove on a 3/4 theme is refused; the melody is unchanged.
 */

#define KNIGHT COMPOSER_FIXTURE_DIR "/lines/knight.json"

typedef struct {
    double on, duration;
    int midi;
} N;

#define MAX_NOTES 512

static double rational(const cJSON *item) {
    return test_json_member(item, "num")->valuedouble / test_json_member(item, "den")->valuedouble;
}

/* The notes of the plan's spans of a lane (and voice, or -1 for any), in time order. */
static size_t collect(const cJSON *plan, const char *section, const char *lane, int voice, N *out) {
    size_t count = 0;
    const cJSON *span;
    cJSON_ArrayForEach(span, test_json_member(plan, section)) {
        const cJSON *composer = test_json_member(span, "composer");
        if (strcmp(test_json_member(composer, "lane")->valuestring, lane) != 0 ||
            (voice >= 0 && test_json_member(composer, "voice")->valueint != voice)) {
            continue;
        }
        double start = rational(test_json_member(test_json_member(span, "span"), "start"));
        const cJSON *note;
        cJSON_ArrayForEach(note, test_json_member(test_json_member(composer, "payload"), "notes")) {
            assert(count < MAX_NOTES);
            out[count++] = (N){start + rational(test_json_member(note, "offset")), rational(test_json_member(note, "duration")),
                               test_json_member(note, "midi_pitch")->valueint};
        }
    }
    for (size_t i = 1; i < count; i++) {
        for (size_t j = i; j > 0 && out[j - 1].on > out[j].on; j--) {
            N swap = out[j];
            out[j] = out[j - 1];
            out[j - 1] = swap;
        }
    }
    return count;
}

/* The notes that start before `end`. */
static size_t trim(N *notes, size_t count, double end) {
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on < end - 1e-9) {
            notes[kept++] = notes[i];
        }
    }
    return kept;
}

static const char *base_request = NULL; /* a theme request text, NULL for the knight fixture */

static char *request_text(unsigned seed, const char *lines) {
    char *text = base_request != NULL ? strdup(base_request) : test_must_read_file(KNIGHT, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request && cJSON_AddNumberToObject(request, "seed", seed) && cJSON_AddBoolToObject(request, "midi", true));
    if (lines != NULL) {
        cJSON *parsed = cJSON_Parse(lines);
        assert(parsed && cJSON_AddItemToObject(request, "lines", parsed));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    return printed;
}

typedef struct {
    ComposerResponse response;
    cJSON *plan;
    cJSON *document;
    N melody[MAX_NOTES], bass[MAX_NOTES], drums[MAX_NOTES];
    size_t melody_count, bass_count, drum_count;
    double end;
} Result;

static void compose(unsigned seed, const char *lines, Result *out) {
    char *request = request_text(seed, lines);
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &out->response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "theme: %s at %s\n", out->response.error.message, out->response.error.path);
    }
    assert(status == URSATZ_OK);
    out->plan = cJSON_Parse(out->response.plan_json);
    out->document = cJSON_Parse(out->response.json);
    /* the theme is the first section of the form: the material the plan carries after it is not part of the piece */
    const cJSON *section = cJSON_GetArrayItem(test_json_member(test_json_member(out->plan, "form"), "children"), 0);
    double end = rational(test_json_member(test_json_member(section, "span"), "end"));
    out->melody_count = trim(out->melody, collect(out->plan, "melody", "melody", -1, out->melody), end);
    out->bass_count = trim(out->bass, collect(out->plan, "texture", "bass", -1, out->bass), end);
    out->end = end;
    out->drum_count = 0;
    for (int voice = 41; voice < 49; voice++) {
        N notes[MAX_NOTES];
        size_t n = trim(notes, collect(out->plan, "texture", "inner_voice", voice, notes), end);
        for (size_t i = 0; i < n; i++) {
            out->drums[out->drum_count++] = notes[i];
        }
    }
    free(request);
}

static void release(Result *result) {
    cJSON_Delete(result->plan);
    cJSON_Delete(result->document);
    composer_response_destroy(&result->response);
}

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

static size_t count_at(const Result *r, int key, double on) {
    size_t n = 0;
    for (size_t i = 0; i < r->drum_count; i++) {
        n += r->drums[i].midi == key && fabs(r->drums[i].on - on) < 1e-9 && fabs(r->drums[i].duration - 0.125) < 1e-9;
    }
    return n;
}

static size_t count_of(const Result *r, int key) {
    size_t n = 0;
    for (size_t i = 0; i < r->drum_count; i++) {
        n += r->drums[i].midi == key;
    }
    return n;
}

static void test_rock_beat(void) {
    Result plain, rock;
    compose(1, NULL, &plain);
    compose(1, "{\"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}", &rock);
    assert(plain.drum_count == 0 && rock.drum_count > 0);
    for (int bar = 0; bar < 7; bar++) {
        assert(count_at(&rock, 36, bar) == 1 && count_at(&rock, 36, bar + 0.5) == 1 && count_at(&rock, 38, bar + 0.25) == 1 && count_at(&rock, 38, bar + 0.75) == 1);
        for (int i = 0; i < 8; i++) {
            assert(count_at(&rock, 42, bar + i / 8.0) == 1);
        }
    }
    /* bar 8: the fill: kick 0 and 1/2, snare 1/4, 1/2 and 5/8, high tom 3/4, floor tom 7/8, and no hat */
    assert(count_at(&rock, 36, 7) == 1 && count_at(&rock, 36, 7.5) == 1 && count_at(&rock, 38, 7.25) == 1 && count_at(&rock, 38, 7.5) == 1 &&
           count_at(&rock, 38, 7.625) == 1 && count_at(&rock, 50, 7.75) == 1 && count_at(&rock, 41, 7.875) == 1);
    assert(count_of(&rock, 42) == 56 && count_of(&rock, 36) == 16 && count_of(&rock, 38) == 17 && count_of(&rock, 50) == 1 && count_of(&rock, 41) == 1);
    /* the melody is unchanged */
    assert(plain.melody_count == rock.melody_count);
    for (size_t i = 0; i < plain.melody_count; i++) {
        assert(plain.melody[i].on == rock.melody[i].on && plain.melody[i].midi == rock.melody[i].midi);
    }
    const cJSON *table = test_json_member(rock.plan, "lines");
    assert(cJSON_GetArraySize(table) == 5);
    const cJSON *kick = cJSON_GetArrayItem(table, 0);
    assert(test_json_member(kick, "voice")->valueint == 41 && strcmp(test_json_member(kick, "role")->valuestring, "drums") == 0 &&
           strcmp(test_json_member(kick, "name")->valuestring, "kick") == 0);
    const cJSON *report = test_json_member(cJSON_GetArrayItem(test_json_member(rock.document, "lines"), 0), "drums");
    assert(test_json_member(report, "bars")->valueint == 8 && (size_t)test_json_member(report, "notes")->valueint == rock.drum_count);
    /* the MIDI: a piano part and a drums part, the drums on channel 9 */
    Track tracks[8];
    size_t count = scan(rock.response.midi, rock.response.midi_size, tracks, 8);
    assert(count == 3 && strcmp(tracks[1].name, "Piano") == 0 && strcmp(tracks[2].name, "Drum kit") == 0);
    assert(tracks[2].sounds[9] && tracks[2].note_ons == rock.drum_count && tracks[2].changed[9] && tracks[2].programs[9] == 0);
    for (int c = 0; c < 16; c++) {
        assert(c == 9 || !tracks[2].sounds[c]);
        assert(c != 9 || !tracks[1].sounds[c]);
    }
    char *request = request_text(1, "{\"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}");
    test_write_text("api_theme_request_drums.json", request);
    test_write_text("api_theme_response_drums.json", rock.response.json);
    free(request);
    release(&plain);
    release(&rock);
}

static void test_horn_band_drums(void) {
    Result band;
    char *text = test_must_read_file(KNIGHT, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(cJSON_AddNumberToObject(request, "seed", 1) && cJSON_AddBoolToObject(request, "midi", true));
    assert(cJSON_AddItemToObject(request, "lines", cJSON_Parse("{\"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}")));
    assert(cJSON_AddItemToObject(request, "arrangement", cJSON_Parse("{\"ensemble\": \"general-midi.instrument.horn-band\"}")));
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    memset(&band, 0, sizeof(band));
    assert(composer_api_theme(test_context(), printed, NULL, &band.response) == URSATZ_OK);
    Track tracks[8];
    size_t count = scan(band.response.midi, band.response.midi_size, tracks, 8);
    assert(count == 5 && strcmp(tracks[1].name, "Trumpets") == 0 && strcmp(tracks[4].name, "Drums") == 0); /* the Horns have no line to play */
    assert(tracks[4].sounds[9] && tracks[4].changed[9]);
    composer_response_destroy(&band.response);
    free(printed);
}

static void test_other_meters(void) {
    /* the waltz: 3/4 */
    base_request = "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"major\", \"meter\": \"3/4\","
                   " \"bars\": 8, \"cadence\": \"PAC\", \"motives\": [{\"id\": \"A\", \"form\": \"full\", \"degrees\": \"1:q 3:q 5:q 4:h 2:q\", \"pickup\": \"0\", \"role\": \"melodic\"}],"
                   " \"slots\": {\"basic\": \"A\"}, \"accompaniment\": {\"pattern\": \"block\"}}";
    Result waltz;
    compose(1, "{\"drums\": {\"groove\": \"omt.pattern.triple-backbeat\"}}", &waltz);
    for (int bar = 0; bar < 8; bar++) {
        double start = bar * 0.75;
        assert(count_at(&waltz, 36, start) == 1 && count_at(&waltz, 38, start + 0.5) == 1);
        for (int i = 0; i < 6; i++) {
            assert(count_at(&waltz, 42, start + i / 8.0) == 1);
        }
    }
    assert(count_of(&waltz, 36) == 8 && count_of(&waltz, 38) == 8 && count_of(&waltz, 42) == 48);
    release(&waltz);
    /* a 4/4 groove on a 3/4 theme is refused */
    char *request = request_text(1, "{\"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}");
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
    assert(status == URSATZ_ERR_REQUEST && strcmp(response.error.path, "/lines/drums/groove") == 0 &&
           strstr(response.error.message, "the groove is 4/4; the theme is 3/4") != NULL);
    composer_response_destroy(&response);
    free(request);
    /* the compound meter: 6/8 */
    base_request = "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"minor\", \"meter\": \"6/8\","
                   " \"bars\": 8, \"cadence\": \"PAC\", \"motives\": [{\"id\": \"A\", \"form\": \"full\", \"degrees\": \"1:q. 3:e 2:e 1:e 5:q. 5:q.\", \"pickup\": \"0\", \"role\": \"melodic\"}],"
                   " \"slots\": {\"basic\": \"A\"}, \"accompaniment\": {\"pattern\": \"arpeggiated\"}}";
    Result compound;
    compose(1, "{\"drums\": {\"groove\": \"omt.pattern.compound-rock-beat\"}}", &compound);
    for (int bar = 0; bar < 8; bar++) {
        double start = bar * 0.75;
        assert(count_at(&compound, 36, start) == 1 && count_at(&compound, 38, start + 0.375) == 1);
        for (int i = 0; i < 6; i++) {
            assert(count_at(&compound, 42, start + i / 8.0) == 1);
        }
    }
    release(&compound);
    base_request = NULL;
}

static void expect_refused(const char *lines, const char *path, const char *message_part) {
    char *request = request_text(1, lines);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || strstr(response.error.message, message_part) == NULL) {
        fprintf(stderr, "%s: status %d, path '%s', message '%s'\n", lines, (int)status, response.error.path, response.error.message);
        assert(false);
    }
    composer_response_destroy(&response);
    free(request);
}

static void test_refusals(void) {
    expect_refused("{\"drums\": 5}", "/lines/drums", "null or");
    expect_refused("{\"drums\": {}}", "/lines/drums/groove", "K11 groove");
    expect_refused("{\"drums\": {\"groove\": \"omt.pattern.none\"}}", "/lines/drums/groove", "no groove 'omt.pattern.none'");
    expect_refused("{\"drums\": {\"groove\": \"michelle.pattern.octave-pulse\"}}", "/lines/drums/groove", "no groove");
    expect_refused("{\"drums\": {\"groove\": \"omt.pattern.rock-beat\", \"x\": 1}}", "/lines/drums/x", "takes groove");
}

int main(void) {
    test_rock_beat();
    test_horn_band_drums();
    test_other_meters();
    test_refusals();
    puts("test_drums: all tests passed");
    return 0;
}
