#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <analysis/similarity/similarity_scoring.h>
#include <cJSON.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/grow.h>
#include <ursatz_composer/motive.h>
#include <ursatz_composer/motive_analysis.h>

#include "api/api_grow.h"
#include "grow/grow_internal.h"
#include "motive/motive_internal.h"
#include "support/test_blueprint_check.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * Gate 2 of P69c (R-757): the four motif fixtures (continuation/s77-chords, continuation/u51-chords, rates/two-bar-3-4 and motifs/motive-d-minor-arpeggio)
 * as the theme request `listen` sends for --motif (key C, the fixture's mode, its meter, the motif's degrees, pickup, harmony and features in the basic
 * slot), as a sentence and as a period (with first_cadence HC), seeds 1 to 10, no development, through composer_api_theme. Each case's composed
 * count (the themes the Composer wrote as a blueprint) is pinned below, at least 8, and may only rise. Of each theme that composes, from its plan's
 * melody and its echoed blueprint: every fixed item of the blueprint holds (test_blueprint_check_fixed); the climax, the theme's highest note, is in bar 5
 * or 6 of a sentence and bar 6 of a period; no half note follows a half note after the second bar; a 4/4 or 6/8 sentence's bar 4 is the motif's first half
 * bar twice (P69d, R-782) and a 3/4 sentence's bar 4 has a rhythm of its own, not bar 0's; a period's bar 2, when the generator drew it as a contrast, is at
 * most 1/2 as similar to bar 0 as similarity_rhythm_score measures; the theme has two or more colored chords (add9, maj7, sus in a bar's chords) or events
 * (R-784); each note of its MusicXML whose alter differs from the key signature or from an earlier note of its letter and octave on its staff in the measure
 * has an accidental (R-786). Counted over all the cases, and pinned at the measured values (each may only improve): the themes whose melody spans at most 16
 * semitones, or 17 with a single top note (R-775), 80 of 80 (P73: 72 before); the themes with no leap over an octave, 80 (P73: 72 before); the sentences whose bar 5 repeats a
 * pitch, at most 2 of 40 (P73: 9 before); the themes whose melody (onsets and pitches) is not an earlier theme's, 80 of 80, and the themes composed at the seed of their request (`themes[0].seed` equals it), at least 53 of 80 (R-789, measured after P73 B2; 47 before). With `fast`, seed 1 of the two-bar-3-4 case (the smoke test: u51 took it over 30 s on the CI runner);
 * with a case's name ("u51:period") that case alone; the environment variable SWEEP_SEED limits a run to one seed.
 */

#define SEEDS 10
#define FIXTURES 4

typedef struct {
    const char *name;
    const char *file;
    int composed[2]; /* of seeds 1 to 10 as a sentence and as a period, measured: the test fails below it */
} Fixture;

static const Fixture FIXTURE[FIXTURES] = {
    {"s77", "/continuation/s77-chords.json", {10, 10}},
    {"u51", "/continuation/u51-chords.json", {10, 10}},
    {"two-bar-3-4", "/rates/two-bar-3-4.json", {10, 10}},
    {"d-minor-arpeggio", "/motifs/motive-d-minor-arpeggio.json", {10, 10}},
};

/* What the cases count (R-775, R-774): the themes composed, those holding the span, those with no leap over an octave, the sentences with a pitch repeated in bar 5. */
typedef struct {
    unsigned themes;
    unsigned span_ok;
    unsigned leaps_ok;
    unsigned sentences;
    unsigned repeats;
    unsigned distinct;  /* the themes whose melody differs from every earlier one's (R-789) */
    unsigned own_seed;  /* the themes composed at the seed of their request, not at a later attempt's (R-789) */
} Counts;

#define DISTINCT_MIN 80
#define OWN_SEED_MIN 53
#define SEEN_MAX 80

#define SPAN_OK_MIN 80
#define LEAPS_OK_MIN 80
#define REPEATS_MAX 2

static Counts counts;
static uint64_t seen[SEEN_MAX]; /* the melody hashes of the themes composed so far */
static size_t seen_count;
static bool fast_run = false;
static Motive MOTIVE_OF[FIXTURES];
static char MODE_OF[FIXTURES][8];

/* The motif of a fixture in key C and its mode, as `listen --motif` reads it. */
static Motive load_motive(const char *path, char *mode, size_t mode_size) {
    char *text = test_must_read_file(path, NULL);
    Motive motive;
    Motive in_c;
    MotiveError error;
    memset(&error, 0, sizeof(error));
    assert(motive_from_json(text, test_motive_options(), &motive, &error) == MOTIVE_OK);
    free(text);
    SpelledKey source = motive_key(&motive);
    snprintf(mode, mode_size, "%s", pitch_material_third(source.material) == 3 ? "minor" : "major");
    SpelledKey key = test_key(0, mode);
    assert(motive_in_key(&motive, &key, &in_c));
    return in_c;
}

/* A rational of whole notes as "n" or "n/d" beats of the meter's beat unit (the pickup a request writes). */
static void beats_text(Rational whole, int beat_unit, char *out, size_t size) {
    Rational beats = whole;
    assert(rational_mul_int(whole, beat_unit, &beats) == RATIONAL_OK);
    if (beats.den == 1) {
        snprintf(out, size, "%lld", beats.num);
    } else {
        snprintf(out, size, "%lld/%lld", beats.num, beats.den);
    }
}

/* The theme request `listen` sends for the motif: key C, the mode, the meter, the motif as M1 in the basic slot; no development. */
static cJSON *request_of(size_t which, bool period, unsigned seed) {
    const Motive *motive = &MOTIVE_OF[which];
    PlanMeter meter = motive_meter(motive);
    char meter_text[16];
    char pickup[32];
    char seed_text[16];
    snprintf(meter_text, sizeof meter_text, "%d/%d", meter.beats_per_bar, meter.beat_unit);
    snprintf(seed_text, sizeof seed_text, "%u", seed);
    beats_text(motive_pickup(motive), meter.beat_unit, pickup, sizeof pickup);
    char *degrees = motive_to_degrees_text(motive);
    char *harmony = motive_harmony_to_text(motive);
    assert(degrees);
    cJSON *request = cJSON_CreateObject();
    cJSON *list = cJSON_AddArrayToObject(request, "motives");
    cJSON *entry = cJSON_CreateObject();
    cJSON *features = cJSON_CreateArray();
    cJSON *slots = cJSON_CreateObject();
    assert(request && list && entry && features && slots);
    for (size_t f = 0; f < motive->feature_count; f++) {
        cJSON *feature = cJSON_CreateObject();
        assert(feature && cJSON_AddStringToObject(feature, "label", motive->features[f].label) &&
               cJSON_AddNumberToObject(feature, "first", (double)motive->features[f].first) &&
               cJSON_AddNumberToObject(feature, "last", (double)motive->features[f].last) && cJSON_AddItemToArray(features, feature));
    }
    assert(cJSON_AddItemToArray(list, entry) && cJSON_AddItemToObject(request, "slots", slots));
    assert(cJSON_AddStringToObject(request, "schema", "ursatz-theme-request") && cJSON_AddNumberToObject(request, "schema_version", 2) &&
           cJSON_AddStringToObject(request, "into", period ? "period" : "sentence") && cJSON_AddStringToObject(request, "key", "C") &&
           cJSON_AddStringToObject(request, "material", MODE_OF[which]) && cJSON_AddStringToObject(request, "meter", meter_text) &&
           cJSON_AddNumberToObject(request, "bars", 8) && cJSON_AddStringToObject(request, "seed", seed_text) &&
           cJSON_AddStringToObject(entry, "id", "M1") && cJSON_AddStringToObject(entry, "form", "full") &&
           cJSON_AddStringToObject(entry, "degrees", degrees) && cJSON_AddStringToObject(entry, "pickup", pickup) &&
           (harmony && harmony[0] ? cJSON_AddStringToObject(entry, "harmony", harmony) != NULL : cJSON_AddNullToObject(entry, "harmony") != NULL) &&
           cJSON_AddItemToObject(entry, "features", features) && cJSON_AddStringToObject(entry, "role", "melodic") &&
           cJSON_AddStringToObject(slots, "basic", "M1") && (!period || cJSON_AddStringToObject(request, "first_cadence", "HC")) &&
           cJSON_AddBoolToObject(request, "plans", false) && cJSON_AddBoolToObject(request, "musicxml", true));
    /* One candidate for each theme: ranking three (the default) makes a request three themes long, and the sweep reads what the generator composes. */
    cJSON *preferences = cJSON_AddObjectToObject(request, "preferences");
    cJSON *blueprint_group = preferences ? cJSON_AddObjectToObject(preferences, "blueprint") : NULL;
    assert(blueprint_group && cJSON_AddNumberToObject(blueprint_group, "candidates", 1));
    free(degrees);
    free(harmony);
    return request;
}

/* The rhythm of the notes that start in a bar of the theme: their offsets and durations in ticks, as an array of pairs. */
static size_t bar_rhythm(const Theme *theme, long bar, long out[][2], size_t capacity) {
    size_t count = 0;
    for (size_t i = 0; i < theme->note_count && count < capacity; i++) {
        if (theme->notes[i].onset >= bar * theme->bar && theme->notes[i].onset < (bar + 1) * theme->bar) {
            out[count][0] = theme->notes[i].onset - bar * theme->bar;
            out[count++][1] = theme->notes[i].duration;
        }
    }
    return count;
}

static bool same_rhythm(const Theme *theme, long a, long b) {
    long left[64][2];
    long right[64][2];
    size_t n = bar_rhythm(theme, a, left, 64);
    size_t m = bar_rhythm(theme, b, right, 64);
    return n == m && memcmp(left, right, n * sizeof left[0]) == 0;
}

/* The rhythm similarity of two bars of the theme, similarity_rhythm_score on their durations (the score as 1 when they cannot be compared). */
static Rational similarity(const Theme *theme, long a, long b) {
    long left[64][2];
    long right[64][2];
    SimilarityDuration x[64];
    SimilarityDuration y[64];
    SimilarityScore score = {1, 1};
    size_t n = bar_rhythm(theme, a, left, 64);
    size_t m = bar_rhythm(theme, b, right, 64);
    for (size_t i = 0; i < n; i++) {
        x[i] = (Rational){left[i][1], 96};
    }
    for (size_t i = 0; i < m; i++) {
        y[i] = (Rational){right[i][1], 96};
    }
    if (n == 0 || m == 0 || similarity_rhythm_score(x, n, y, m, &score) != SIMILARITY_SCORE_OK) {
        return (Rational){1, 1};
    }
    return score;
}

/* Whether the generator drew bar 2 of the period as a contrast to bar 0, regenerated from the theme's seed as `grow_one` does. */
static bool period_bar_is_contrast(size_t which, unsigned long seed) {
    GrowRequest request;
    memset(&request, 0, sizeof request);
    request.motive = &MOTIVE_OF[which];
    request.key = motive_key(&MOTIVE_OF[which]);
    request.meter = motive_meter(&MOTIVE_OF[which]);
    request.bars = 8;
    request.pairing.beginning = SECTION_BEGINNING_ANTECEDENT;
    request.pairing.ending = SECTION_ENDING_CONSEQUENT;
    request.knowledge = test_knowledge();
    request.seed = seed;
    GrowBlueprint *blueprint = calloc(1, sizeof(*blueprint));
    assert(blueprint);
    FillRng rng;
    GrowRefusal refusal;
    memset(&refusal, 0, sizeof refusal);
    fill_rng_seed(&rng, api_grow_generator_seed(seed, request.motive));
    bool contrast = grow_blueprint_generate(&request, NULL, &rng, blueprint, &refusal) == GROW_OK && blueprint->bars[2].job == GROW_JOB_CONTRAST;
    free(blueprint);
    return contrast;
}

/* Whether the theme's bar 4 is the first half bar of bar 0 twice: the notes of bar 0 that start in its first half, then again half a bar later. */
static bool bar_four_is_fragment(const Theme *theme) {
    long first[64][2];
    long fourth[64][2];
    size_t n = bar_rhythm(theme, 0, first, 64);
    size_t m = bar_rhythm(theme, 4, fourth, 64);
    long half = theme->bar / 2;
    size_t segment = 0;
    while (segment < n && first[segment][0] < half) {
        segment++;
    }
    if (segment == 0 || m != 2 * segment) {
        return false;
    }
    for (size_t i = 0; i < segment; i++) {
        if (fourth[i][0] != first[i][0] || fourth[i][1] != first[i][1] || fourth[segment + i][0] != first[i][0] + half ||
            fourth[segment + i][1] != first[i][1]) {
            return false;
        }
    }
    return true;
}

/* The colors of a theme's echoed blueprint: the add9, maj7 and sus chord suffixes of its bars and its events. */
static size_t colors_of(const cJSON *blueprint) {
    static const char *const SUFFIXES[] = {"add9", "maj7", "sus"};
    size_t found = 0;
    const cJSON *bar;
    cJSON_ArrayForEach(bar, cJSON_GetObjectItemCaseSensitive(blueprint, "bars")) {
        const cJSON *chords = cJSON_GetObjectItemCaseSensitive(bar, "chords");
        const cJSON *events = cJSON_GetObjectItemCaseSensitive(bar, "events");
        for (size_t i = 0; cJSON_IsString(chords) && i < 3; i++) {
            for (const char *at = chords->valuestring; (at = strstr(at, SUFFIXES[i])) != NULL; at += 3) {
                found++;
            }
        }
        found += cJSON_IsArray(events) ? (size_t)cJSON_GetArraySize(events) : 0;
    }
    return found;
}

/* The alter the key signature gives a letter (A to G): fifths sharps in the order F C G D A E B, or flats in the order B E A D G C F. */
static int key_alter(int fifths, char letter) {
    static const char SHARPS[] = "FCGDAEB";
    static const char FLATS[] = "BEADGCF";
    for (int k = 0; k < fifths && k < 7; k++) {
        if (SHARPS[k] == letter) {
            return 1;
        }
    }
    for (int k = 0; k < -fifths && k < 7; k++) {
        if (FLATS[k] == letter) {
            return -1;
        }
    }
    return 0;
}

/* Every note of the MusicXML whose alter differs from the key signature, or from an earlier note of its letter and octave on its staff in the measure,
   has an <accidental> element (R-786). A small scan of the text: parts, measures, <fifths>, and each <note> with its step, alter, octave and staff. */
static void check_accidentals(const char *xml, const char *name, unsigned seed) {
    int fifths = 0;
    int seen[3][7][10];
    memset(seen, 0x7f, sizeof seen); /* "none yet" */
    size_t checked = 0;
    for (const char *p = xml; (p = strchr(p, '<')) != NULL;) {
        if (strncmp(p, "<part ", 6) == 0 || strncmp(p, "<part>", 6) == 0) {
            fifths = 0;
        } else if (strncmp(p, "<measure ", 9) == 0 || strncmp(p, "<measure>", 9) == 0) {
            memset(seen, 0x7f, sizeof seen);
        } else if (strncmp(p, "<fifths>", 8) == 0) {
            fifths = atoi(p + 8);
        } else if (strncmp(p, "<note>", 6) == 0 || strncmp(p, "<note ", 6) == 0) {
            const char *end = strstr(p, "</note>");
            assert(end);
            char note[1024];
            size_t length = (size_t)(end - p) < sizeof note - 1 ? (size_t)(end - p) : sizeof note - 1;
            memcpy(note, p, length);
            note[length] = '\0';
            const char *step = strstr(note, "<step>");
            if (step && !strstr(note, "<rest")) {
                char letter = step[6];
                const char *alter_text = strstr(note, "<alter>");
                const char *octave_text = strstr(note, "<octave>");
                const char *staff_text = strstr(note, "<staff>");
                int alter = alter_text ? atoi(alter_text + 7) : 0;
                int octave = octave_text ? atoi(octave_text + 8) : 4;
                int staff = staff_text ? atoi(staff_text + 7) : 1;
                assert(letter >= 'A' && letter <= 'G' && octave >= 0 && octave < 10 && staff >= 1 && staff <= 2);
                int *before = &seen[staff][letter - 'A'][octave];
                int expected = *before == 0x7f7f7f7f ? key_alter(fifths, letter) : *before;
                if (alter != expected && !strstr(note, "<accidental")) {
                    fprintf(stderr, "%s seed %u: %c%d has alter %d, expected %d, and no <accidental>\n", name, seed, letter, octave, alter, expected);
                    assert(false);
                }
                *before = alter;
                checked++;
            }
            p = end;
        }
        p++;
    }
    assert(checked > 0);
}

/* Composes one case on one seed; true when it composed as a blueprint (and every check held). */
static bool compose(size_t which, bool period, unsigned seed) {
    cJSON *request = request_of(which, period, seed);
    char *printed = cJSON_PrintUnformatted(request);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), printed, NULL, &response);
    free(printed);
    char name[64];
    snprintf(name, sizeof name, "%s %s", FIXTURE[which].name, period ? "period" : "sentence");
    if (status != URSATZ_OK) {
        printf("%s seed %u: %s: %s\n", name, seed, test_status_name(status), response.error.message);
        assert(status == URSATZ_ERR_UNSATISFIABLE);
        composer_response_destroy(&response);
        cJSON_Delete(request);
        return false;
    }
    cJSON *document = cJSON_Parse(response.json);
    assert(document && response.plan_json);
    const cJSON *theme_json = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(document, "themes"), 0);
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(theme_json, "blueprint");
    PlanMeter request_meter = motive_meter(&MOTIVE_OF[which]);
    bool composed = cJSON_IsObject(blueprint);
    if (composed) {
        Where where = {name, seed};
        static Theme theme;
        assert(cJSON_AddItemToObject(request, "blueprint", cJSON_Duplicate(blueprint, true)));
        test_blueprint_check_fixed(&where, response.plan_json, request); /* (a) */
        test_blueprint_read_theme(response.plan_json, request, &theme);
        int low = 127;
        int high = 0;
        for (size_t i = 0; i < theme.note_count; i++) {
            low = theme.notes[i].pitch < low ? theme.notes[i].pitch : low;
            high = theme.notes[i].pitch > high ? theme.notes[i].pitch : high;
        }
        const cJSON *climax = cJSON_GetObjectItemCaseSensitive(blueprint, "climax");
        long climax_bar = (long)cJSON_GetObjectItemCaseSensitive(climax, "bar")->valuedouble;
        /* R-775: the melody spans at most 16 semitones, or 17 with a single top note; R-774: no leap over an octave. Counted, pinned in main. */
        size_t tops = 0;
        int widest = 0;
        for (size_t i = 0; i < theme.note_count; i++) {
            tops += theme.notes[i].pitch == high;
            widest = i > 0 && abs(theme.notes[i].pitch - theme.notes[i - 1].pitch) > widest ? abs(theme.notes[i].pitch - theme.notes[i - 1].pitch) : widest;
        }
        counts.themes++;
        counts.span_ok += high - low <= 16 || (high - low == 17 && tops == 1);
        counts.leaps_ok += widest <= 12;
        if (high - low > 24) { /* (b): the melody keeps to the range */
            fprintf(stderr, "%s seed %u: the melody spans %d\n", name, seed, high - low);
            assert(false);
        }
        if (period ? climax_bar != 6 : (climax_bar != 5 && climax_bar != 6)) { /* (c) */
            fprintf(stderr, "%s seed %u: the climax is in bar %ld\n", name, seed, climax_bar);
            assert(false);
        }
        for (size_t i = 1; i < theme.note_count; i++) { /* (d) */
            bool halves = theme.notes[i].duration == 48 && theme.notes[i - 1].duration == 48;
            if (halves && theme.notes[i].onset >= 2 * theme.bar) {
                fprintf(stderr, "%s seed %u: a half note follows a half note at tick %ld\n", name, seed, theme.notes[i].onset);
                assert(false);
            }
        }
        if (!period) { /* (e) */
            GrowBlueprintLine segment;
            Rational cell;
            bool has_segment = grow_blueprint_fragment_of(&request_meter, &MOTIVE_OF[which], &segment, &cell) > 0;
            if (has_segment ? !bar_four_is_fragment(&theme) : same_rhythm(&theme, 4, 0)) {
                fprintf(stderr, "%s seed %u: bar 4 is %s\n", name, seed, has_segment ? "not the motif's first half bar twice" : "the rhythm of bar 0");
                assert(false);
            }
            counts.sentences++;
            long repeats = 0;
            for (size_t i = 1; i < theme.note_count; i++) {
                repeats += theme.notes[i].onset / theme.bar == 5 && theme.notes[i - 1].onset / theme.bar == 5 && theme.notes[i].pitch == theme.notes[i - 1].pitch;
            }
            counts.repeats += repeats > 0;
        }
        if (colors_of(blueprint) < 2) { /* (f) */
            fprintf(stderr, "%s seed %u: fewer than two colored chords or events\n", name, seed);
            assert(false);
        }
        assert(response.musicxml);
        check_accidentals(response.musicxml, name, seed); /* (g) */
        unsigned long theme_seed = (unsigned long)cJSON_GetObjectItemCaseSensitive(theme_json, "seed")->valuedouble;
        counts.own_seed += theme_seed == seed;
        uint64_t melody_hash = 14695981039346656037ULL;
        for (size_t i = 0; i < theme.note_count; i++) {
            melody_hash = (melody_hash ^ (uint64_t)theme.notes[i].onset) * 1099511628211ULL;
            melody_hash = (melody_hash ^ (uint64_t)(theme.notes[i].pitch + 1000)) * 1099511628211ULL;
        }
        bool seen_before = false;
        for (size_t i = 0; i < seen_count; i++) {
            seen_before = seen_before || seen[i] == melody_hash;
        }
        if (!seen_before && seen_count < SEEN_MAX) {
            seen[seen_count++] = melody_hash;
            counts.distinct++;
        }
        if (period && period_bar_is_contrast(which, theme_seed)) {
            Rational score = similarity(&theme, 2, 0);
            if (rational_cmp(score, (Rational){1, 2}) > 0) {
                fprintf(stderr, "%s seed %u: bar 2 is a contrast, %lld/%lld similar to bar 0\n", name, seed, score.num, score.den);
                assert(false);
            }
        }
    }
    cJSON_Delete(document);
    composer_response_destroy(&response);
    cJSON_Delete(request);
    return composed;
}

int main(int argc, char **argv) {
    fast_run = argc > 1 && strcmp(argv[1], "fast") == 0;
    /* A case's name as the argument ("u51:period") runs that one alone, to look at one while working on it. */
    const char *only = argc > 1 && !fast_run ? argv[1] : NULL;
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (size_t which = 0; which < FIXTURES; which++) {
        char path[512];
        snprintf(path, sizeof path, "%s%s", COMPOSER_FIXTURE_DIR, FIXTURE[which].file);
        MOTIVE_OF[which] = load_motive(path, MODE_OF[which], sizeof MODE_OF[which]);
    }
    unsigned last = fast_run ? 1 : SEEDS;
    const char *seed_only = getenv("SWEEP_SEED");
    unsigned first = seed_only ? (unsigned)strtoul(seed_only, NULL, 10) : 1;
    last = seed_only ? first : last;
    for (size_t which = 0; which < FIXTURES; which++) {
        for (int period = 0; period < 2; period++) {
            char case_name[64];
            snprintf(case_name, sizeof case_name, "%s:%s", FIXTURE[which].name, period ? "period" : "sentence");
            if (only && strcmp(only, case_name) != 0) {
                continue;
            }
            if (fast_run && which != 2) {
                continue; /* the smoke test: seed 1 of two-bar-3-4 (a seed that does not compose costs its melody stage: s77 and the arpeggio take half a minute) */
            }
            unsigned composed = 0;
            for (unsigned seed = first; seed <= last; seed++) {
                composed += compose(which, period != 0, seed);
            }
            printf("%s %s: %u of %u composed (pinned %d)\n", FIXTURE[which].name, period ? "period" : "sentence", composed, last,
                   FIXTURE[which].composed[period]);
            if (!fast_run && !only) {
                assert(FIXTURE[which].composed[period] >= 8);
                assert((int)composed >= FIXTURE[which].composed[period]);
            } else if (fast_run) {
                assert(composed == 1);
            }
        }
    }
    if (!fast_run && !only && !seed_only) {
        printf("themes %u: span ok %u, leaps ok %u, bar 5 repeats %u of %u sentences, distinct %u, own seed %u\n", counts.themes, counts.span_ok, counts.leaps_ok,
               counts.repeats, counts.sentences, counts.distinct, counts.own_seed);
        assert(counts.span_ok >= SPAN_OK_MIN && counts.leaps_ok >= LEAPS_OK_MIN && counts.repeats <= REPEATS_MAX);
        assert(counts.distinct >= DISTINCT_MIN && counts.own_seed >= OWN_SEED_MIN);
    }
    printf("test_blueprint_generator_sweep%s: ok\n", fast_run ? " fast" : "");
    return 0;
}
