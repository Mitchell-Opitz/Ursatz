#include <ursatz_composer/grow_types.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <model/pitch/pitch_arithmetic.h>
#include <model/pitch/pitch_material.h>

#include <ursatz_composer/motive.h>
#include <ursatz_composer/motive_blueprint.h>
#include <ursatz_composer/theme_shape.h>

#include "grow/grow_internal.h"
#include "structure/plan_util.h"
#include "util/util.h"

/*
 * The blueprint generator (R-751, docs/blueprint-generator.md): from the motif and the K8 slot expectations of the sentence or the period
 * (R-749), the chords and the rhythm jobs of an 8-bar theme, drawn for a seed with the blueprint preferences (R-750); then, once the
 * rhythms are drawn, the climax and the sounds (grow_blueprint_generate_marks).
 */

#define GEN_BARS 8
#define GEN_ATTEMPTS 16
#define GEN_CELLS_MAX 128

static GrowResult refuse(GrowRefusal *refusal, GrowResult result, const char *path, const char *format, ...)
    __attribute__((format(printf, 4, 5)));

static GrowResult refuse(GrowRefusal *refusal, GrowResult result, const char *path, const char *format, ...) {
    if (refusal && refusal->message[0] == '\0') {
        va_list args;
        va_start(args, format);
        vsnprintf(refusal->message, sizeof refusal->message, format, args);
        va_end(args);
        snprintf(refusal->path, sizeof refusal->path, "%s", path);
        refusal->result = result;
    }
    return result;
}

/* The ideas of the theme type over the 8 bars: a unit of the type is a bar. */
typedef struct {
    const ThemeType *type;
    size_t first[THEME_TYPE_IDEA_MAX];
    size_t bars[THEME_TYPE_IDEA_MAX];
} Layout;

static bool layout_of(const GrowRequest *request, Layout *out) {
    bool sentence = request->pairing.beginning == SECTION_BEGINNING_PRESENTATION && request->pairing.ending == SECTION_ENDING_CONTINUATION;
    bool period = request->pairing.beginning == SECTION_BEGINNING_ANTECEDENT && request->pairing.ending == SECTION_ENDING_CONSEQUENT;
    if (!request->knowledge || (!sentence && !period)) {
        return false;
    }
    out->type = sentence ? knowledge_snapshot_theme_type_of(request->knowledge, "presentation", "continuation")
                         : knowledge_snapshot_theme_type_of(request->knowledge, "antecedent", "consequent");
    if (!out->type) {
        return false;
    }
    size_t at = 0;
    for (size_t i = 0; i < out->type->idea_count; i++) {
        out->first[i] = at;
        out->bars[i] = (size_t)out->type->ideas[i].units;
        at += out->bars[i];
    }
    return at == GEN_BARS;
}

static bool is_basic_slot(const ThemeTypeIdea *idea) {
    return strcmp(idea->slot, "basic") == 0;
}

/* --------------------------------------------------------------------------------------------- the chords */

/* The cells of a bar, each a chord may start on, and the length of one. */
typedef struct {
    size_t cells;
    Rational bar;
    Rational cell;
} Cells;

static bool cells_of(const PlanMeter *meter, Cells *out) {
    return harmony_rhythm_cells_per_bar(meter, &out->cells) && out->cells > 0 && plan_meter_bar_length(meter, &out->bar) == PLAN_OK &&
           rational_div_int(out->bar, (long long)out->cells, &out->cell) == RATIONAL_OK;
}

/* The index of the motive's chord sounding at the time (the last whose onset is not after it); -1 for a motive with none. */
static long chord_index_at(const Motive *motive, Rational time) {
    long found = -1;
    for (size_t i = 0; i < motive->chord_count; i++) {
        if (rational_cmp(motive->chords[i].onset, time) <= 0) {
            found = (long)i;
        }
    }
    return found;
}

/*
 * The basic idea's chords as the texts of its bars (R-751): at each cell of a bar the chord sounding at its start, a cell with the chord of
 * the cell before adding nothing; a motive with no harmony is "I" in each bar; a motive of one bar gives its second bar the chord sounding
 * at its end.
 */
static void basic_texts(const GrowRequest *request, const Cells *cells, size_t bars, char texts[][GROW_BLUEPRINT_TEXT]) {
    const Motive *motive = request->motive;
    Rational motive_bars = {0, 1};
    bool one_bar = rational_div(motive->length, cells->bar, &motive_bars) == RATIONAL_OK && rational_cmp(motive_bars, (Rational){1, 1}) <= 0;
    for (size_t bar = 0; bar < bars; bar++) {
        char *text = texts[bar];
        text[0] = '\0';
        if (motive->chord_count == 0) {
            snprintf(text, GROW_BLUEPRINT_TEXT, "I");
            continue;
        }
        long previous = -2;
        for (size_t cell = 0; cell < cells->cells; cell++) {
            Rational start;
            Rational within;
            long index;
            if (rational_mul_int(cells->bar, (long long)bar, &start) != RATIONAL_OK ||
                rational_mul_int(cells->cell, (long long)cell, &within) != RATIONAL_OK || rational_add(start, within, &start) != RATIONAL_OK) {
                break;
            }
            if (one_bar && bar >= 1) {
                index = -1; /* the chord sounding at the motive's end */
                for (size_t c = 0; c < motive->chord_count; c++) {
                    if (rational_cmp(motive->chords[c].onset, motive->length) < 0) {
                        index = (long)c;
                    }
                }
            } else {
                index = chord_index_at(motive, start);
            }
            if (index < 0 || index == previous) {
                continue;
            }
            char numeral[MOTIVE_CHORD_NUMERAL_MAX];
            if (!motive_chord_numeral(&motive->chords[index], numeral, sizeof numeral)) {
                snprintf(numeral, sizeof numeral, "I");
            }
            size_t used = strlen(text);
            if (cell == 0 || used == 0) {
                snprintf(text + used, GROW_BLUEPRINT_TEXT - used, "%s%s", used ? " " : "", numeral);
            } else {
                char at[24];
                grow_blueprint_beats_text(within, &request->meter, at, sizeof at);
                snprintf(text + used, GROW_BLUEPRINT_TEXT - used, " %s@%s", numeral, at);
            }
            previous = index;
            if (one_bar && bar >= 1) {
                break;
            }
        }
        if (text[0] == '\0') {
            snprintf(text, GROW_BLUEPRINT_TEXT, "I");
        }
    }
}

/*
 * A template's bar text (a chord text of K8, its "@k" the k-th cell of the bar) written for the meter: false when the bar has more chords
 * than cells or a chord at a cell the meter lacks.
 */
static bool template_text(const char *source, const Cells *cells, const PlanMeter *meter, char *out, size_t size) {
    char copy[GROW_BLUEPRINT_TEXT];
    size_t chords = 0;
    out[0] = '\0';
    snprintf(copy, sizeof copy, "%s", source);
    for (char *token = strtok(copy, " "); token; token = strtok(NULL, " ")) {
        char *mark = strchr(token, '@');
        size_t used = strlen(out);
        chords++;
        if (mark) {
            long cell = strtol(mark + 1, NULL, 10);
            Rational within;
            char at[24];
            if (cell < 2 || (size_t)cell > cells->cells || rational_mul_int(cells->cell, cell - 1, &within) != RATIONAL_OK) {
                return false;
            }
            *mark = '\0';
            grow_blueprint_beats_text(within, meter, at, sizeof at);
            snprintf(out + used, size - used, "%s%s@%s", used ? " " : "", token, at);
        } else {
            snprintf(out + used, size - used, "%s%s", used ? " " : "", token);
        }
    }
    return chords > 0 && chords <= cells->cells;
}

/* The semitones above the tonic of degree 1 to 7 of the key's material; the minor key's raised leading tone is degree 7 of the major scale. */
static int scale_pc(const SpelledKey *key, int degree, bool raised_seventh) {
    int steps = pitch_material_step(key->material, degree);
    if (degree == 7 && raised_seventh && pitch_material_third(key->material) == 3) {
        return 11;
    }
    return steps < 0 ? 0 : steps;
}

/* The bass of a chord of a bar's text as (scale degree, pitch class above the tonic); the minor key's V, V7 and their inversions take the raised seventh degree. */
typedef struct {
    int degree;
    int pc;
} Bass;

/* The chords of a text in order, their basses. False for a text the own-harmony syntax does not read. */
static bool basses_of(const KnowledgeSnapshot *knowledge, const char *text, const PlanMeter *meter, const SpelledKey *key, Bass *out, size_t capacity,
                      size_t *count) {
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t chord_count = 0;
    MotiveError detail;
    if (motive_harmony_parse_in(knowledge, text, meter, chords, &chord_count, &detail) != MOTIVE_OK) {
        return false;
    }
    for (size_t i = 0; i < chord_count && *count < capacity; i++) {
        int root = chords[i].degree;
        int bass = (root - 1 + 2 * chords[i].inversion) % 7 + 1;
        out[*count].degree = bass;
        out[*count].pc = scale_pc(key, bass, root == 5) + (bass == root || root != 5 ? chords[i].alteration : 0);
        out[*count].pc = (out[*count].pc % 12 + 12) % 12;
        (*count)++;
    }
    return true;
}

/* Whether two basses make an augmented or a diminished interval (read by quality: a perfect interval is 0, 5 or 7 semitones, another 1 to 4 or 8 to 11 is major or minor). */
static bool bass_clash(const Bass *a, const Bass *b) {
    int generic = ((b->degree - a->degree) % 7 + 7) % 7 + 1;
    int semitones = ((b->pc - a->pc) % 12 + 12) % 12;
    switch (generic) {
    case 1:
        return semitones != 0;
    case 4:
        return semitones != 5;
    case 5:
        return semitones != 7;
    case 2:
        return semitones != 1 && semitones != 2;
    case 3:
        return semitones != 3 && semitones != 4;
    case 6:
        return semitones != 8 && semitones != 9;
    default:
        return semitones != 10 && semitones != 11;
    }
}

/* Whether the texts of the 8 bars, in order, have no clash between neighbouring basses. */
static bool basses_fit(const KnowledgeSnapshot *knowledge, char texts[][GROW_BLUEPRINT_TEXT], const PlanMeter *meter, const SpelledKey *key) {
    Bass basses[GEN_BARS * 8];
    size_t count = 0;
    for (size_t bar = 0; bar < GEN_BARS; bar++) {
        if (texts[bar][0] && !basses_of(knowledge, texts[bar], meter, key, basses, sizeof basses / sizeof basses[0], &count)) {
            return false;
        }
    }
    for (size_t i = 0; i + 1 < count; i++) {
        if (bass_clash(&basses[i], &basses[i + 1])) {
            return false;
        }
    }
    return true;
}

/* One alternative of an idea, the chord texts of its bars written for the meter; false when it does not fit the meter's cells. */
static bool alternative_texts(const ThemeHarmonyTemplate *template, const ThemeTypeIdea *idea, const Cells *cells, const PlanMeter *meter,
                              char out[][GROW_BLUEPRINT_TEXT]) {
    if (template->restate) {
        return true;
    }
    for (size_t unit = 0; unit < template->chord_count && unit < (size_t)idea->units; unit++) {
        if (!template_text(template->chords[unit], cells, meter, out[unit], GROW_BLUEPRINT_TEXT)) {
            return false;
        }
    }
    return template->chord_count == (size_t)idea->units;
}

/* Whether the chord is a major (4) or a minor (3) triad in root position: the interval of its third; 0 for another. */
static int triad_third_in(const Motive *keyed, const MotiveSketchChord *chord) {
    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
    size_t count = motive_sketch_chord_tones(keyed, chord, pcs);
    if (count != 3 || chord->inversion != 0 || chord->seventh || chord->color || chord->alteration != 0) {
        return 0;
    }
    int third = ((pcs[1] - pcs[0]) % 12 + 12) % 12;
    int fifth = ((pcs[2] - pcs[0]) % 12 + 12) % 12;
    return fifth == 7 && (third == 3 || third == 4) ? third : 0;
}

/* Rewrites the index-th chord of a bar's text with a suffix after its numeral, the numeral in the case of its quality ("I" and "add9" in minor:
   "iadd9"; "VI@2" in major: "viadd9@2"). */
static void suffix_chord(char *text, size_t index, int third, const char *suffix) {
    char out[GROW_BLUEPRINT_TEXT];
    size_t at = 0;
    for (size_t k = 0; k < index && text[at]; k++) {
        at += strcspn(text + at, " ");
        at += strspn(text + at, " ");
    }
    size_t token = strcspn(text + at, " ");
    size_t numeral = strcspn(text + at, "@ ");
    int used = snprintf(out, sizeof out, "%.*s", (int)at, text);
    for (size_t c = 0; c < numeral && used + 1 < (int)sizeof out; c++) {
        char letter = text[at + c];
        out[used++] = third == 3 && letter >= 'A' && letter <= 'Z' ? (char)(letter + ('a' - 'A')) : letter;
    }
    out[used] = '\0';
    snprintf(out + used, sizeof out - (size_t)used, "%s%.*s%s", suffix, (int)(token - numeral), text + at + numeral, text + at + token);
    snprintf(text, GROW_BLUEPRINT_TEXT, "%s", out);
}

/* The weight of a drawn chord left plain, against its colors' (R-784). */
#define CHORD_PLAIN_WEIGHT 4

static const char *const COLOR_SUFFIX[BLUEPRINT_CHORD_COUNT] = {"add9", "maj7", "sus4"};

/* What a bar's chord texts are drawn from: the keyed motive that reads their tones, the key, the cells. */
typedef struct {
    const GrowRequest *request;
    Motive keyed;
    Cells cells;
} Coloring;

/* Whether chord i of a bar's `count` chords may take the color (R-784): add9 on a major or minor triad in root position other than V; maj7 on a
   major triad with no figure, I or IV in major, III or VI in minor; sus4 on a V or V7 that fills its bar (one chord, two cells or more). */
static bool color_fits(const Coloring *coloring, const MotiveSketchChord *chords, size_t count, size_t i, BlueprintChord color) {
    const MotiveSketchChord *chord = &chords[i];
    int third = triad_third_in(&coloring->keyed, chord);
    bool minor = pitch_material_third(coloring->request->key.material) == 3;
    switch (color) {
    case BLUEPRINT_CHORD_ADD9:
        return third != 0 && chord->degree != 5;
    case BLUEPRINT_CHORD_MAJ7:
        return third == 4 && (minor ? (chord->degree == 3 || chord->degree == 6) : (chord->degree == 1 || chord->degree == 4));
    default:
        return count == 1 && chord->degree == 5 && chord->inversion == 0 && chord->alteration == 0 && !chord->color && !chord->quality_given &&
               coloring->cells.cells >= 2;
    }
}

/* Writes a color on chord i of a bar's text (a suspended fourth rewrites the bar: "Vsus4 V@<second cell>"). */
static void color_apply(const Coloring *coloring, char *text, const MotiveSketchChord *chords, size_t i, BlueprintChord color) {
    if (color == BLUEPRINT_CHORD_SUS4) {
        char at[24];
        char out[GROW_BLUEPRINT_TEXT];
        size_t length = strcspn(text, " ");
        size_t letters = strspn(text, "IVXivx"); /* the numeral without its figure: "V" of "V7" */
        grow_blueprint_beats_text(coloring->cells.cell, &coloring->request->meter, at, sizeof at);
        snprintf(out, sizeof out, "%.*ssus4 %.*s@%s", (int)letters, text, (int)length, text, at);
        snprintf(text, GROW_BLUEPRINT_TEXT, "%s", out);
        return;
    }
    suffix_chord(text, i, triad_third_in(&coloring->keyed, &chords[i]), COLOR_SUFFIX[color]);
}

/* How many colored chords the bar texts hold. */
static size_t colored_chords(char texts[][GROW_BLUEPRINT_TEXT]) {
    size_t colored = 0;
    for (size_t bar = 0; bar < GEN_BARS; bar++) {
        for (size_t c = 0; c < BLUEPRINT_CHORD_COUNT; c++) {
            for (const char *at = texts[bar]; (at = strstr(at, COLOR_SUFFIX[c])) != NULL; at += 4) {
                colored++;
            }
        }
    }
    return colored;
}

/* Colors the chords of the drawn bars (R-784): each chord stays plain (weight 4) or takes one of its eligible colors by the preferences'
   weights; then, with fewer than two colored chords in the theme, eligible chords take add9, else maj7, else sus4 in bar order until it has two. */
static void color_chords(const GrowRequest *request, const BlueprintPreferences *preferences, const bool drawn[], const bool restated[],
                         FillRng *rng, char texts[][GROW_BLUEPRINT_TEXT]) {
    Coloring coloring;
    coloring.request = request;
    motive_init(&coloring.keyed, request->meter);
    motive_set_key(&coloring.keyed, &request->key, MOTIVE_SKETCH_KEY_GIVEN);
    if (!cells_of(&request->meter, &coloring.cells)) {
        return;
    }
    bool weighed = preferences->chords[BLUEPRINT_CHORD_ADD9] + preferences->chords[BLUEPRINT_CHORD_MAJ7] + preferences->chords[BLUEPRINT_CHORD_SUS4] > 0;
    /* Pass 0 draws the colors; pass 1 is the floor over the drawn bars, pass 2 the floor over the bars that restate the motif, when a theme has no
       two eligible chords of its own (3/4 has no suspended fourth and a V takes no add9). */
    for (int pass = 0; pass < 3; pass++) {
        for (size_t bar = 0; bar < GEN_BARS; bar++) {
            MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
            size_t count = 0;
            MotiveError detail;
            if (!(pass == 2 ? restated[bar] : drawn[bar]) || !texts[bar][0] || (pass == 0 && !weighed) || (pass > 0 && colored_chords(texts) >= 2) ||
                motive_harmony_parse_in(request->knowledge, texts[bar], &request->meter, chords, &count, &detail) != MOTIVE_OK) {
                continue;
            }
            for (size_t i = 0; i < count && (pass == 0 || colored_chords(texts) < 2); i++) {
                if (pass == 0) {
                    BlueprintChord kinds[BLUEPRINT_CHORD_COUNT];
                    unsigned weights[BLUEPRINT_CHORD_COUNT + 1];
                    size_t eligible = 0;
                    for (int c = 0; c < BLUEPRINT_CHORD_COUNT; c++) {
                        if (preferences->chords[c] > 0 && color_fits(&coloring, chords, count, i, (BlueprintChord)c)) {
                            kinds[eligible] = (BlueprintChord)c;
                            weights[eligible++] = preferences->chords[c];
                        }
                    }
                    weights[eligible] = CHORD_PLAIN_WEIGHT;
                    size_t pick = eligible > 0 ? composer_draw_weighted(rng, weights, eligible + 1) : 0;
                    if (pick < eligible) {
                        color_apply(&coloring, texts[bar], chords, i, kinds[pick]);
                    }
                } else {
                    for (int c = 0; c < BLUEPRINT_CHORD_COUNT; c++) {
                        if (color_fits(&coloring, chords, count, i, (BlueprintChord)c)) {
                            color_apply(&coloring, texts[bar], chords, i, (BlueprintChord)c);
                            break;
                        }
                    }
                }
            }
        }
    }
}

static GrowResult draw_chords(const GrowRequest *request, const Layout *layout, const Cells *cells, const BlueprintPreferences *preferences,
                              FillRng *rng, GrowBlueprint *out, GrowRefusal *refusal) {
    char basic[4][GROW_BLUEPRINT_TEXT];
    size_t basic_bars = layout->bars[0] < 4 ? layout->bars[0] : 4;
    basic_texts(request, cells, basic_bars, basic);
    for (size_t attempt = 0; attempt < GEN_ATTEMPTS; attempt++) {
        char texts[GEN_BARS][GROW_BLUEPRINT_TEXT];
        bool drawn_bar[GEN_BARS]; /* a bar of an idea that draws its own chords: not the motif's, not a restatement (R-784) */
        bool restated_bar[GEN_BARS]; /* a bar of an idea after the first that restates the motif */
        memset(texts, 0, sizeof texts);
        memset(drawn_bar, 0, sizeof drawn_bar);
        memset(restated_bar, 0, sizeof restated_bar);
        for (size_t bar = 0; bar < basic_bars; bar++) {
            snprintf(texts[bar], GROW_BLUEPRINT_TEXT, "%s", basic[bar]);
        }
        for (size_t i = 1; i < layout->type->idea_count; i++) {
            const ThemeTypeIdea *idea = &layout->type->ideas[i];
            const ThemeTypeExpect *expect = &idea->expect;
            char drawn[THEME_EXPECT_HARMONY_MAX][4][GROW_BLUEPRINT_TEXT];
            size_t fits[THEME_EXPECT_HARMONY_MAX];
            size_t fit_count = 0;
            for (size_t k = 0; k < expect->harmony_count && idea->units <= 4; k++) {
                memset(drawn[k], 0, sizeof drawn[k]);
                if (alternative_texts(&expect->harmony[k], idea, cells, &request->meter, drawn[k])) {
                    fits[fit_count++] = k;
                }
            }
            if (fit_count == 0) {
                continue;
            }
            size_t pick = fits[fill_rng_below(rng, fit_count)];
            for (size_t unit = 0; unit < (size_t)idea->units; unit++) {
                const char *text = expect->harmony[pick].restate ? basic[unit < basic_bars ? unit : 0] : drawn[pick][unit];
                snprintf(texts[layout->first[i] + unit], GROW_BLUEPRINT_TEXT, "%s", text);
                drawn_bar[layout->first[i] + unit] = !is_basic_slot(idea) && !expect->harmony[pick].restate;
                restated_bar[layout->first[i] + unit] = !drawn_bar[layout->first[i] + unit];
            }
        }
        if (basses_fit(request->knowledge, texts, &request->meter, &request->key)) {
            color_chords(request, preferences, drawn_bar, restated_bar, rng, texts);
            for (size_t bar = 0; bar < GEN_BARS; bar++) {
                snprintf(out->bars[bar].chords, GROW_BLUEPRINT_TEXT, "%s", texts[bar]);
            }
            return GROW_OK;
        }
    }
    return refuse(refusal, GROW_ERR_STUCK, "/blueprint/bars", "no blueprint chords fit the bass");
}

/* --------------------------------------------------------------------------------------------- the rhythms */

/* What a bar's rhythm is known to be before the draw: a motif bar or a cell bar, and whether it ends with exactly a half note. */
typedef struct {
    bool known;
    bool ends_half;
    bool has_line; /* the bar's rhythm is known (a motif bar or a drawn cell), in `line` */
    GrowBlueprintLine line;
} BarInfo;

/* The same rhythm as the bar before is drawn again, up to this many times, then kept (R-783). */
#define CELL_TRIES 8

/* Whether every note of a line is an eighth. */
static bool all_eighths(const GrowBlueprintLine *line) {
    for (size_t i = 0; i < line->count; i++) {
        if (line->notes[i].duration.num != 1 || line->notes[i].duration.den != 8) {
            return false;
        }
    }
    return line->count > 0;
}

/* Whether a cell as the bar after `before` repeats its rhythm, or follows a bar of eighths with a bar of eighths (R-783). */
static bool neighbours_clash(const BarInfo *before, const PlanNote *notes, size_t count) {
    GrowBlueprintLine line;
    if (!before || !before->has_line || count > GROW_BLUEPRINT_NOTES) {
        return false;
    }
    memcpy(line.notes, notes, count * sizeof(PlanNote));
    line.count = count;
    return grow_blueprint_lines_equal(&line, &before->line) || (all_eighths(&before->line) && all_eighths(&line));
}

static bool is_half(Rational duration) {
    return duration.num == 1 && duration.den == 2;
}

/* The bars of the motive's rhythm as far as the basic idea goes: whether each ends with exactly a half note. */
static void motive_info(const GrowRequest *request, const Cells *cells, BarInfo *info, size_t bars) {
    const Motive *motive = request->motive;
    for (size_t bar = 0; bar < bars; bar++) {
        Rational start;
        Rational end;
        if (rational_mul_int(cells->bar, (long long)bar, &start) != RATIONAL_OK || rational_add(start, cells->bar, &end) != RATIONAL_OK) {
            return;
        }
        for (size_t i = 0; i < motive->note_count; i++) {
            if (rational_cmp(motive->notes[i].onset, start) >= 0 && rational_cmp(motive->notes[i].onset, end) < 0) {
                info[bar].known = true;
                info[bar].ends_half = is_half(motive->notes[i].duration);
            }
        }
        if (info[bar].known) {
            grow_blueprint_motive_bar(motive, bar, cells->bar, &info[bar].line);
            info[bar].has_line = info[bar].line.count > 0;
        }
    }
}

/* The length of a beat in whole notes: the beat unit, or three of them in a compound meter. */
static Rational beat_length(const PlanMeter *meter) {
    long long den = meter->beat_unit;
    long long num = 1;
    if (meter->beat_unit == 8 && meter->beats_per_bar % 3 == 0) {
        num = 3;
    }
    return (Rational){num, den};
}

static unsigned pattern_job_of(unsigned theme_job) {
    return theme_job == THEME_JOB_RUNNING ? PATTERN_JOB_RUNNING
           : theme_job == THEME_JOB_LONG ? PATTERN_JOB_LONG
           : theme_job == THEME_JOB_SYNCOPATED ? PATTERN_JOB_SYNCOPATED
                                               : PATTERN_JOB_CADENCE;
}

/* The blueprint job a theme job of K8 draws (running to contrast), the index into BlueprintPreferences.jobs. */
static int blueprint_job_of(unsigned theme_job) {
    return theme_job == THEME_JOB_RUNNING ? BLUEPRINT_JOB_RUNNING
           : theme_job == THEME_JOB_LONG ? BLUEPRINT_JOB_LONG
           : theme_job == THEME_JOB_SYNCOPATED ? BLUEPRINT_JOB_SYNCOPATED
           : theme_job == THEME_JOB_VARIANT ? BLUEPRINT_JOB_VARIANT
           : theme_job == THEME_JOB_FRAGMENT ? BLUEPRINT_JOB_FRAGMENT
                                             : BLUEPRINT_JOB_CONTRAST;
}

static BlueprintFunction function_of(const ThemeTypeIdea *idea) {
    const char *id = idea->function->id;
    return strstr(id, "fragment") ? BLUEPRINT_FUNCTION_FRAGMENT
           : strstr(id, "contrasting") ? BLUEPRINT_FUNCTION_CONTRASTING
           : strstr(id, "cadential") ? BLUEPRINT_FUNCTION_CADENTIAL
                                     : BLUEPRINT_FUNCTION_BASIC;
}

/* A K11 cadence cell that is one note long, drawn uniformly (the last bar of a theme whose cadence is long, R-322); NULL when the meter has none. */
static const PatternEntry *whole_note_cell(const GrowRequest *request, PlanNote *out, size_t *count, FillRng *rng) {
    const PatternEntry *cells[GEN_CELLS_MAX];
    const PatternEntry *ones[GEN_CELLS_MAX];
    size_t found = composer_rhythm_cells(request->knowledge, &request->meter, PATTERN_JOB_CADENCE, cells, GEN_CELLS_MAX);
    size_t kept = 0;
    for (size_t c = 0; c < found; c++) {
        PlanNote notes[COMPOSER_RHYTHM_NOTES_MAX];
        size_t note_count = 0;
        if (composer_rhythm_cell_notes(cells[c], request->knowledge, &request->meter, notes, &note_count) && note_count == 1) {
            ones[kept++] = cells[c];
        }
    }
    if (kept == 0) {
        return NULL;
    }
    const PatternEntry *cell = ones[fill_rng_below(rng, kept)];
    return composer_rhythm_cell_notes(cell, request->knowledge, &request->meter, out, count) ? cell : NULL;
}

static GrowResult draw_rhythms(const GrowRequest *request, const Layout *layout, const Cells *cells, const BlueprintPreferences *preferences,
                               FillRng *rng, GrowBlueprint *out, GrowRefusal *refusal) {
    BarInfo info[GEN_BARS];
    GrowBlueprintLine segment;
    Rational cell_length;
    /* The fragment job needs a segment in the motif's first bar (R-782): its notes before the end of the first harmony cell, none crossing it. */
    size_t fragment_fits = grow_blueprint_fragment_of(&request->meter, request->motive, &segment, &cell_length);
    memset(info, 0, sizeof info);
    motive_info(request, cells, info, layout->bars[0]);
    for (size_t i = 1; i < layout->type->idea_count; i++) {
        const ThemeTypeIdea *idea = &layout->type->ideas[i];
        if (is_basic_slot(idea)) {
            for (size_t unit = 0; unit < (size_t)idea->units && unit < layout->bars[0]; unit++) {
                info[layout->first[i] + unit] = info[unit];
            }
        }
    }
    for (size_t i = 1; i < layout->type->idea_count; i++) {
        const ThemeTypeIdea *idea = &layout->type->ideas[i];
        const ThemeTypeExpect *expect = &idea->expect;
        BlueprintFunction function = function_of(idea);
        if (is_basic_slot(idea) || expect->job_count == 0) {
            continue;
        }
        for (size_t unit = 0; unit < (size_t)idea->units; unit++) {
            size_t bar = layout->first[i] + unit;
            unsigned bits = expect->jobs[unit];
            GrowBlueprintBar *this = &out->bars[bar];
            const BarInfo *before = bar > 0 ? &info[bar - 1] : NULL;
            /* A cell that begins with a half note follows no bar that may end with one: also a bar not known before the draw (a variant, a contrast, the second bar of a one-bar motif). */
            bool before_half = before && (!before->known || before->ends_half);
            PlanNote cell_notes[COMPOSER_RHYTHM_NOTES_MAX];
            size_t cell_count = 0;
            char path[48];
            snprintf(path, sizeof path, "/blueprint/bars/%zu/job", bar);
            if (bits == THEME_JOB_LIQUIDATION) {
                this->job = GROW_JOB_LIQUIDATION;
                info[bar] = bar > 0 ? info[bar - 1] : (BarInfo){false, false, false, {0}};
                continue;
            }
            unsigned chosen = 0;
            if (bits == THEME_JOB_CADENCE) {
                chosen = THEME_JOB_CADENCE;
            } else {
                unsigned jobs[6];
                unsigned weights[6];
                size_t candidates = 0;
                for (unsigned bit = THEME_JOB_VARIANT; bit <= THEME_JOB_FRAGMENT; bit <<= 1) {
                    if ((bits & bit) == 0 || bit == THEME_JOB_LIQUIDATION || bit == THEME_JOB_CADENCE) {
                        continue;
                    }
                    unsigned weight = preferences->jobs[function][blueprint_job_of(bit)];
                    bool cell_job = bit != THEME_JOB_VARIANT && bit != THEME_JOB_CONTRAST && bit != THEME_JOB_FRAGMENT;
                    if (weight == 0 || (bit == THEME_JOB_FRAGMENT && fragment_fits == 0) || (cell_job && !composer_rhythm_draw_cell(request->knowledge, &request->meter, pattern_job_of(bit), before_half,
                                                                  preferences->sounds[BLUEPRINT_SOUND_LONG_WEAK], false, rng, cell_notes, &cell_count))) {
                        continue;
                    }
                    jobs[candidates] = bit;
                    weights[candidates++] = weight;
                }
                /* A variant or a contrast may begin with a half note (a join of the motif's first two notes, a cell): after a bar that may end with one, a cell job is
                   preferred; the two are kept only when no cell job has weight. */
                size_t cell_jobs = 0;
                for (size_t k = 0; before_half && k < candidates; k++) {
                    cell_jobs += jobs[k] != THEME_JOB_VARIANT && jobs[k] != THEME_JOB_CONTRAST && jobs[k] != THEME_JOB_FRAGMENT;
                }
                if (before_half && cell_jobs > 0 && cell_jobs < candidates) {
                    size_t kept = 0;
                    for (size_t k = 0; k < candidates; k++) {
                        if (jobs[k] != THEME_JOB_VARIANT && jobs[k] != THEME_JOB_CONTRAST && jobs[k] != THEME_JOB_FRAGMENT) {
                            jobs[kept] = jobs[k];
                            weights[kept++] = weights[k];
                        }
                    }
                    candidates = kept;
                }
                size_t pick = composer_draw_weighted(rng, weights, candidates);
                if (pick < candidates) {
                    chosen = jobs[pick];
                } else {
                    chosen = bits & (~bits + 1u); /* the unit's first listed job: the lowest bit */
                }
            }
            if (chosen == THEME_JOB_VARIANT || chosen == THEME_JOB_CONTRAST || chosen == THEME_JOB_FRAGMENT) {
                this->job = chosen == THEME_JOB_VARIANT ? GROW_JOB_VARIANT : chosen == THEME_JOB_FRAGMENT ? GROW_JOB_FRAGMENT : GROW_JOB_CONTRAST;
                info[bar] = (BarInfo){false, false, false, {0}};
            } else if (chosen == THEME_JOB_MOTIF || chosen == THEME_JOB_LIQUIDATION) {
                this->job = chosen == THEME_JOB_MOTIF ? GROW_JOB_MOTIF : GROW_JOB_LIQUIDATION;
                info[bar] = (BarInfo){false, false, false, {0}};
            } else {
                bool whole = chosen == THEME_JOB_CADENCE && request->final_whole && bar == GEN_BARS - 1;
                const PatternEntry *cell = NULL;
                for (int attempt = 0; attempt < CELL_TRIES; attempt++) {
                    cell = whole ? whole_note_cell(request, cell_notes, &cell_count, rng)
                                 : composer_rhythm_draw_cell(request->knowledge, &request->meter, pattern_job_of(chosen), before_half,
                                                             preferences->sounds[BLUEPRINT_SOUND_LONG_WEAK], true, rng, cell_notes, &cell_count);
                    /* The same job again when the cell repeats the bar before, or follows a bar of eighths with eighths (R-783). */
                    if (!cell || whole || !neighbours_clash(before, cell_notes, cell_count)) {
                        break;
                    }
                }
                if (!cell) {
                    char meter[16];
                    snprintf(meter, sizeof meter, "%d/%d", request->meter.beats_per_bar, request->meter.beat_unit);
                    return refuse(refusal, GROW_ERR_BAD_REQUEST, path, "no rhythm for bar %zu in %s", bar, meter);
                }
                this->job = GROW_JOB_ENTRY;
                this->job_entry = cell;
                info[bar].known = true;
                info[bar].ends_half = is_half(cell_notes[cell_count - 1].duration);
                memcpy(info[bar].line.notes, cell_notes, cell_count * sizeof(PlanNote));
                info[bar].line.count = cell_count;
                info[bar].has_line = true;
            }
        }
    }
    return GROW_OK;
}

GrowResult grow_blueprint_generate(const GrowRequest *request, const BlueprintPreferences *preferences, FillRng *rng, GrowBlueprint *out,
                                   GrowRefusal *refusal) {
    BlueprintPreferences defaults;
    Layout layout;
    Cells cells;
    memset(out, 0, sizeof(*out));
    if (!request || !request->motive || !rng) {
        return GROW_ERR_NULL;
    }
    if (!preferences) {
        blueprint_preferences_default(&defaults);
        preferences = &defaults;
    }
    if (!layout_of(request, &layout) || request->bars != GEN_BARS || !cells_of(&request->meter, &cells)) {
        return refuse(refusal, GROW_ERR_BAD_REQUEST, "/development", "a blueprint is written for an 8-bar sentence or period in 4/4, 3/4 or 6/8");
    }
    out->bar_count = GEN_BARS;
    GrowResult chords = draw_chords(request, &layout, &cells, preferences, rng, out, refusal);
    if (chords != GROW_OK) {
        return chords;
    }
    return draw_rhythms(request, &layout, &cells, preferences, rng, out, refusal);
}

/* --------------------------------------------------------------------------------------------- the climax and the sounds */

#define CLIMAX_ABOVE_MOTIF 8
#define CLIMAX_ABOVE_MOTIF_LEAST 3 /* the least a climax stands above the motif's highest note when the search comes down from the cap */
#define CLIMAX_SPAN_TENTH 16       /* the climax at most a tenth above the motif's lowest note (R-775), or an eleventh when no tone is within a tenth */
#define CLIMAX_SPAN_ELEVENTH 17
#define SOUND_NONE_WEIGHT 2

/* A bar's chords as the own-harmony syntax parsed them, and the tones of one. */
typedef struct {
    Motive *keyed; /* a motive with the request's key, for the chord tones */
    const GrowRequest *request;
} Reading;

static size_t read_chords(const Reading *reading, const char *text, MotiveSketchChord *out) {
    size_t count = 0;
    MotiveError detail;
    if (motive_harmony_parse_in(reading->request->knowledge, text, &reading->request->meter, out, &count, &detail) != MOTIVE_OK) {
        return 0;
    }
    return count;
}

/* The index of the chord sounding at the offset (the last whose onset is not after it). */
static size_t sounding(const MotiveSketchChord *chords, size_t count, Rational offset) {
    size_t at = 0;
    for (size_t i = 0; i < count; i++) {
        if (rational_cmp(chords[i].onset, offset) <= 0) {
            at = i;
        }
    }
    return at;
}

/* The notes of the key: the tonic's pitch class, and whether a pitch class is of the chord. */
static int tonic_pc(const GrowRequest *request) {
    return spelled_key_tonic_pitch_class(&request->key);
}

/* The pitch of a pitch class: the octave nearest the mean, moved by octaves into [low, high]; -1 when none lies there. */
static int place_pc(int pc, int mean, int low, int high) {
    int pitch = pc + 12 * ((mean - pc + (mean >= pc ? 6 : -6)) / 12);
    while (pitch > high) {
        pitch -= 12;
    }
    while (pitch < low) {
        pitch += 12;
    }
    return pitch >= low && pitch <= high ? pitch : -1;
}

/* What the marks know of the theme while they are placed. */
typedef struct {
    const GrowRequest *request;
    const BlueprintPreferences *preferences;
    const GrowBlueprintDraw *drawn;
    const Layout *layout;
    GrowBlueprint *out;
    Motive keyed;
    int mean;      /* the mean pitch of the basic motive's notes */
    int low;       /* the lowest an anchor may lie */
    int high;      /* the highest: one below the climax */
    Rational beat; /* a beat of the meter */
    Cells cells;
    bool taken[GEN_BARS];
    unsigned kind[GEN_BARS]; /* the sound a bar took (THEME_SOUND_*), 0 for none */
    bool once[BLUEPRINT_SOUND_COUNT];
} Marks;

/* Whether an anchor or an event at the offset of a bar could still be added. */
static bool room(const GrowBlueprintBar *bar, size_t anchors, size_t events) {
    return bar->anchor_count + anchors <= GROW_BLUEPRINT_ANCHORS && bar->event_count + events <= GROW_BLUEPRINT_EVENTS;
}

static void add_anchor(GrowBlueprintBar *bar, Rational offset, int midi) {
    bar->anchors[bar->anchor_count].offset = offset;
    bar->anchors[bar->anchor_count++].midi = midi;
}

static void add_event(GrowBlueprintBar *bar, Rational offset, PlanEventType type) {
    bar->events[bar->event_count].offset = offset;
    bar->events[bar->event_count++].type = type;
}

/* Whether the offset of the bar is the climax's own note, which no other mark may take (the climax's pitch wins over an anchor there). */
static bool is_climax(const Marks *marks, size_t bar, Rational offset) {
    /* The climax's note, and every note before it in its bar: the melody climbs to the climax from the chord tones, with no anchor in the way (an anchor
       a few notes before the climax leaves the melody stage no line to it). */
    return marks->out->has_climax && marks->out->climax_bar == bar && rational_cmp(offset, marks->out->climax_at) <= 0;
}

/* The index of the note of the bar's drawn rhythm that starts at the offset; -1 for none. */
static long note_at_offset(const Marks *marks, size_t bar, Rational offset) {
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    for (size_t i = 0; marks->drawn->known[bar] && i < line->count; i++) {
        if (rational_cmp(line->notes[i].offset, offset) == 0) {
            return (long)i;
        }
    }
    return -1;
}

/* The longest note of the bar's rhythm, the first of equals, from `from` on; -1 when there is none. */
static long longest_note(const Marks *marks, size_t bar, Rational from) {
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    long best = -1;
    for (size_t i = 0; marks->drawn->known[bar] && i < line->count; i++) {
        if (rational_cmp(line->notes[i].offset, from) >= 0 && (best < 0 || rational_cmp(line->notes[i].duration, line->notes[best].duration) > 0)) {
            best = (long)i;
        }
    }
    return best;
}

/* The chord tones of a parsed chord, as the pitch classes of the sounding chord. */
static size_t tones_of(Marks *marks, const MotiveSketchChord *chord, int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX]) {
    return motive_sketch_chord_tones(&marks->keyed, chord, pcs);
}

/* Whether the chord is a major (4) or a minor (3) triad: the interval of its third; 0 for another. */
static int triad_third(Marks *marks, const MotiveSketchChord *chord) {
    return triad_third_in(&marks->keyed, chord);
}

/* Rewrites the first chord of the bar's text with a suffix, the numeral in the case of its quality ("I" and "add9" in minor: "iadd9"). */
static void suffix_first_chord(char *text, int third, const char *suffix) {
    suffix_chord(text, 0, third, suffix);
}

/* The step above a pitch class in the key's natural scale, in semitones. */
static int step_above(const Marks *marks, int pc) {
    int rel = ((pc - tonic_pc(marks->request)) % 12 + 12) % 12;
    for (int up = 1; up <= 3; up++) {
        if (pitch_material_contains(marks->request->key.material, rel + up)) {
            return up;
        }
    }
    return 2;
}

/* Where the line is about to be in a bar (R-751): the motif's mean pitch near the start, rising toward the climax and falling back after it, so an anchor does not
   ask the melody for a leap to or from the climax. */
static int target_of(const Marks *marks, size_t bar) {
    int top = marks->high + 1;
    size_t climax = marks->out->climax_bar;
    if (bar < climax) {
        return marks->mean + (top - marks->mean) * (int)(bar > 1 ? bar - 1 : 0) / (int)(climax > 1 ? climax : 1) * 7 / 10;
    }
    if (bar == climax) {
        return top - 3;
    }
    size_t last = marks->out->bar_count - 1;
    return marks->mean + (top - marks->mean) * (int)(last - bar) / (int)(last - climax + 1) * 7 / 10;
}

/* Whether a pitch is one of the tones (pitch classes pcs[0] to pcs[members - 1]) of a chord. */
static bool is_chord_tone(int midi, const int *pcs, size_t members) {
    for (size_t m = 0; m < members; m++) {
        if (util_pitch_class(midi) == (pcs[m] % 12 + 12) % 12) {
            return true;
        }
    }
    return false;
}

/* The pitch of the chord tone nearest the mean pitch (placed by the octave rule, with `above` semitones of room under the top), the chord's pcs given. */
static int nearest_tone(const Marks *marks, int mean, const int pcs[], size_t count, int above, int *pc_out) {
    int best = -1;
    for (size_t i = 0; i < count; i++) {
        int pitch = place_pc(pcs[i], mean, marks->low, marks->high - above);
        if (pitch >= 0 && (best < 0 || abs(pitch - mean) < abs(best - mean))) {
            best = pitch;
            *pc_out = pcs[i];
        }
    }
    return best;
}

/* An appoggiatura on the bar's first note, resolving to the second (the same chord span): the chord tone c nearest the mean, the first note a scale step above it. */
static bool sound_appoggiatura(Marks *marks, size_t bar) {
    GrowBlueprintBar *this = &marks->out->bars[bar];
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t count = read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords);
    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
    if (count == 0 || !marks->drawn->known[bar] || line->count < 2 || !room(this, 2, 1) ||
        sounding(chords, count, line->notes[1].offset) != sounding(chords, count, line->notes[0].offset)) {
        return false;
    }
    if (is_climax(marks, bar, line->notes[0].offset) || is_climax(marks, bar, line->notes[1].offset)) {
        return false;
    }
    size_t members = tones_of(marks, &chords[sounding(chords, count, line->notes[0].offset)], pcs);
    /* The first note is a dissonance: the nearest chord tone whose step above is no tone of the chord (over V7 the step above the
       seventh is the root), else none. */
    int rest[MOTIVE_SKETCH_CHORD_TONES_MAX];
    size_t left = members;
    memcpy(rest, pcs, members * sizeof(int));
    int tone = -1;
    int step = 0;
    while (left > 0) {
        int pc = 0;
        tone = nearest_tone(marks, target_of(marks, bar), rest, left, 3, &pc);
        if (tone < 0) {
            break;
        }
        step = step_above(marks, pc);
        if (tone + step <= marks->high && !is_chord_tone(tone + step, pcs, members)) {
            break;
        }
        tone = -1;
        for (size_t i = 0; i < left; i++) {
            if (rest[i] == pc) {
                rest[i] = rest[--left];
                break;
            }
        }
    }
    if (tone < 0) {
        return false;
    }
    add_anchor(this, line->notes[0].offset, tone + step);
    add_anchor(this, line->notes[1].offset, tone);
    add_event(this, line->notes[0].offset, PLAN_EVENT_APPOGGIATURA);
    return true;
}

/* Whether the first chord of a bar's text already carries a color suffix (a drawn color chord, R-784). */
static bool first_chord_has(const char *text, const char *suffix) {
    const char *found = strstr(text, suffix);
    return found && (size_t)(found - text) < strcspn(text, " ");
}

/* A ninth on the downbeat over a major or minor triad in root position held a beat or more: the chord gains add9, the first note the ninth, the second the root. */
static bool sound_ninth(Marks *marks, size_t bar) {
    GrowBlueprintBar *this = &marks->out->bars[bar];
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t count = read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords);
    if (count == 0 || !marks->drawn->known[bar] || line->count < 2 || !room(this, 2, 1) || line->notes[0].offset.num != 0 ||
        rational_cmp(line->notes[0].duration, marks->beat) < 0 || sounding(chords, count, line->notes[1].offset) != 0) {
        return false; /* the ninth resolves to the root on the second note of the chord's span: a bar of one note has none */
    }
    if (is_climax(marks, bar, line->notes[0].offset) || is_climax(marks, bar, line->notes[1].offset)) {
        return false;
    }
    /* A chord that is add9 already keeps its text: the sound does not add the suffix again. */
    bool had = first_chord_has(this->chords, "add9");
    int third = triad_third(marks, &chords[0]);
    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
    if ((third == 0 && !had) || tones_of(marks, &chords[0], pcs) < 1) {
        return false;
    }
    int root = place_pc(pcs[0], target_of(marks, bar), marks->low, marks->high - 2);
    if (root < 0) {
        return false;
    }
    add_anchor(this, line->notes[0].offset, root + 2);
    add_event(this, line->notes[0].offset, PLAN_EVENT_APPOGGIATURA);
    add_anchor(this, line->notes[1].offset, root);
    if (!had) {
        suffix_first_chord(this->chords, third, "add9");
    }
    return true;
}

/* A major seventh on the bar's longest note: over I or IV in major, III or VI in minor in root position, the chord gains maj7. */
static bool sound_major_seventh(Marks *marks, size_t bar) {
    GrowBlueprintBar *this = &marks->out->bars[bar];
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t count = read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords);
    bool minor = pitch_material_third(marks->request->key.material) == 3;
    long note = longest_note(marks, bar, (Rational){0, 1});
    if (count == 0 || note < 0 || !room(this, 1, 0) || is_climax(marks, bar, marks->drawn->rhythm[bar].notes[note].offset)) {
        return false;
    }
    int degree = chords[0].degree;
    bool had = first_chord_has(this->chords, "maj7"); /* a maj7 drawn already: no second suffix */
    int third = had ? 4 : triad_third(marks, &chords[0]);
    bool fits = minor ? (degree == 3 || degree == 6) : (degree == 1 || degree == 4);
    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
    if (!fits || third != 4 || tones_of(marks, &chords[0], pcs) < 1) {
        return false;
    }
    int seventh = place_pc((pcs[0] + 11) % 12, target_of(marks, bar), marks->low, marks->high);
    if (seventh < 0) {
        return false;
    }
    add_anchor(this, marks->drawn->rhythm[bar].notes[note].offset, seventh);
    if (!had) {
        suffix_first_chord(this->chords, third, "maj7");
    }
    return true;
}

/* A suspended fourth over a dominant that fills the bar: Vsus4 for the first cell, the note there the tonic, the first note of the second cell the leading tone. */
static bool sound_sus4(Marks *marks, size_t bar) {
    GrowBlueprintBar *this = &marks->out->bars[bar];
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t count = read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords);
    bool had = strstr(this->chords, "sus4") != NULL; /* a suspended fourth drawn already ("Vsus4 V@2"): no second rewrite */
    if (count != (had ? 2u : 1u) || chords[0].degree != 5 || chords[0].inversion != 0 || chords[0].alteration != 0 || marks->cells.cells < 2 ||
        !marks->drawn->known[bar] || !room(this, 2, 0) || note_at_offset(marks, bar, (Rational){0, 1}) < 0) {
        return false;
    }
    Rational second = marks->cells.cell;
    long next = -1;
    for (size_t i = 0; i < line->count && next < 0; i++) {
        if (rational_cmp(line->notes[i].offset, second) >= 0 && rational_cmp(line->notes[i].offset, marks->cells.bar) < 0) {
            next = (long)i;
        }
    }
    int tonic = place_pc(tonic_pc(marks->request), target_of(marks, bar), marks->low, marks->high);
    int leading = place_pc((tonic_pc(marks->request) + 11) % 12, target_of(marks, bar), marks->low, marks->high);
    if (next < 0 || tonic < 0 || leading < 0 || is_climax(marks, bar, (Rational){0, 1}) || is_climax(marks, bar, line->notes[next].offset)) {
        return false;
    }
    char at[24];
    grow_blueprint_beats_text(second, &marks->request->meter, at, sizeof at);
    char text[GROW_BLUEPRINT_TEXT];
    size_t length = strcspn(this->chords, " ");
    size_t letters = strspn(this->chords, "IVXivx"); /* the numeral without its figure: "V" of "V7" */
    snprintf(text, sizeof text, "%.*ssus4 %.*s@%s", (int)letters, this->chords, (int)length, this->chords, at);
    if (!had) {
        snprintf(this->chords, GROW_BLUEPRINT_TEXT, "%s", text);
    }
    add_anchor(this, (Rational){0, 1}, tonic);
    add_anchor(this, line->notes[next].offset, leading);
    return true;
}

/* The leading tone on the bar's last note over V or V7, the final tonic a semitone above it on the next bar's first note. */
static bool sound_leading_tone(Marks *marks, size_t bar) {
    GrowBlueprintBar *this = &marks->out->bars[bar];
    const GrowBlueprintLine *line = &marks->drawn->rhythm[bar];
    MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
    size_t count = read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords);
    if (count == 0 || !marks->drawn->known[bar] || line->count == 0 || bar + 1 >= marks->out->bar_count || !marks->drawn->known[bar + 1] ||
        marks->drawn->rhythm[bar + 1].count == 0 || marks->taken[bar + 1] || !room(this, 1, 0) || !room(&marks->out->bars[bar + 1], 1, 0)) {
        return false;
    }
    const PlanNote *last = &line->notes[line->count - 1];
    const MotiveSketchChord *chord = &chords[sounding(chords, count, last->offset)];
    int leading = place_pc((tonic_pc(marks->request) + 11) % 12, target_of(marks, bar), marks->low, marks->high - 1);
    if (chord->degree != 5 || chord->alteration != 0 || leading < 0 || is_climax(marks, bar, last->offset) ||
        is_climax(marks, bar + 1, marks->drawn->rhythm[bar + 1].notes[0].offset)) {
        return false;
    }
    add_anchor(this, last->offset, leading);
    add_anchor(&marks->out->bars[bar + 1], marks->drawn->rhythm[bar + 1].notes[0].offset, leading + 1);
    marks->taken[bar + 1] = true;
    return true;
}

static bool sound_realize(Marks *marks, unsigned kind, size_t bar) {
    switch (kind) {
    case THEME_SOUND_NINTH_DOWNBEAT:
        return sound_ninth(marks, bar);
    case THEME_SOUND_SUS4_DOMINANT:
        return sound_sus4(marks, bar);
    case THEME_SOUND_APPOGGIATURA:
        return sound_appoggiatura(marks, bar);
    case THEME_SOUND_MAJOR_SEVENTH:
        return sound_major_seventh(marks, bar);
    default:
        return sound_leading_tone(marks, bar);
    }
}

static BlueprintSound sound_index(unsigned kind) {
    return kind == THEME_SOUND_NINTH_DOWNBEAT ? BLUEPRINT_SOUND_NINTH_DOWNBEAT
           : kind == THEME_SOUND_SUS4_DOMINANT ? BLUEPRINT_SOUND_SUS4_DOMINANT
           : kind == THEME_SOUND_APPOGGIATURA ? BLUEPRINT_SOUND_APPOGGIATURA
           : kind == THEME_SOUND_MAJOR_SEVENTH ? BLUEPRINT_SOUND_MAJOR_SEVENTH
                                               : BLUEPRINT_SOUND_LEADING_TONE;
}

/* A pitch moved by diatonic steps of the key (up for a positive count, down for a negative one). */
static int scale_move(const Marks *marks, int pitch, int steps) {
    int direction = steps > 0 ? 1 : -1;
    for (int left = steps * direction; left > 0; left--) {
        do {
            pitch += direction;
        } while (!pitch_material_contains(marks->request->key.material, ((pitch - tonic_pc(marks->request)) % 12 + 12) % 12));
    }
    return pitch;
}

/*
 * The anchors of each fragment bar (R-782): the segment's motif pitches in two statements, the first moved by one pair's first step count, the
 * second by its second (+1 and +2, else +2 and +3, else -1 and -2). A pair fits when each statement's first note is a tone of the chord sounding
 * there, every later note that is not a tone of the chord sounding at it has a note after it in the statement and lies at most 2 semitones from
 * the notes before and after it (a figure, not a stuck leap), and every anchor lies in [low, high]; the first that fits is written, none: no
 * anchor. The bar is taken for the sounds.
 */
static void place_fragments(Marks *marks) {
    static const int PAIRS[3][2] = {{1, 2}, {2, 3}, {-1, -2}};
    GrowBlueprintLine segment;
    Rational cell;
    size_t count = grow_blueprint_fragment_of(&marks->request->meter, marks->request->motive, &segment, &cell);
    for (size_t bar = 0; bar < marks->out->bar_count; bar++) {
        GrowBlueprintBar *this = &marks->out->bars[bar];
        MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
        if (this->job != GROW_JOB_FRAGMENT) {
            continue;
        }
        marks->taken[bar] = true;
        size_t chord_count = count > 0 ? read_chords(&(Reading){&marks->keyed, marks->request}, this->chords, chords) : 0;
        if (chord_count == 0 || !room(this, 2 * count, 0)) {
            continue;
        }
        for (size_t p = 0; p < 3; p++) {
            int pitches[2][GROW_BLUEPRINT_ANCHORS];
            Rational offsets[2][GROW_BLUEPRINT_ANCHORS];
            bool fits = true;
            for (size_t statement = 0; fits && statement < 2; statement++) {
                for (size_t i = 0; fits && i < count; i++) {
                    offsets[statement][i] = segment.notes[i].offset;
                    pitches[statement][i] = scale_move(marks, segment.notes[i].midi, PAIRS[p][statement]);
                    fits = (statement == 0 || rational_add(segment.notes[i].offset, cell, &offsets[statement][i]) == RATIONAL_OK) &&
                           pitches[statement][i] >= marks->low && pitches[statement][i] <= marks->high &&
                           !is_climax(marks, bar, offsets[statement][i]);
                }
                if (fits) {
                    int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
                    size_t members = tones_of(marks, &chords[sounding(chords, chord_count, offsets[statement][0])], pcs);
                    fits = is_chord_tone(pitches[statement][0], pcs, members);
                    for (size_t i = 1; fits && i < count; i++) {
                        int tones[MOTIVE_SKETCH_CHORD_TONES_MAX];
                        size_t m = tones_of(marks, &chords[sounding(chords, chord_count, offsets[statement][i])], tones);
                        if (!is_chord_tone(pitches[statement][i], tones, m)) {
                            fits = i + 1 < count && abs(pitches[statement][i] - pitches[statement][i - 1]) <= 2 &&
                                   abs(pitches[statement][i + 1] - pitches[statement][i]) <= 2;
                        }
                    }
                }
            }
            for (size_t statement = 0; fits && statement < 2; statement++) {
                for (size_t i = 0; i < count; i++) {
                    add_anchor(this, offsets[statement][i], pitches[statement][i]);
                }
            }
            if (fits) {
                break;
            }
        }
    }
}

/* Whether a theme may have the sound more than once: the ninth and the appoggiatura repeat (R-784), the others sound once. */
static bool repeatable(unsigned kind) {
    return kind == THEME_SOUND_APPOGGIATURA || kind == THEME_SOUND_NINTH_DOWNBEAT;
}

/* The sounds of the K8 places in bar order, the basic-slot ideas left out. */
static void place_sounds(Marks *marks, FillRng *rng) {
    for (size_t i = 1; i < marks->layout->type->idea_count; i++) {
        const ThemeTypeIdea *idea = &marks->layout->type->ideas[i];
        if (is_basic_slot(idea)) {
            continue;
        }
        for (size_t unit = 0; unit < (size_t)idea->units; unit++) {
            size_t bar = marks->layout->first[i] + unit;
            unsigned allowed = idea->expect.sounds[unit];
            /* A variant bar follows its source's sound (R-784): the source bar's kind, when a bar may repeat it and the unit allows it, tried first. */
            size_t source = SIZE_MAX;
            if (strncmp(marks->drawn->source[bar], "variant:", 8) == 0) {
                source = (size_t)strtoul(marks->drawn->source[bar] + 8, NULL, 10);
            }
            unsigned followed = source < GEN_BARS ? marks->kind[source] : 0;
            if (!marks->taken[bar] && followed != 0 && repeatable(followed) && (allowed & followed) != 0 && sound_realize(marks, followed, bar)) {
                marks->kind[bar] = followed;
                marks->taken[bar] = true;
                continue;
            }
            unsigned kinds[5];
            unsigned weights[6];
            size_t count = 0;
            for (unsigned bit = THEME_SOUND_NINTH_DOWNBEAT; bit <= THEME_SOUND_LEADING_TONE; bit <<= 1) {
                BlueprintSound index = sound_index(bit);
                bool repeats = repeatable(bit);
                if ((allowed & bit) == 0 || (!repeats && marks->once[index]) || marks->preferences->sounds[index] == 0) {
                    continue;
                }
                kinds[count] = bit;
                weights[count++] = marks->preferences->sounds[index];
            }
            if (marks->taken[bar] || count == 0) {
                continue;
            }
            weights[count] = SOUND_NONE_WEIGHT;
            size_t pick = composer_draw_weighted(rng, weights, count + 1);
            if (pick < count && sound_realize(marks, kinds[pick], bar)) {
                marks->once[sound_index(kinds[pick])] = true;
                marks->kind[bar] = kinds[pick];
                marks->taken[bar] = true;
            }
        }
    }
}

/* The climax bars of the K8 units: a bar index each, with the weight the preferences give (m6 the bar 5, m7 the bar 6). */
static size_t climax_bars(const Marks *marks, size_t bars[], unsigned weights[]) {
    size_t count = 0;
    for (size_t i = 0; i < marks->layout->type->idea_count; i++) {
        const ThemeTypeIdea *idea = &marks->layout->type->ideas[i];
        for (size_t unit = 0; unit < (size_t)idea->units; unit++) {
            if ((idea->expect.climax >> unit) & 1u) {
                size_t bar = marks->layout->first[i] + unit;
                bars[count] = bar;
                weights[count++] = bar == 5 ? marks->preferences->climax[0] : bar == 6 ? marks->preferences->climax[1] : 1;
            }
        }
    }
    return count;
}

GrowResult grow_blueprint_generate_marks(const GrowRequest *request, const BlueprintPreferences *preferences, const GrowBlueprintDraw *drawn,
                                         FillRng *rng, GrowBlueprint *out, int *melody_low, int *melody_high, GrowRefusal *refusal) {
    BlueprintPreferences defaults;
    Layout layout;
    Marks *marks = NULL;
    if (!request || !request->motive || !drawn || !rng || !out || !melody_low || !melody_high) {
        return GROW_ERR_NULL;
    }
    if (!preferences) {
        blueprint_preferences_default(&defaults);
        preferences = &defaults;
    }
    if (!layout_of(request, &layout) || request->motive->note_count == 0) {
        return refuse(refusal, GROW_ERR_BAD_REQUEST, "/development", "a blueprint is written for an 8-bar sentence or period");
    }
    marks = calloc(1, sizeof(*marks));
    if (!marks) {
        return GROW_ERR_ALLOC;
    }
    marks->request = request;
    marks->preferences = preferences;
    marks->drawn = drawn;
    marks->layout = &layout;
    marks->out = out;
    marks->beat = beat_length(&request->meter);
    motive_init(&marks->keyed, request->meter);
    motive_set_key(&marks->keyed, &request->key, MOTIVE_SKETCH_KEY_GIVEN);
    if (!cells_of(&request->meter, &marks->cells)) {
        free(marks);
        return refuse(refusal, GROW_ERR_BAD_REQUEST, "/development", "a blueprint is written in 4/4, 3/4 or 6/8");
    }
    int highest = -1;
    int lowest = 128;
    long total = 0;
    for (size_t i = 0; i < request->motive->note_count; i++) {
        int pitch = motive_pitch(request->motive, i);
        highest = pitch > highest ? pitch : highest;
        lowest = pitch < lowest ? pitch : lowest;
        total += pitch;
    }
    marks->mean = (int)(total / (long)request->motive->note_count);
    /* The climax. */
    size_t bars[THEME_TYPE_IDEA_MAX * 2];
    unsigned weights[THEME_TYPE_IDEA_MAX * 2];
    size_t count = climax_bars(marks, bars, weights);
    GrowResult result = GROW_OK;
    if (count == 0) {
        result = refuse(refusal, GROW_ERR_BAD_REQUEST, "/blueprint/climax", "the theme type has no climax unit");
    } else {
        size_t pick = composer_draw_weighted(rng, weights, count);
        size_t bar = bars[pick < count ? pick : count - 1];
        long note = longest_note(marks, bar, marks->beat);
        note = note >= 0 ? note : (drawn->known[bar] && drawn->rhythm[bar].count > 0 ? 0 : -1);
        MotiveSketchChord chords[MOTIVE_MAX_CHORDS];
        size_t chord_count = note >= 0 ? read_chords(&(Reading){&marks->keyed, request}, out->bars[bar].chords, chords) : 0;
        if (note < 0 || chord_count == 0) {
            result = refuse(refusal, GROW_ERR_STUCK, "/blueprint/climax", "no note of bar %zu can hold the climax", bar);
        } else {
            Rational at = drawn->rhythm[bar].notes[note].offset;
            int pcs[MOTIVE_SKETCH_CHORD_TONES_MAX];
            size_t members = tones_of(marks, &chords[sounding(chords, chord_count, at)], pcs);
            int climax = -1;
            /* R-781 (1): inside a tenth of the motif's lowest note when a chord tone allows, then an eleventh: the lowest tone a sixth or more
               above the motif's top, else the highest tone down to a third above it. Only then the old search up to the melody's top. */
            const int caps[2] = {lowest + CLIMAX_SPAN_TENTH, lowest + CLIMAX_SPAN_ELEVENTH};
            for (int c = 0; c < 2 && climax < 0; c++) {
                int cap = caps[c] < *melody_high ? caps[c] : *melody_high;
                for (int midi = highest + CLIMAX_ABOVE_MOTIF; climax < 0 && midi <= cap; midi++) {
                    climax = is_chord_tone(midi, pcs, members) ? midi : climax;
                }
                for (int midi = cap; climax < 0 && midi >= highest + CLIMAX_ABOVE_MOTIF_LEAST; midi--) {
                    climax = is_chord_tone(midi, pcs, members) ? midi : climax;
                }
            }
            for (int midi = highest + CLIMAX_ABOVE_MOTIF; climax < 0 && midi <= *melody_high; midi++) {
                climax = is_chord_tone(midi, pcs, members) ? midi : climax;
            }
            if (climax < 0) {
                result = refuse(refusal, GROW_ERR_STUCK, "/blueprint/climax", "no chord tone of bar %zu lies %d to %d semitones above the motif",
                                bar, CLIMAX_ABOVE_MOTIF, *melody_high - highest);
            } else {
                out->has_climax = true;
                out->climax_bar = bar;
                out->climax_at = at;
                out->climax_midi = climax;
                util_pitch_name(climax, util_key_prefers_flats(tonic_pc(request), request->key.material), out->climax_name, sizeof out->climax_name);
                int span = (int)preferences->range > climax - lowest ? (int)preferences->range : climax - lowest;
                *melody_high = climax;
                *melody_low = climax - span;
                marks->high = climax - 1;
                marks->low = *melody_low;
                place_fragments(marks);
                place_sounds(marks, rng);
            }
        }
    }
    free(marks);
    return result;
}

/* --------------------------------------------------------------------------------------------- the echo */

/* Whether the bar belongs to a basic-slot idea of a sentence or a period: a restatement of the motif, which a request's blueprint gives no rhythm. */
static bool restates_motif(const SectionPairing *pairing, size_t bar, size_t bars) {
    if (pairing->beginning == SECTION_BEGINNING_PRESENTATION) {
        return bar < bars / 2;
    }
    return bar < bars / 4 || (bar >= bars / 2 && bar < bars * 3 / 4);
}

/* The rhythm text of one bar's line ("x:q x:e x:e x:h"), NULL when it cannot be written; the caller frees it. */
static char *rhythm_text_of(const GrowBlueprintLine *line, const PlanMeter *meter) {
    Motive motive;
    motive_init(&motive, *meter);
    motive.form = MOTIVE_SKETCH_FORM_RHYTHM;
    for (size_t i = 0; i < line->count && i < MOTIVE_MAX_NOTES; i++) {
        MotiveSketchNote *note = &motive.notes[motive.note_count++];
        note->pitch = MOTIVE_SKETCH_PITCH_UNKNOWN;
        note->onset = line->notes[i].offset;
        note->duration = line->notes[i].duration;
        rational_add(note->onset, note->duration, &motive.length);
    }
    return motive_to_rhythm_text(&motive);
}

cJSON *grow_blueprint_write_sources(const char source[][GROW_BLUEPRINT_SOURCE], size_t bars) {
    cJSON *array = cJSON_CreateArray();
    for (size_t bar = 0; array && bar < bars; bar++) {
        cJSON *item = cJSON_CreateString(source[bar]);
        if (!item || !cJSON_AddItemToArray(array, item)) {
            cJSON_Delete(item);
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

cJSON *grow_blueprint_write(const GrowBlueprint *blueprint, const GrowBlueprintLine rhythm[], const bool known[], const SectionPairing *pairing,
                            const PlanMeter *meter, const SpelledKey *key) {
    static const char *const EVENTS[] = {"appoggiatura", "suspension", "passing", "neighbor", "escape", "anticipation", "retardation"};
    bool flats = util_key_prefers_flats(spelled_key_tonic_pitch_class(key), key->material);
    cJSON *root = cJSON_CreateObject();
    cJSON *bars = root ? cJSON_AddArrayToObject(root, "bars") : NULL;
    bool ok = root && bars;
    for (size_t b = 0; ok && b < blueprint->bar_count; b++) {
        const GrowBlueprintBar *bar = &blueprint->bars[b];
        cJSON *item = cJSON_CreateObject();
        ok = item && cJSON_AddItemToArray(bars, item);
        if (!ok) {
            cJSON_Delete(item);
            break;
        }
        ok = !bar->chords[0] || cJSON_AddStringToObject(item, "chords", bar->chords);
        if (ok && known[b] && !restates_motif(pairing, b, blueprint->bar_count)) {
            char *text = rhythm_text_of(&rhythm[b], meter);
            ok = text && cJSON_AddStringToObject(item, "rhythm", text);
            free(text);
        }
        cJSON *anchors = ok && bar->anchor_count > 0 ? cJSON_AddArrayToObject(item, "anchors") : NULL;
        for (size_t a = 0; ok && anchors && a < bar->anchor_count; a++) {
            char at[24];
            char name[16];
            cJSON *anchor = cJSON_CreateObject();
            grow_blueprint_beats_text(bar->anchors[a].offset, meter, at, sizeof at);
            pitch_name_of_midi(bar->anchors[a].midi, flats, name, sizeof name);
            ok = anchor && cJSON_AddStringToObject(anchor, "at", at) && cJSON_AddStringToObject(anchor, "pitch", name) &&
                 cJSON_AddItemToArray(anchors, anchor);
            if (!ok) {
                cJSON_Delete(anchor);
            }
        }
        cJSON *events = ok && bar->event_count > 0 ? cJSON_AddArrayToObject(item, "events") : NULL;
        for (size_t e = 0; ok && events && e < bar->event_count; e++) {
            char at[24];
            cJSON *event = cJSON_CreateObject();
            grow_blueprint_beats_text(bar->events[e].offset, meter, at, sizeof at);
            ok = event && cJSON_AddStringToObject(event, "at", at) && cJSON_AddStringToObject(event, "type", EVENTS[bar->events[e].type]) &&
                 cJSON_AddItemToArray(events, event);
            if (!ok) {
                cJSON_Delete(event);
            }
        }
    }
    if (ok && blueprint->has_climax) {
        char at[24];
        cJSON *climax = cJSON_AddObjectToObject(root, "climax");
        grow_blueprint_beats_text(blueprint->climax_at, meter, at, sizeof at);
        ok = climax && cJSON_AddNumberToObject(climax, "bar", (double)blueprint->climax_bar) && cJSON_AddStringToObject(climax, "at", at) &&
             cJSON_AddStringToObject(climax, "pitch", blueprint->climax_name);
    }
    if (!ok) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}
