#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/grow.h>
#include <ursatz_composer/motive.h>

#include "api/api_grow.h"
#include "grow/grow_internal.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * The blueprint generator (P69c B3, R-751, R-752): for the four motif fixtures as sentences and periods, seeds 1 to 10, the drawn chords and
 * rhythms are a blueprint the form takes, with no tritone between neighbouring basses, the climax in its bars and every anchor under it
 * and inside the run's range; the weights of the preferences steer the draw (a fragment that can only contrast, a climax that cannot be in
 * bar 5, a sound of weight 0 never heard); through composer_api_theme a sentence with development blueprint composes, says so, returns its
 * blueprint, and that blueprint sent back with the same motif renders the same notes; the requests the generator does not take are refused at
 * /development.
 */

#define SEEDS 10
#define FIXTURES 4

static const char *const FILES[FIXTURES] = {"/continuation/s77-chords.json", "/continuation/u51-chords.json", "/rates/two-bar-3-4.json",
                                            "/motifs/motive-d-minor-arpeggio.json"};
static Motive MOTIVE_OF[FIXTURES];

/* The motif of a fixture in key C, in its mode, as `listen --motif` sends it (R-757): each note keeps its step. */
static Motive load_motive(const char *path) {
    char *text = test_must_read_file(path, NULL);
    Motive motive;
    Motive in_c;
    MotiveError error;
    memset(&error, 0, sizeof(error));
    assert(motive_from_json(text, test_motive_options(), &motive, &error) == MOTIVE_OK);
    free(text);
    SpelledKey source = motive_key(&motive);
    SpelledKey key = test_key(0, pitch_material_third(source.material) == 3 ? "minor" : "major");
    assert(motive_in_key(&motive, &key, &in_c));
    return in_c;
}

typedef struct {
    GrowBlueprint *blueprint;
    GrowBlueprintDraw *drawn;
    bool made;
    int low;
    int high;
} Generated;

/* The generator for a fixture, a pairing and a seed, as grow_one runs it; made is false for a seed whose draw is stuck. */
static Generated generate(size_t which, bool period, unsigned long seed, const BlueprintPreferences *preferences, GrowRequest *request) {
    Generated out;
    memset(&out, 0, sizeof out);
    memset(request, 0, sizeof *request);
    request->motive = &MOTIVE_OF[which];
    request->key = motive_key(&MOTIVE_OF[which]);
    request->meter = motive_meter(&MOTIVE_OF[which]);
    request->bars = 8;
    request->cadence = CADENCE_TYPE_PERFECT_AUTHENTIC;
    request->first_cadence = CADENCE_TYPE_HALF;
    request->pairing.beginning = period ? SECTION_BEGINNING_ANTECEDENT : SECTION_BEGINNING_PRESENTATION;
    request->pairing.ending = period ? SECTION_ENDING_CONSEQUENT : SECTION_ENDING_CONTINUATION;
    request->knowledge = test_knowledge();
    request->seed = seed;
    out.blueprint = calloc(1, sizeof(*out.blueprint));
    out.drawn = calloc(1, sizeof(*out.drawn));
    assert(out.blueprint && out.drawn);
    FillRng rng;
    GrowRefusal refusal;
    memset(&refusal, 0, sizeof refusal);
    fill_rng_seed(&rng, api_grow_generator_seed(seed, request->motive));
    GrowResult result = grow_blueprint_generate(request, preferences, &rng, out.blueprint, &refusal);
    if (result == GROW_ERR_STUCK) {
        return out;
    }
    assert(result == GROW_OK);
    UrsatzError error;
    memset(&error, 0, sizeof error);
    assert(grow_blueprint_check_ideas(out.blueprint, &request->pairing, &request->meter, 8, NULL, true, &error) == URSATZ_OK);
    request->blueprint = out.blueprint;
    result = grow_blueprint_draw(request, out.drawn, &refusal);
    assert(result == GROW_OK);
    request->drawn = out.drawn;
    MelodyFillParams melody = melody_fill_params_default();
    out.low = melody.range_low;
    out.high = melody.range_high;
    result = grow_blueprint_generate_marks(request, preferences, out.drawn, &rng, out.blueprint, &out.low, &out.high, &refusal);
    assert(result == GROW_OK || result == GROW_ERR_STUCK);
    out.made = result == GROW_OK;
    return out;
}

static void release(Generated *generated) {
    free(generated->blueprint);
    free(generated->drawn);
}

/* The text with the suffixes the generator adds taken off and its numerals in upper case, the form the plain own-harmony parse reads. */
static void plain_text(const char *text, char *out, size_t size) {
    static const char *const SUFFIXES[] = {"add9", "maj7", "sus4"};
    size_t used = 0;
    for (const char *c = text; *c && used + 1 < size;) {
        size_t skip = 0;
        for (size_t i = 0; i < 3; i++) {
            skip = strncmp(c, SUFFIXES[i], 4) == 0 ? 4 : skip;
        }
        if (skip) {
            c += skip;
            continue;
        }
        /* A lower-case numeral ("i", "iv", "vi") is upper-cased as a whole: the letters i, v and x from the start of a chord. */
        bool numeral = false;
        for (const char *k = c; k >= text && (*k == 'i' || *k == 'v' || *k == 'x'); k--) {
            numeral = k == text || k[-1] == ' ';
            if (numeral) {
                break;
            }
        }
        out[used++] = (char)(numeral ? *c - ('a' - 'A') : *c);
        c++;
    }
    out[used] = '\0';
}

/* The bass pitch class of every chord of the blueprint's texts, in order. */
static size_t basses(const GrowRequest *request, const GrowBlueprint *blueprint, int out[], size_t capacity) {
    Motive keyed;
    size_t count = 0;
    motive_init(&keyed, request->meter);
    motive_set_key(&keyed, &request->key, MOTIVE_SKETCH_KEY_GIVEN);
    for (size_t bar = 0; bar < blueprint->bar_count; bar++) {
        MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
        size_t chord_count = 0;
        MotiveError error;
        char plain[96];
        plain_text(blueprint->bars[bar].chords, plain, sizeof plain);
        assert(motive_harmony_parse(plain, &request->meter, chords, &chord_count, &error) == MOTIVE_OK);
        for (size_t c = 0; c < chord_count && count < capacity; c++) {
            int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
            size_t members = motive_sketch_chord_tones(&keyed, &chords[c], pcs);
            assert(members > (size_t)chords[c].inversion);
            out[count++] = pcs[chords[c].inversion];
        }
    }
    return count;
}

/* The colored chords of a bar's text: its add9, maj7 and sus4 suffixes. */
static size_t colors_in(const char *text) {
    static const char *const SUFFIXES[] = {"add9", "maj7", "sus4"};
    size_t found = 0;
    for (size_t i = 0; i < 3; i++) {
        for (const char *at = text; (at = strstr(at, SUFFIXES[i])) != NULL; at += 4) {
            found++;
        }
    }
    return found;
}

static void test_drawn_blueprints(void) {
    for (size_t which = 0; which < FIXTURES; which++) {
        for (int period = 0; period < 2; period++) {
            unsigned made = 0;
            for (unsigned long seed = 1; seed <= SEEDS; seed++) {
                GrowRequest request;
                Generated g = generate(which, period != 0, seed, NULL, &request);
                if (g.made) {
                    made++;
                    ComposerChords tones;
                    GivenChord given[GROW_EXT_CHORDS];
                    char numerals[GROW_EXT_CHORDS][PLAN_ROMAN_NUMERAL_MAX];
                    size_t given_count = 0;
                    UrsatzError error;
                    memset(&error, 0, sizeof error);
                    assert(composer_chords_init(&tones, test_knowledge(), NULL, 0));
                    UrsatzStatus read = api_blueprint_chords(&tones, g.blueprint, &request.meter, &request.key, 8, given, numerals, GROW_EXT_CHORDS,
                                                             &given_count, &error);
                    if (read != URSATZ_OK) {
                        fprintf(stderr, "fixture %zu seed %lu: %s at %s\n", which, seed, error.message, error.path);
                    }
                    assert(read == URSATZ_OK && given_count >= 8);
                    int bass[64];
                    size_t count = basses(&request, g.blueprint, bass, 64);
                    for (size_t i = 0; i + 1 < count; i++) {
                        assert(((bass[i + 1] - bass[i]) % 12 + 12) % 12 != 6);
                    }
                    size_t colors = 0;
                    for (size_t bar = 0; bar < g.blueprint->bar_count; bar++) {
                        colors += colors_in(g.blueprint->bars[bar].chords) + g.blueprint->bars[bar].event_count;
                    }
                    /* Two colors where the chords allow it; 3/4 has one cell a bar (no suspended fourth), so a theme there may have one. */
                    assert(colors >= (request.meter.beats_per_bar == 3 ? 1u : 2u));
                    assert(g.blueprint->has_climax && g.blueprint->climax_midi == g.high);
                    assert(period ? g.blueprint->climax_bar == 6 : (g.blueprint->climax_bar == 5 || g.blueprint->climax_bar == 6));
                    for (size_t bar = 0; bar < g.blueprint->bar_count; bar++) {
                        for (size_t a = 0; a < g.blueprint->bars[bar].anchor_count; a++) {
                            int midi = g.blueprint->bars[bar].anchors[a].midi;
                            assert(midi < g.blueprint->climax_midi && midi >= g.low);
                        }
                    }
                    /* The bar sources (R-783): every bar has one, the basic idea's bars are the motif, a period's consequent contrasting idea varies
                       its antecedent, and no two neighbouring drawn bars share a rhythm unless the second is a liquidation. */
                    assert(g.blueprint->bar_count == 8);
                    for (size_t bar = 0; bar < 8; bar++) {
                        const char *source = g.drawn->source[bar];
                        assert(source[0] && strcmp(source, "open") != 0 && strcmp(source, "given") != 0);
                        assert(bar >= 2 || strcmp(source, "motif") == 0);
                        if (period && bar >= 6 && strncmp(source, "variant:", 8) == 0) {
                            char want[16];
                            snprintf(want, sizeof want, "variant:%zu", bar - 4);
                            assert(strcmp(source, want) == 0);
                        }
                        if (bar > 0 && g.drawn->known[bar] && g.drawn->known[bar - 1] && strncmp(source, "liquidation:", 12) != 0 &&
                            strcmp(source, "motif") != 0 && strcmp(source, "restate") != 0) {
                            assert(!grow_blueprint_lines_equal(&g.drawn->rhythm[bar], &g.drawn->rhythm[bar - 1]));
                        }
                    }
                }
                release(&g);
            }
            if (made < 5) {
                fprintf(stderr, "fixture %zu %s: only %u of %d seeds drew a blueprint\n", which, period ? "period" : "sentence", made, SEEDS);
            }
            assert(made >= 5);
        }
    }
}

static void test_weights(void) {
    BlueprintPreferences contrast;
    BlueprintPreferences late;
    BlueprintPreferences silent;
    blueprint_preferences_default(&contrast);
    memset(contrast.jobs[BLUEPRINT_FUNCTION_FRAGMENT], 0, sizeof contrast.jobs[BLUEPRINT_FUNCTION_FRAGMENT]);
    contrast.jobs[BLUEPRINT_FUNCTION_FRAGMENT][BLUEPRINT_JOB_CONTRAST] = 1;
    blueprint_preferences_default(&late);
    late.climax[0] = 0;
    blueprint_preferences_default(&silent);
    memset(silent.sounds, 0, sizeof silent.sounds);
    memset(silent.chords, 0, sizeof silent.chords);
    for (size_t f = 0; f < BLUEPRINT_FUNCTION_COUNT; f++) {
        silent.jobs[f][BLUEPRINT_JOB_FRAGMENT] = 0; /* a fragment bar writes anchors too (R-782) */
    }
    BlueprintPreferences ninths = silent;
    ninths.chords[BLUEPRINT_CHORD_ADD9] = 20;
    size_t added = 0;
    for (size_t which = 0; which < FIXTURES; which++) {
        for (unsigned long seed = 1; seed <= SEEDS; seed++) {
            GrowRequest request;
            Generated g = generate(which, false, seed, &contrast, &request);
            assert(g.blueprint->bars[4].job == GROW_JOB_CONTRAST || g.blueprint->bar_count == 0);
            release(&g);
            g = generate(which, false, seed, &late, &request);
            assert(!g.made || g.blueprint->climax_bar == 6);
            release(&g);
            for (int period = 0; period < 2; period++) {
                /* With every sound and every chord weight 0 the only colors are the floor's (R-784): at most two colored chords, and no anchors or events. */
                g = generate(which, period != 0, seed, &silent, &request);
                size_t colored = 0;
                for (size_t bar = 0; g.made && bar < g.blueprint->bar_count; bar++) {
                    colored += colors_in(g.blueprint->bars[bar].chords);
                    assert(g.blueprint->bars[bar].anchor_count == 0 && g.blueprint->bars[bar].event_count == 0);
                }
                assert(colored <= 2);
                release(&g);
                /* With chords.add9 20 and the sounds silent the drawn color is add9 (the floor may add another kind). */
                g = generate(which, period != 0, seed, &ninths, &request);
                for (size_t bar = 0; g.made && bar < g.blueprint->bar_count; bar++) {
                    const char *text = g.blueprint->bars[bar].chords;
                    added += strstr(text, "add9") != NULL;
                }
                release(&g);
            }
        }
    }
    assert(added >= 20);
}

/* The fragment job (R-782): with every job weight 0 but the fragment's, the bar 4 of a 4/4 sentence is the motif's first half bar twice, and its
   anchors, when it has them, are the two statements of the segment's pitches a diatonic step apart; a 3/4 sentence has no fragment bar. */
static void test_fragment(void) {
    BlueprintPreferences only;
    blueprint_preferences_default(&only);
    memset(only.jobs, 0, sizeof only.jobs);
    only.jobs[BLUEPRINT_FUNCTION_FRAGMENT][BLUEPRINT_JOB_FRAGMENT] = 20;
    size_t fragments = 0;
    for (size_t which = 0; which < 3; which++) {
        for (unsigned long seed = 1; seed <= SEEDS; seed++) {
            GrowRequest request;
            Generated g = generate(which, false, seed, &only, &request);
            if (g.blueprint->bar_count == 0) {
                release(&g);
                continue;
            }
            GrowBlueprintLine segment;
            Rational cell;
            size_t count = grow_blueprint_fragment_of(&request.meter, &MOTIVE_OF[which], &segment, &cell);
            const GrowBlueprintBar *bar = &g.blueprint->bars[4];
            if (which == 2) {
                assert(count == 0 && bar->job != GROW_JOB_FRAGMENT);
                release(&g);
                continue;
            }
            assert(count > 0 && bar->job == GROW_JOB_FRAGMENT && g.drawn->known[4] && g.drawn->rhythm[4].count == 2 * count);
            for (size_t statement = 0; statement < 2; statement++) {
                for (size_t i = 0; i < count; i++) {
                    Rational offset = segment.notes[i].offset;
                    const PlanNote *note = &g.drawn->rhythm[4].notes[statement * count + i];
                    assert(rational_add(offset, statement ? cell : (Rational){0, 1}, &offset) == RATIONAL_OK);
                    assert(rational_cmp(note->offset, offset) == 0 && rational_cmp(note->duration, segment.notes[i].duration) == 0);
                }
            }
            if (bar->anchor_count > 0) {
                assert(bar->anchor_count == 2 * count);
                for (size_t i = 0; i < count; i++) {
                    int step = bar->anchors[count + i].midi - bar->anchors[i].midi;
                    assert((step >= 1 && step <= 2) || (step <= -1 && step >= -2));
                }
            }
            fragments++;
            release(&g);
        }
    }
    assert(fragments >= 10);
}

/* R-789 (3): in every fragment bar with anchors of the four fixtures' sentences (seeds 1 to 10), an anchor that is not a tone of the chord sounding at it is a figure: it has an
   anchor after it in its statement, and lies at most 2 semitones from the anchors before and after it. */
static void test_fragment_figures(void) {
    BlueprintPreferences only;
    blueprint_preferences_default(&only);
    memset(only.jobs, 0, sizeof only.jobs);
    only.jobs[BLUEPRINT_FUNCTION_FRAGMENT][BLUEPRINT_JOB_FRAGMENT] = 20;
    size_t checked = 0;
    for (size_t which = 0; which < FIXTURES; which++) {
        for (unsigned long seed = 1; seed <= SEEDS; seed++) {
            GrowRequest request;
            Generated g = generate(which, false, seed, &only, &request);
            if (g.blueprint->bar_count == 0 || g.blueprint->bars[4].job != GROW_JOB_FRAGMENT || g.blueprint->bars[4].anchor_count == 0) {
                release(&g);
                continue;
            }
            const GrowBlueprintBar *bar = &g.blueprint->bars[4];
            Motive keyed;
            motive_init(&keyed, request.meter);
            motive_set_key(&keyed, &request.key, MOTIVE_SKETCH_KEY_GIVEN);
            MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
            size_t chord_count = 0;
            MotiveError error;
            assert(motive_harmony_parse_in(request.knowledge, bar->chords, &request.meter, chords, &chord_count, &error) == MOTIVE_OK && chord_count > 0);
            size_t count = bar->anchor_count / 2;
            assert(bar->anchor_count == 2 * count);
            for (size_t statement = 0; statement < 2; statement++) {
                for (size_t i = 1; i < count; i++) {
                    const PlanAnchor *anchor = &bar->anchors[statement * count + i];
                    size_t at = 0;
                    for (size_t c = 0; c < chord_count; c++) {
                        at = rational_cmp(chords[c].onset, anchor->offset) <= 0 ? c : at;
                    }
                    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
                    size_t members = motive_sketch_chord_tones(&keyed, &chords[at], pcs);
                    bool tone = false;
                    for (size_t m = 0; m < members; m++) {
                        tone = tone || ((anchor->midi % 12) + 12) % 12 == (pcs[m] % 12 + 12) % 12;
                    }
                    if (!tone) {
                        assert(i + 1 < count);
                        assert(abs(anchor->midi - anchor[-1].midi) <= 2 && abs(anchor[1].midi - anchor->midi) <= 2);
                    }
                }
            }
            checked++;
            release(&g);
        }
    }
    assert(checked >= 2); /* measured: 2 of the 30 fixture and seed cases keep anchors under the figure rule */
}

/* --- through the API ----------------------------------------------------------------------------- */

static cJSON *read_request(void) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/theme/one-motive.json", NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request);
    return request;
}

static void set_string(cJSON *request, const char *name, const char *value) {
    cJSON_DeleteItemFromObjectCaseSensitive(request, name);
    assert(cJSON_AddStringToObject(request, name, value));
}

/* The MIDI number of a pitch name ("F#5", "Bb4"). */
static int midi_of_name(const char *name) {
    static const int LETTERS[7] = {9, 11, 0, 2, 4, 5, 7}; /* A to G */
    int pitch = LETTERS[name[0] - 'A'];
    const char *at = name + 1;
    for (; *at == '#' || *at == 'b'; at++) {
        pitch += *at == '#' ? 1 : -1;
    }
    return pitch + 12 * (atoi(at) + 1);
}

static void test_through_the_api(void) {
    cJSON *request = read_request();
    set_string(request, "development", "blueprint");
    assert(cJSON_AddNumberToObject(request, "seed", 1) && cJSON_AddBoolToObject(request, "midi", true));
    assert(cJSON_AddStringToObject(request, "explain", "text"));
    char *text = cJSON_PrintUnformatted(request);
    ComposerResponse first;
    UrsatzStatus status = composer_api_theme(test_context(), text, NULL, &first);
    if (status != URSATZ_OK) {
        fprintf(stderr, "development blueprint: %s at %s\n", first.error.message, first.error.path);
    }
    assert(status == URSATZ_OK);
    test_write_text("api_theme_request_generated.json", text);
    test_write_text("api_theme_response_generated.json", first.json);
    cJSON *document = cJSON_Parse(first.json);
    assert(document);
    const cJSON *brief = cJSON_GetObjectItemCaseSensitive(document, "brief");
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(brief, "development")->valuestring, "blueprint") == 0);
    const cJSON *theme = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(document, "themes"), 0);
    const cJSON *explanation = cJSON_GetObjectItemCaseSensitive(theme, "explanation");
    assert(!explanation || strstr(explanation->valuestring, "blueprint"));
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(theme, "blueprint");
    assert(cJSON_IsObject(blueprint) && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(blueprint, "bars")) == 8);
    const cJSON *sources = cJSON_GetObjectItemCaseSensitive(theme, "blueprint_sources");
    assert(cJSON_IsArray(sources) && cJSON_GetArraySize(sources) == 8 && strcmp(cJSON_GetArrayItem(sources, 0)->valuestring, "motif") == 0);
    assert(cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(blueprint, "climax")));
    assert(strstr(first.plan_json ? first.plan_json : "", "\"climax\""));

    /* The blueprint sent back with the same motif, development balanced and the theme's seed, renders the same notes. */
    cJSON *back = read_request();
    set_string(back, "development", "balanced");
    /* The run's melody range is narrowed to the climax (R-751): the top is the climax, the bottom the least of range 16 and its distance above
       the motif's lowest note (D4, 62 in the fixture), not wider than the default 60 to 84; sent back, the blueprint needs that range. */
    int climax = midi_of_name(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(blueprint, "climax"), "pitch")->valuestring);
    int low = climax - (16 > climax - 62 ? 16 : climax - 62);
    cJSON *preferences = cJSON_AddObjectToObject(back, "preferences");
    cJSON *melody = preferences ? cJSON_AddObjectToObject(preferences, "melody") : NULL;
    cJSON *range = melody ? cJSON_AddObjectToObject(melody, "range") : NULL;
    assert(range && cJSON_AddNumberToObject(range, "low", low > 60 ? low : 60) && cJSON_AddNumberToObject(range, "high", climax < 84 ? climax : 84));
    cJSON_DeleteItemFromObjectCaseSensitive(back, "seed");
    assert(cJSON_AddNumberToObject(back, "seed", cJSON_GetObjectItemCaseSensitive(theme, "seed")->valuedouble));
    assert(cJSON_AddBoolToObject(back, "midi", true));
    assert(cJSON_AddItemToObject(back, "blueprint", cJSON_Duplicate(blueprint, true)));
    char *back_text = cJSON_PrintUnformatted(back);
    ComposerResponse second;
    status = composer_api_theme(test_context(), back_text, NULL, &second);
    if (status != URSATZ_OK) {
        fprintf(stderr, "the blueprint sent back: %s at %s\n", second.error.message, second.error.path);
    }
    assert(status == URSATZ_OK);
    assert(first.midi_size == second.midi_size && memcmp(first.midi, second.midi, first.midi_size) == 0);
    composer_response_destroy(&second);
    free(back_text);
    cJSON_Delete(back);

    /* The same request twice gives the same bytes. */
    ComposerResponse again;
    assert(composer_api_theme(test_context(), text, NULL, &again) == URSATZ_OK);
    assert(strcmp(first.json, again.json) == 0 && first.midi_size == again.midi_size && memcmp(first.midi, again.midi, first.midi_size) == 0);
    composer_response_destroy(&again);
    composer_response_destroy(&first);
    cJSON_Delete(document);
    cJSON_Delete(request);
    free(text);
}

static double ratio_of(const cJSON *object) {
    return cJSON_GetObjectItemCaseSensitive(object, "numerator")->valuedouble / cJSON_GetObjectItemCaseSensitive(object, "denominator")->valuedouble;
}

/* The candidates of the generator are ranked by the critic (R-755): with blueprint.candidates 3 the response has `rejected` and the kept theme
   scores at least each rejected one; with 1 it has neither `rejected` nor `critic`. */
static void test_ranking(void) {
    for (int candidates = 1; candidates <= 3; candidates += 2) {
        cJSON *request = read_request();
        set_string(request, "development", "blueprint");
        assert(cJSON_AddNumberToObject(request, "seed", 1));
        cJSON *preferences = cJSON_AddObjectToObject(request, "preferences");
        cJSON *blueprint = preferences ? cJSON_AddObjectToObject(preferences, "blueprint") : NULL;
        assert(blueprint && cJSON_AddNumberToObject(blueprint, "candidates", candidates));
        char *text = cJSON_PrintUnformatted(request);
        ComposerResponse response;
        assert(composer_api_theme(test_context(), text, NULL, &response) == URSATZ_OK);
        cJSON *document = cJSON_Parse(response.json);
        assert(document);
        const cJSON *theme = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(document, "themes"), 0);
        const cJSON *rejected = cJSON_GetObjectItemCaseSensitive(document, "rejected");
        if (candidates == 1) {
            assert(!rejected && !cJSON_GetObjectItemCaseSensitive(theme, "critic"));
        } else {
            const cJSON *critic = cJSON_GetObjectItemCaseSensitive(theme, "critic");
            assert(cJSON_IsArray(rejected) && cJSON_GetArraySize(rejected) >= 1 && cJSON_IsObject(critic));
            double kept = ratio_of(cJSON_GetObjectItemCaseSensitive(critic, "score"));
            const cJSON *candidate;
            cJSON_ArrayForEach(candidate, rejected) {
                assert(kept >= ratio_of(cJSON_GetObjectItemCaseSensitive(candidate, "score")));
            }
        }
        cJSON_Delete(document);
        composer_response_destroy(&response);
        cJSON_Delete(request);
        free(text);
    }
}

/* The request with one or two members set (their values parsed as JSON) and development blueprint is refused at /development. */
static void refused_with(const char *member, const char *value, const char *second, const char *second_value) {
    cJSON *request = read_request();
    set_string(request, "development", "blueprint");
    const char *members[2] = {member, second};
    const char *values[2] = {value, second_value};
    for (int i = 0; i < 2; i++) {
        if (members[i]) {
            cJSON_DeleteItemFromObjectCaseSensitive(request, members[i]);
            cJSON *parsed = cJSON_Parse(values[i]);
            assert(parsed && cJSON_AddItemToObject(request, members[i], parsed));
        }
    }
    char *text = cJSON_PrintUnformatted(request);
    ComposerResponse response;
    UrsatzStatus status = composer_api_theme(test_context(), text, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, "/development") != 0 ||
        !strstr(response.error.message, "development blueprint writes an 8-bar sentence or period")) {
        fprintf(stderr, "%s=%s: %d at %s: %s\n", member ? member : "(none)", value ? value : "", (int)status, response.error.path,
                response.error.message);
    }
    assert(status == URSATZ_ERR_REQUEST && strcmp(response.error.path, "/development") == 0);
    assert(strstr(response.error.message, "development blueprint writes an 8-bar sentence or period"));
    composer_response_destroy(&response);
    cJSON_Delete(request);
    free(text);
}

static void refused(const char *member, const char *value) {
    refused_with(member, value, NULL, NULL);
}

static void test_refusals(void) {
    refused("bars", "4");
    refused_with("into", "\"hybrid\"", "hybrid", "\"antecedent+continuation\"");
    refused("chords", "[{\"bar\": 0, \"text\": \"I\"}]");
    refused("style", "\"" COMPOSER_FIXTURE_DIR "/style-fast-minor.json\"");
    refused("meter", "\"2/4\"");
    refused_with("mode", "null", "material", "\"dorian\"");
}

/* With no argument everything but the ranking runs (it writes the request and response for test_api_schema); `ranking` runs the ranking alone, a test of its own so
   that each stays well under the fast set's 30 s on a CI runner. */
int main(int argc, char **argv) {
    bool ranking_only = argc > 1 && strcmp(argv[1], "ranking") == 0;
    for (size_t i = 0; i < FIXTURES; i++) {
        char path[256];
        snprintf(path, sizeof path, "%s%s", COMPOSER_FIXTURE_DIR, FILES[i]);
        MOTIVE_OF[i] = load_motive(path);
    }
    if (ranking_only) {
        test_ranking();
    } else {
        test_drawn_blueprints();
        test_weights();
        test_fragment();
        test_fragment_figures();
        test_through_the_api();
        test_refusals();
    }
    printf("test_blueprint_generate%s: ok\n", ranking_only ? " ranking" : "");
    return 0;
}
