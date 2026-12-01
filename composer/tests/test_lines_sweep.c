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
 * Gate 2 of P74 (R-826): the lines of themes on the prototype's four theme cases (fixtures/lines: the knight, the hornet, the waltz and the compound case) at seeds 1
 * to 10, one candidate each, and the band fixture. A seed counts when the theme composes at it; every case is pinned at 10 of 10 for each kind of line.
 *   - harmony below: each theme's thirds plus sixths over melody notes at least 0.50, each case's mean at least 0.70, no parallel fifths or octaves with the bass;
 *     above: each theme at least 0.55, each case's mean at least 0.75;
 *   - counter-melody below: rests at most 0.50 of the onsets in each theme, every note on a beat a unison, third, fifth or sixth with the melody (a beat is a
 *     quarter, a dotted quarter in 6/8), no parallel fifths or octaves with the melody or the bass; above: rests at most 0.15;
 *   - drums: the rock beat on the knight and the hornet, the triple backbeat on the waltz, the compound rock beat on the compound case: every bar but the last holds
 *     exactly the groove's hits, the last bar of the 4/4 cases the fill (the other two grooves have none);
 *   - layers: the chords and the arpeggio layers (the compound case has the chords layer alone: arpeggio-eight does not take 6/8) each sound in at least as many
 *     bars as the theme's own accompaniment does at that seed without `lines`, less one; the figured bass has at least as many notes as the bass without `lines`
 *     and the note of it on the first beat of a bar is that bar's bass note without `lines`;
 *   - the band: band.json composes at every seed; its MIDI file has 6 tracks (the conductor, Trumpets, Horns, Bass, Piano, Drums), the program changes 56, 60, 33 and 0 on
 *     four channels and 0 on channel 10, every drum note on channel 10 and nothing else there; its MusicXML 5 score parts, the Drums part unpitched.
 * Measured (seeds 1 to 10, the least and the mean): harmony below knight 0.68 (0.82), hornet 0.75 (0.88), waltz 0.67 (0.76), compound 0.57 (0.80); above 0.98 (0.99), 0.89 (0.94),
 * 0.96 (0.98), 0.67 (0.84); the counter-melody's rest share below 0.15 (0.23), 0.07 (0.20), 0.30 (0.32), 0.03 (0.08) and above 0.00 (0.01), 0.00 (0.05), 0.00 (0.02), 0.00 (0.01);
 * the drums 91, 91, 64 and 64 notes; the chords layer sounds in as many bars as the theme's own accompaniment in every theme. Wall time, five tests at once on 4 cores: knight
 * 47 s, hornet 1,099 s, waltz 163 s, compound 123 s, band 13 s, smoke 7 s.
 * Run with `smoke` for the knight at seed 1 (and the band at seed 1), with a case name (`knight`, `hornet`, `waltz`, `compound`) or `band` for that part alone, and with
 * `measure` for every part, printing the measures and counting the failed checks instead of stopping at the first. Measured on 4 cores (see the table at the end of the file).
 */

typedef struct {
    double on, duration;
    int midi;
} N;

#define MAX_NOTES 768

typedef struct {
    const char *name;
    const char *file;
    const char *groove;
    double bar;  /* the length of a bar in whole notes */
    double beat; /* the length of a beat */
    const char *layers;
} Case;

#define LAYERS_SIMPLE \
    "{\"layers\": [{\"pattern\": \"schoenberg.pattern.block\", \"layer\": \"chords\"}, " \
    "{\"pattern\": \"michelle.pattern.arpeggio-eight\", \"layer\": \"arpeggio\"}, \"michelle.pattern.octave-pulse\"]}"
#define LAYERS_COMPOUND "{\"layers\": [{\"pattern\": \"michelle.pattern.compound-oom-pah\", \"layer\": \"chords\"}, \"michelle.pattern.octave-pulse\"]}"

static const Case CASES[] = {
    {"knight", "knight.json", "omt.pattern.rock-beat", 1.0, 0.25, LAYERS_SIMPLE},
    {"hornet", "hornet.json", "omt.pattern.rock-beat", 1.0, 0.25, LAYERS_SIMPLE},
    {"waltz", "waltz.json", "omt.pattern.triple-backbeat", 0.75, 0.25, LAYERS_SIMPLE},
    {"compound", "compound.json", "omt.pattern.compound-rock-beat", 0.75, 0.375, LAYERS_COMPOUND},
};
#define CASE_COUNT (sizeof(CASES) / sizeof(CASES[0]))

static bool MEASURE = false;
static const char *g_case = "";
static unsigned g_seed = 0;
static int g_failures = 0;

/* A check that names the case and the seed it failed on; the measure run goes on and counts, the test stops. */
#define SWEEP_CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s seed %u: %s (line %d)\n", g_case, g_seed, #condition, __LINE__); \
            g_failures++; \
            if (!MEASURE) { \
                exit(1); \
            } \
        } \
    } while (0)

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

static size_t trim(N *notes, size_t count, double end) {
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on < end - 1e-9) {
            notes[kept++] = notes[i];
        }
    }
    return kept;
}

static bool sounding(const N *notes, size_t count, double at, int *midi) {
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on <= at + 1e-9 && at < notes[i].on + notes[i].duration - 1e-9) {
            *midi = notes[i].midi;
            return true;
        }
    }
    return false;
}

static int mod12(int value) {
    return ((value % 12) + 12) % 12;
}

static bool perfect(int a, int b) {
    return mod12(a - b) == 0 || mod12(a - b) == 7;
}

/* The request of a fixture with the seed and the members given (lines and arrangement as JSON text, NULL for none, the files asked for). */
static char *request_text(const char *file, unsigned seed, const char *lines, bool files) {
    char path[512];
    snprintf(path, sizeof(path), "%s/lines/%s", COMPOSER_FIXTURE_DIR, file);
    char *text = test_must_read_file(path, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request && cJSON_AddNumberToObject(request, "seed", seed));
    if (lines != NULL) {
        cJSON *parsed = cJSON_Parse(lines);
        assert(parsed);
        if (cJSON_GetObjectItemCaseSensitive(request, "lines") != NULL) {
            cJSON_DeleteItemFromObjectCaseSensitive(request, "lines");
        }
        assert(cJSON_AddItemToObject(request, "lines", parsed));
    }
    if (files) {
        assert(cJSON_AddBoolToObject(request, "midi", true) && cJSON_AddBoolToObject(request, "musicxml", true));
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
    N melody[MAX_NOTES], bass[MAX_NOTES];
    size_t melody_count, bass_count;
    double end;
    bool composed;
} Result;

/* Composes the case at the seed; composed is false when the theme is refused or cannot be composed. */
static void compose(const Case *c, unsigned seed, const char *lines, Result *out) {
    memset(out, 0, sizeof(*out));
    char *request = request_text(c->file, seed, lines, false);
    UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &out->response);
    free(request);
    if (status != URSATZ_OK) {
        if (MEASURE) {
            fprintf(stderr, "%s seed %u: %s at %s\n", c->name, seed, out->response.error.message, out->response.error.path);
        }
        composer_response_destroy(&out->response);
        return;
    }
    out->composed = true;
    out->plan = cJSON_Parse(out->response.plan_json);
    out->document = cJSON_Parse(out->response.json);
    const cJSON *section = cJSON_GetArrayItem(test_json_member(test_json_member(out->plan, "form"), "children"), 0);
    out->end = rational(test_json_member(test_json_member(section, "span"), "end"));
    out->melody_count = trim(out->melody, collect(out->plan, "melody", "melody", -1, out->melody), out->end);
    out->bass_count = trim(out->bass, collect(out->plan, "texture", "bass", -1, out->bass), out->end);
}

static void release(Result *result) {
    if (result->composed) {
        cJSON_Delete(result->plan);
        cJSON_Delete(result->document);
        composer_response_destroy(&result->response);
    }
}

static size_t voice_notes(const Result *r, int voice, N *out) {
    return trim(out, collect(r->plan, "texture", "inner_voice", voice, out), r->end);
}

/* No parallel fifths or octaves between the line and the reference notes: the same perfect interval to the reference twice in a row where the reference moves.
 * Two notes with a rest between them are not in a row. */
static bool no_parallels(const N *line, size_t line_count, const N *reference, size_t reference_count) {
    for (size_t i = 1; i < line_count; i++) {
        int r0, r1;
        if (line[i - 1].on + line[i - 1].duration < line[i].on - 1e-9) {
            continue;
        }
        if (sounding(reference, reference_count, line[i - 1].on, &r0) && sounding(reference, reference_count, line[i].on, &r1) && r0 != r1 &&
            perfect(r0, line[i - 1].midi) && perfect(r1, line[i].midi) && mod12(r0 - line[i - 1].midi) == mod12(r1 - line[i].midi)) {
            return false;
        }
    }
    return true;
}

typedef struct {
    int composed;
    double min, sum;
} Tally;

static void tally(Tally *t, double share) {
    t->min = t->composed == 0 || share < t->min ? share : t->min;
    t->sum += share;
    t->composed++;
}

static void report(const char *what, const Case *c, const Tally *t, int seeds) {
    if (MEASURE) {
        printf("%-8s %-22s composed %2d of %2d, min %.2f mean %.2f\n", c->name, what, t->composed, seeds, t->composed ? t->min : 0, t->composed ? t->sum / t->composed : 0);
    }
}

/* Harmony: the thirds and sixths over the melody notes. */
static void check_harmony(const Result *r, bool above, Tally *t) {
    const cJSON *report_json = test_json_member(cJSON_GetArrayItem(test_json_member(r->document, "lines"), 0), "harmony");
    double notes = test_json_member(report_json, "notes")->valuedouble;
    double share = (test_json_member(report_json, "thirds")->valuedouble + test_json_member(report_json, "sixths")->valuedouble) / notes;
    N line[MAX_NOTES];
    size_t count = voice_notes(r, 31, line);
    SWEEP_CHECK(count > 0);
    SWEEP_CHECK(share >= (above ? 0.55 : 0.50));
    SWEEP_CHECK(no_parallels(line, count, r->bass, r->bass_count));
    for (size_t i = 0; i < count; i++) {
        int melody;
        SWEEP_CHECK(!sounding(r->melody, r->melody_count, line[i].on, &melody) || (above ? melody < line[i].midi : melody > line[i].midi));
    }
    tally(t, share);
}

static bool on_beat(const Case *c, double on) {
    double units = on / c->beat;
    return fabs(units - round(units)) < 1e-9;
}

/* The counter-melody: the rests, the consonance on the beats, the parallels. */
static void check_counter(const Case *c, const Result *r, bool above, Tally *t) {
    const cJSON *counter = test_json_member(cJSON_GetArrayItem(test_json_member(r->document, "lines"), 0), "counter_melody");
    double rests = test_json_member(counter, "rests")->valuedouble / test_json_member(counter, "onsets")->valuedouble;
    SWEEP_CHECK(rests <= (above ? 0.15 : 0.50) + 1e-9);
    N line[MAX_NOTES];
    size_t count = voice_notes(r, 32, line);
    SWEEP_CHECK(count > 0);
    for (size_t i = 0; i < count; i++) {
        int melody;
        bool has_melody = sounding(r->melody, r->melody_count, line[i].on, &melody);
        if (has_melody) {
            SWEEP_CHECK(above ? melody < line[i].midi : melody > line[i].midi);
        }
        if (has_melody && on_beat(c, line[i].on)) {
            int interval = abs(melody - line[i].midi) % 12;
            SWEEP_CHECK(interval == 0 || interval == 3 || interval == 4 || interval == 7 || interval == 8 || interval == 9);
        }
    }
    SWEEP_CHECK(no_parallels(line, count, r->melody, r->melody_count));
    SWEEP_CHECK(no_parallels(line, count, r->bass, r->bass_count));
    tally(t, rests);
}

typedef struct {
    int key;
    double at; /* in whole notes from the start of the bar */
} Hit;

static size_t hits_in_bar(const N *drums, size_t count, double start, double bar, int key, double at) {
    size_t n = 0;
    for (size_t i = 0; i < count; i++) {
        n += drums[i].midi == key && fabs(drums[i].on - (start + at)) < 1e-9 && drums[i].on < start + bar - 1e-9;
    }
    return n;
}

static size_t notes_in_bar(const N *drums, size_t count, double start, double bar) {
    size_t n = 0;
    for (size_t i = 0; i < count; i++) {
        n += drums[i].on >= start - 1e-9 && drums[i].on < start + bar - 1e-9;
    }
    return n;
}

/* Every bar's hits are exactly the list: each there once and no other note in the bar. */
static void expect_bar(const N *drums, size_t count, double start, double bar, const Hit *hits, size_t hit_count) {
    SWEEP_CHECK(notes_in_bar(drums, count, start, bar) == hit_count);
    for (size_t i = 0; i < hit_count; i++) {
        SWEEP_CHECK(hits_in_bar(drums, count, start, bar, hits[i].key, hits[i].at) == 1);
    }
}

/* The drums: the groove of the case in every bar, the fill in the last bar of the knight. */
static void check_drums(const Case *c, const Result *r, Tally *t) {
    static const Hit ROCK[] = {{36, 0}, {36, 0.5}, {38, 0.25}, {38, 0.75}, {42, 0}, {42, 0.125}, {42, 0.25}, {42, 0.375}, {42, 0.5}, {42, 0.625}, {42, 0.75}, {42, 0.875}};
    static const Hit FILL[] = {{36, 0}, {36, 0.5}, {38, 0.25}, {38, 0.5}, {38, 0.625}, {50, 0.75}, {41, 0.875}};
    static const Hit TRIPLE[] = {{36, 0}, {38, 0.5}, {42, 0}, {42, 0.125}, {42, 0.25}, {42, 0.375}, {42, 0.5}, {42, 0.625}};
    static const Hit COMPOUND[] = {{36, 0}, {38, 0.375}, {42, 0}, {42, 0.125}, {42, 0.25}, {42, 0.375}, {42, 0.5}, {42, 0.625}};
    const Hit *groove = c->bar > 0.9 ? ROCK : (c->beat > 0.3 ? COMPOUND : TRIPLE);
    size_t groove_count = c->bar > 0.9 ? sizeof(ROCK) / sizeof(ROCK[0]) : 8;
    N drums[MAX_NOTES];
    size_t count = 0;
    for (int voice = 41; voice < 49; voice++) {
        N notes[MAX_NOTES];
        size_t n = voice_notes(r, voice, notes);
        for (size_t i = 0; i < n; i++) {
            drums[count++] = notes[i];
        }
    }
    size_t bars = (size_t)floor(r->end / c->bar + 0.5);
    SWEEP_CHECK(bars == 8);
    for (size_t bar = 0; bar < bars; bar++) {
        if (bar == bars - 1 && c->bar > 0.9) {
            expect_bar(drums, count, bar * c->bar, c->bar, FILL, sizeof(FILL) / sizeof(FILL[0]));
        } else {
            expect_bar(drums, count, bar * c->bar, c->bar, groove, groove_count);
        }
    }
    tally(t, (double)count);
}

/* The bars (from 0) of the theme, each a bar of the case, with a note of the inner voices from..to. */
static size_t bars_of_voices_in(const Case *c, const Result *r, int from, int to) {
    bool bars[64] = {false};
    for (int v = from; v <= to; v++) {
        N notes[MAX_NOTES];
        size_t n = voice_notes(r, v, notes);
        for (size_t i = 0; i < n; i++) {
            bars[(int)floor(notes[i].on / c->bar + 1e-9)] = true;
        }
    }
    size_t count = 0;
    for (int i = 0; i < 64; i++) {
        count += bars[i];
    }
    return count;
}

/* The layers: the chords and the arpeggio sound in as many bars as the theme's own accompaniment less one; the figured bass. */
static void check_layers(const Case *c, const Result *plain, const Result *layered, Tally *t) {
    size_t own = bars_of_voices_in(c, plain, 1, 8);
    SWEEP_CHECK(own > 0);
    size_t chords = bars_of_voices_in(c, layered, 1, 8);
    SWEEP_CHECK(chords + 1 >= own);
    if (strstr(c->layers, "arpeggio") != NULL) {
        SWEEP_CHECK(bars_of_voices_in(c, layered, 11, 18) + 1 >= own);
    }
    SWEEP_CHECK(layered->bass_count >= plain->bass_count);
    /* the note a bar starts on is the bass of the theme without lines (a figure may move the notes inside a chord) */
    for (size_t i = 0; i < plain->bass_count; i++) {
        double bars = plain->bass[i].on / c->bar;
        if (fabs(bars - round(bars)) > 1e-9) {
            continue;
        }
        for (size_t j = 0; j < layered->bass_count; j++) {
            if (fabs(layered->bass[j].on - plain->bass[i].on) < 1e-9) {
                SWEEP_CHECK(layered->bass[j].midi == plain->bass[i].midi);
            }
        }
    }
    tally(t, own > 0 ? (double)chords / (double)own : 0);
}

/* The case at every seed: one theme with the harmony line, the counter-melody and the drums below, one with the harmony line and the counter-melody above, the
 * theme as it is and the theme with the layers. */
static void sweep_case(const Case *c, int seeds) {
    Tally harmony_below = {0}, harmony_above = {0}, counter_below = {0}, counter_above = {0}, drums = {0}, layers = {0};
    char below[256];
    snprintf(below, sizeof(below), "{\"harmony\": {\"side\": \"below\"}, \"counter_melody\": {\"side\": \"below\"}, \"drums\": {\"groove\": \"%s\"}}", c->groove);
    g_case = c->name;
    for (unsigned seed = 1; seed <= (unsigned)seeds; seed++) {
        g_seed = seed;
        Result r;
        compose(c, seed, below, &r);
        if (r.composed) {
            check_harmony(&r, false, &harmony_below);
            check_counter(c, &r, false, &counter_below);
            check_drums(c, &r, &drums);
            release(&r);
        }
        compose(c, seed, "{\"harmony\": {\"side\": \"above\"}, \"counter_melody\": {\"side\": \"above\"}}", &r);
        if (r.composed) {
            check_harmony(&r, true, &harmony_above);
            check_counter(c, &r, true, &counter_above);
            release(&r);
        }
        Result plain, layered;
        compose(c, seed, NULL, &plain);
        compose(c, seed, c->layers, &layered);
        if (plain.composed && layered.composed) {
            check_layers(c, &plain, &layered, &layers);
        }
        release(&plain);
        release(&layered);
    }
    report("harmony below", c, &harmony_below, seeds);
    report("harmony above", c, &harmony_above, seeds);
    report("counter-melody below", c, &counter_below, seeds);
    report("counter-melody above", c, &counter_above, seeds);
    report("drums", c, &drums, seeds);
    report("layers", c, &layers, seeds);
    SWEEP_CHECK(harmony_below.composed == seeds && harmony_above.composed == seeds && counter_below.composed == seeds && counter_above.composed == seeds);
    SWEEP_CHECK(drums.composed == seeds && layers.composed == seeds);
    SWEEP_CHECK(harmony_below.sum / harmony_below.composed >= 0.70);
    SWEEP_CHECK(harmony_above.sum / harmony_above.composed >= 0.75);
}

typedef struct {
    char name[32];
    int programs[16];
    bool changed[16];
    bool sounds[16];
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

/* The tracks of an SMF without running status: the conductor first. */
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
                }
                position += 2;
            }
        }
        at = end;
    }
    return count;
}

static size_t count_of(const char *text, const char *needle) {
    size_t n = 0;
    for (const char *at = strstr(text, needle); at != NULL; at = strstr(at + 1, needle)) {
        n++;
    }
    return n;
}

/* The band: the horn band with the harmony line and the rock beat, composed at every seed; the MIDI file and the MusicXML. */
static void sweep_band(int seeds) {
    int composed = 0;
    for (unsigned seed = 1; seed <= (unsigned)seeds; seed++) {
        char *request = request_text("band.json", seed, NULL, true);
        ComposerResponse response;
        UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
        free(request);
        if (status != URSATZ_OK) {
            if (MEASURE) {
                fprintf(stderr, "band seed %u: %s at %s\n", seed, response.error.message, response.error.path);
            }
            composer_response_destroy(&response);
            continue;
        }
        composed++;
        g_case = "band";
        g_seed = seed;
        Track tracks[8];
        size_t count = scan(response.midi, response.midi_size, tracks, 8);
        SWEEP_CHECK(count == 6);
        static const char *const NAMES[] = {"Trumpets", "Horns", "Bass", "Piano", "Drums"};
        static const int PROGRAMS[] = {56, 60, 33, 0};
        int channels[4];
        for (int i = 0; i < 5; i++) {
            SWEEP_CHECK(strcmp(tracks[i + 1].name, NAMES[i]) == 0);
        }
        for (int i = 0; i < 4; i++) {
            channels[i] = -1;
            for (int ch = 0; ch < 16; ch++) {
                if (ch != 9 && tracks[i + 1].changed[ch] && tracks[i + 1].programs[ch] == PROGRAMS[i]) {
                    channels[i] = ch;
                }
            }
            SWEEP_CHECK(channels[i] >= 0 && tracks[i + 1].sounds[channels[i]]);
            for (int j = 0; j < i; j++) {
                SWEEP_CHECK(channels[j] != channels[i]);
            }
        }
        SWEEP_CHECK(tracks[5].changed[9] && tracks[5].programs[9] == 0 && tracks[5].sounds[9]);
        for (int t = 0; t < 6; t++) {
            for (int ch = 0; ch < 16; ch++) {
                SWEEP_CHECK(ch == 9 || t != 5 || !tracks[t].sounds[ch]);
                SWEEP_CHECK(ch != 9 || t == 5 || !tracks[t].sounds[ch]);
            }
        }
        SWEEP_CHECK(count_of(response.musicxml, "<score-part ") == 5);
        const char *drums = strstr(response.musicxml, "<part id=\"drums\"");
        SWEEP_CHECK(drums != NULL && strstr(drums, "<unpitched>") != NULL && strstr(drums, "<pitch>") == NULL);
        composer_response_destroy(&response);
    }
    if (MEASURE) {
        printf("band     composed %2d of %2d\n", composed, seeds);
    }
    SWEEP_CHECK(composed == seeds);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "measure";
    bool smoke = strcmp(mode, "smoke") == 0;
    MEASURE = strcmp(mode, "measure") == 0;
    bool all = MEASURE;
    int seeds = smoke ? 1 : 10;
    for (size_t i = 0; i < CASE_COUNT; i++) {
        if (smoke ? i > 0 : (!all && strcmp(mode, CASES[i].name) != 0)) {
            continue;
        }
        sweep_case(&CASES[i], seeds);
    }
    if (smoke || all || strcmp(mode, "band") == 0) {
        sweep_band(seeds);
    }
    if (g_failures > 0) {
        printf("test_lines_sweep: %d checks failed\n", g_failures);
        return 1;
    }
    printf("test_lines_sweep: ok\n");
    return 0;
}
