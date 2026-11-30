#ifndef URSATZ_COMPOSER_GROW_INTERNAL_H
#define URSATZ_COMPOSER_GROW_INTERNAL_H

#include <ursatz_composer/grow_types.h>
#include <ursatz_composer/motive_blueprint.h>
#include <ursatz_composer/motive_develop.h>
#include <ursatz_composer/variant_registry.h>

#include <theory/knowledge/knowledge_snapshot.h>

#include "motive/motive_fidelity.h"
#include "structure/plan_util.h"

/* The bars the material section holds: room for the motive and every motive made from it. */
#define GROW_MATERIAL_BARS 8
#define GROW_THEME_NAME "theme"
#define GROW_ACCOMPANIMENT_NAME "acc"
/* The material nodes of the slot motives: "s1" contrasting, "s2" continuation, "s3" cadential (grow.h GrowSlot). */

#define GROW_PAYLOAD_MAGIC 0x47525731UL
/* Fragments of the basic idea are this many notes at most; the first is the leading ones of the motive. */
#define GROW_FRAGMENT_MAX 3

/* How a presentation repeats its basic idea (ch. V). */
typedef enum { GROW_REPEAT_EXACT, GROW_REPEAT_DOMINANT_FORM, GROW_REPEAT_SEQUENCE, GROW_REPEAT_COUNT } GrowRepetition;

/*
 * One extension of a construction (R-468) as laid out. A repeat and an evaded cadence are an idea of their own: `place` is
 * the place of the idea a repeat follows, or the last place of the theme for an evaded cadence, and start and length are
 * the new idea's. A stretch is no idea: `place` is the place it lengthens, start that place's start and length the bars
 * added. An addition lies after the theme's last idea: place is that idea's, start and length are the addition's.
 */
typedef struct {
    SectionExtensionKind kind;
    GrowPlace place;
    Rational start;
    Rational length;
    bool varied;
} GrowLayoutExtension;

/*
 * Where each idea of a theme lies, as exact lengths from the theme's start, computed once per request (grow_layout_of).
 * A place the pairing does not have has length 0. The ending starts at `beginning`. A *_bars member is the whole bars the
 * length is, 0 when it is not whole. The halves hold their repeats, their stretched ideas and, in the ending, an evaded
 * cadence's idea; an addition is after the ending. `idea_beginning_bars` and `idea_ending_bars` are the halves of the
 * construction's ideas alone, without any extension.
 */
typedef struct {
    Rational start[GROW_PLACE_COUNT];
    Rational length[GROW_PLACE_COUNT];
    Rational beginning;      /* the length of the first half */
    Rational ending;         /* the length of the second half */
    size_t basic_bars;
    size_t beginning_bars;
    size_t ending_bars;
    size_t idea_beginning_bars;
    size_t idea_ending_bars;
    size_t main_ending_bars; /* the ending's bars up to the idea after an evaded cadence: `ending_bars` without it */
    size_t extension_count;
    GrowLayoutExtension extensions[SECTION_CONSTRUCTION_EXTENSIONS]; /* in the construction's order */
} GrowLayout;

/* What a candidate of grow-theme asks for: every choice, made from the run's seed. */
typedef struct {
    unsigned long magic;
    size_t bars;
    PlanMeter meter;
    SpelledKey key;
    CadenceType cadence;
    SectionPairing pairing;
    GrowLayout layout;                 /* where each idea lies (grow_layout_of) */
    CadenceType first_cadence;         /* the weak cadence an antecedent ends in */
    PlanHarmonyShapeKind beginning_shape;  /* the shape of an antecedent's chords */
    bool beginning_split;                  /* no chord of the antecedent crosses a barline */
    PlanHarmonyAnchor compound_ends_on;    /* where a compound basic idea's prolongation ends */
    MotiveRelationStep contrast;                /* the contrasting idea of an antecedent or a compound basic idea */
    MotiveRelationStep consequent_contrast;     /* the contrasting idea of a consequent */
    size_t basic_cells;                    /* the cells of the basic idea, to size the harmonic rhythm after it */
    GrowRepetition repetition;             /* how the presentation repeats the basic idea */
    /*
     * The segments of the motive m0 (R-311): its features when the compose run's basic motive is it and has any, else
     * motive_segments_propose's. Labels as given; first and last are note indices of m0. Not written back to the motive.
     */
    MotiveSketchFeature segments[MOTIVE_MAX_FEATURES];
    size_t segment_count;
    size_t fragment_notes[2];              /* notes of the leading fragments the two fragment ideas are */
    /*
     * A continuation's fragments from the segments (ch. VIII): fragment k is the segment fragment_segment[k] of m0 as a
     * motive of its own (fragment_motive[k]) when fragment_from_segment[k]; else the leading fragment of m0 above.
     * fragment_sequence: fragment 2 is fragment 1's segment in sequence one step down (tonal), else the next segment.
     */
    bool fragment_from_segment[2];
    size_t fragment_segment[2];
    bool fragment_sequence;
    Motive fragment_motive[2];
    size_t fragment_cut[2];                /* the leading notes of the segment fragment k is cut to, 0 for the whole segment */
    bool fragment_diminished[2];           /* fragment k is its segment in diminution 1:2 */
    bool segment_room;                     /* the material has bars to put the motives grow-theme makes in */
    /*
     * The ideas that end the theme as liquidations by segments (ch. VIII): m0 as the motive-forms read it (liquid_base,
     * its segments its features), liquidated step by step until the result fits the idea and its last note can take the
     * cadence. liquidated[place] is the result, has_liquidated[place] says the idea is that motive restated, and
     * liquidation_steps[place] is the steps it took. liquidation_segment[place] is the segment of m0 (an index of
     * segments) whose rhythm and head interval the residue keeps (R-345). Every cadential idea without a motive of its
     * own has one: a draw with none fails, and no idea is liquidated by notes.
     */
    Motive liquid_base;
    bool has_liquid_base;
    Motive liquidated[GROW_PLACE_COUNT];
    bool has_liquidated[GROW_PLACE_COUNT];
    size_t liquidation_steps[GROW_PLACE_COUNT];
    size_t liquidation_segment[GROW_PLACE_COUNT];
    bool liquidation_head[GROW_PLACE_COUNT]; /* the residue is a head residue (R-350): a segment's head and a close */
    PlanHarmonyShapeKind ending_shape;
    bool ending_split;                     /* no chord of the ending crosses a barline */
    int ending_cap;                        /* max_cells_per_chord of the ending; 0 for none */
    Motive source;                         /* the motive the ideas are made from: m0, or the section's own */
    /*
     * A section with a MOTIVE_REF has a motive of its own, made from m0 as section_ref says (every parameter set, so
     * the motive operators make exactly it); source is then that motive. Without one source is m0.
     */
    bool has_section_motive;
    PlanMotiveRef section_ref;
    /*
     * The motive is as long as the first part (presentation or antecedent) and fills it whole: the part is one idea with
     * the motive as its melody, and source is the motive's first idea-length bars (made as the section's motive), the
     * basic idea the second half is made from.
     */
    bool part_whole;
    /* The motives of the slots that have their own (GROW_SLOT_BASIC is source); the ideas of the slot are made from it. */
    Motive slot_source[GROW_SLOT_COUNT];
    bool has_slot_source[GROW_SLOT_COUNT];
    /* The motives single ideas have of their own, by place (GROW_PLACE_BASIC has none); the idea is the motive exact. */
    Motive idea_source[GROW_PLACE_COUNT];
    bool has_idea_source[GROW_PLACE_COUNT];
    /* The motives the ideas after the basic idea are made from m0 as, planned here to be checked. */
    Motive developed[GROW_PLACE_COUNT];
    bool has_developed[GROW_PLACE_COUNT];
    /*
     * A contrasting idea shorter than the motive it is made from (a construction's, R-471) is made from the leading notes
     * of that motive that fit it: shortened[place], a made node of the material when has_shortened[place].
     */
    Motive shortened[GROW_PLACE_COUNT];
    bool has_shortened[GROW_PLACE_COUNT];
    /* A distant contrast made for the idea: its own source, restated exact (R-475). */
    Motive distant[GROW_PLACE_COUNT];
    bool has_distant[GROW_PLACE_COUNT];
    /*
     * The idea's formal function when its motive is drawn to meet a contrast target (R-710, functions.contrast), and the name
     * of the idea it contrasts against ("basic idea"); NULL for an idea with no target.
     */
    const ThemeType *function_type;  /* the theme type whose functions give the half's harmony (R-711), when function_harmony says so */
    bool function_harmony[2];        /* the beginning's and the ending's harmony follow the functions of their ideas */
    const FormalFunction *contrast_function[GROW_PLACE_COUNT];
    const char *contrast_against[GROW_PLACE_COUNT];
    /* The contrasting slot's source was made here, new material (R-477): slot_source[GROW_SLOT_CONTRASTING], not a given motif. */
    bool has_new_material;
    /*
     * The motives of the extensions that have one of their own (R-468): extended[k] is what the repeat or the addition
     * layout.extensions[k] is, a made node of the material when has_extended[k]. A stretch and an evaded cadence make none.
     */
    Motive extended[SECTION_CONSTRUCTION_EXTENSIONS];
    bool has_extended[SECTION_CONSTRUCTION_EXTENSIONS];
    bool has_construction;                 /* the request's: the label names the halves' bars */
    GrowContinuation continuation;         /* the request's, for the build (grow_apply) */
    bool basic_as_written;                 /* the request's */
    bool basic_has_chords;                 /* the compose run's basic motive has harmony of its own (R-348) */
} GrowThemeSpec;

/* The theme section grow-theme grows, read from the plan. */
typedef struct {
    NodeId section;
    PlanSpan span;
    PlanMeter meter;
    SpelledKey key;                   /* the key the section starts in */
    bool has_start_change;         /* the key before the section is another, which the section opens */
    bool pedal;                    /* the presentation is written over a dominant pedal (R-446); kept only in the home key */
    bool transition;               /* the section is a transition (R-504): its continuation liquidates to the upbeat chord */
    bool independent;              /* its motive is a motive of its own in the material (R-504): not m0, not made from it */
    SpelledKey from_key;              /* that key; read only with has_start_change */
    bool has_end_change;           /* the second half of the section is in another key, which it opens */
    SpelledKey end_key;               /* that key; read only with has_end_change */
    CadenceType cadence;
    CadenceType first_cadence; /* meaningful when has_first */
    bool has_first;
    SectionPairing pairing;
    bool has_construction;   /* the section has a construction (R-468): its ideas are the bars it gives */
    SectionConstruction construction;
    NodeId source;
    size_t bars;
    size_t cells_per_bar;
    Rational bar;
    bool has_accompaniment;
    PlanAccompaniment accompaniment;
    bool has_voicing;
    PlanVoicing voicing;
    bool has_motive_ref;     /* the section names the motive its basic idea is made from */
    PlanMotiveRef motive_ref; /* to m0, with a transform; parameters left open are drawn by grow-theme */
    NodeId slot_node[GROW_SLOT_COUNT]; /* the material node of each slot with a motive of its own, else PLAN_NODE_NONE */
    NodeId idea_node[GROW_PLACE_COUNT]; /* the material node of each place with a motive of its own (R-206), else none */
    GrowDevelopment development; /* from the GrowContext: how far the ideas stray from the motive */
    GrowContinuation continuation; /* from the GrowContext: how the continuation accelerates; zero for today's */
    bool basic_as_written;   /* from the GrowContext: a motif as long as the basic idea is it as written */
    GrowContrast contrast;   /* from the GrowContext: how the contrasting ideas contrast; zero for today's */
    GrowFunctions functions; /* from the GrowContext: the formal function settings; all false for today's */
    const KnowledgeSnapshot *knowledge; /* from the GrowContext: for the theme types and formal functions; NULL for none */
    const MotiveRandomPreferences *motif; /* from the GrowContext: the motif vocabulary a drawn rhythm uses; NULL for the defaults */
    bool given_first_half;   /* Given melody, harmony or bass lies in the first half: its chords are not written whole */
    bool given_second_half;  /* the same in the second half (R-711 writes the chords of an ending by its functions only without it) */
} GrowThemeRequest;

/* Where a build step adds to the plan: the theme, its material, and the node the parts of a phrase go in. */
typedef struct {
    Plan *plan;
    const GrowThemeSpec *spec;
    const GrowThemeRequest *request;
    GrowLayout layout;       /* the spec's layout */
    PlanConstraint cadence;  /* the theme's cadence */
    NodeId phrase;           /* the phrase the parts go in, made by the beginning */
    NodeId material;         /* the idea of the material section the motive nodes go in */
    PlanSpan material_span;
    NodeId source;           /* the motive node the ideas are made from: m0, or the section's own motive */
    size_t motive_bars;      /* the bars a derived motive node takes in the material: those of the longest motive given */
    size_t slot_base;        /* the bar of the material motive slot 1 goes in; slot k goes (k - 1) * motive_bars after it */
    size_t result_base;      /* the bar of the material the motives grow-theme makes go in, one bar each */
    NodeId segment_node[2];  /* the material node of the segment fragment k is made from, else PLAN_NODE_NONE */
    NodeId liquid_node[GROW_PLACE_COUNT]; /* the material node holding an idea's liquidation, else PLAN_NODE_NONE */
    NodeId short_node[GROW_PLACE_COUNT];  /* the material node holding an idea's shortened source, else PLAN_NODE_NONE */
    NodeId distant_node[GROW_PLACE_COUNT]; /* the material node holding an idea's distant contrast, else PLAN_NODE_NONE */
    NodeId new_node;                       /* the material node holding the contrasting slot's new material, else PLAN_NODE_NONE */
    NodeId extension_node[SECTION_CONSTRUCTION_EXTENSIONS]; /* the material node holding an extension's motive, else none */
} GrowBuild;

/* A node of the theme, Realized, starting `start` after the theme's start and `length` long. */
PlanResult grow_add_node(GrowBuild *build, NodeId parent, PlanNodeKind kind, Rational start, Rational length,
                         const char *name, NodeId *out);
/* The motive node m<slot> in the material, made from the ref, at bar slot_base + (slot - 1) * motive_bars of the material. */
PlanResult grow_add_motive(GrowBuild *build, size_t slot, const PlanMotiveRef *ref, NodeId *out);
/* One diatonic chord of the key (degree 1 to 7) written whole over the owner, with the bass and the rest open as for targets. */
PlanResult grow_add_chord_written(GrowBuild *build, NodeId owner, int degree);
/* A harmony span and the bass span beside it, both open, over an idea or a subphrase. */
PlanResult grow_add_chord_targets(GrowBuild *build, NodeId owner, const PlanHarmonyShape *shape,
                                  const PlanConstraint *cadence);
/* The open melody span of an idea, asking for the motive it is made from. */
PlanResult grow_add_melody_target(GrowBuild *build, NodeId idea, const PlanMotiveRef *ref,
                                  const PlanConstraint *cadence);

/*
 * The melody of an idea written as the motive is (R-466): one span over the idea with the motive's notes from time 0, the
 * pitches as given, asking for the motive ref and already Realized, so the melody stage leaves it and the harmony, the
 * bass and the fidelity read it.
 */
PlanResult grow_add_melody_written(GrowBuild *build, NodeId idea, const PlanMotiveRef *ref, const Motive *motive);

/* The key lane over the section: see grow_theme.c. False when the lane does not tile the section. */
bool grow_read_keys(const Plan *plan, GrowThemeRequest *request);
/* The first bar of the material section a run of `wanted` motive bars can go in (see grow_theme.c). */
size_t grow_first_free_bar(const Plan *plan, NodeId material, PlanSpan material_span, Rational bar, size_t wanted);

/*
 * Free phrases (R-170): a section with a FREE_PHRASE constraint is a phrase of any length in beats, laid out as one
 * idea per bar (grow_free.c). grow-theme builds it when no ARCHETYPE and THEME_PAIRING are on the section.
 */
#define GROW_FREE_MAGIC 0x47465231UL
typedef struct GrowFreeSpec GrowFreeSpec;
bool grow_free_applies(const Plan *plan, FillTarget target);
bool grow_free_generate(const Plan *plan, FillTarget target, FillRng *rng, const GrowContext *context,
                        FillCandidateList *out);
PlanResult grow_free_apply(Plan *plan, FillTarget target, const GrowFreeSpec *spec);
/* The checker's verdict on a free phrase candidate: NULL when it holds, else the hard reason; soft rules in *soft. */
const char *grow_free_judge(const GrowFreeSpec *spec, unsigned *held, unsigned *total);

/*
 * Liquidations (R-494): a section with a LIQUIDATION constraint is 4 bars at home over a dominant pedal, the pattern
 * liquidated (grow_liquidate.c). grow-theme builds it when no ARCHETYPE and THEME_PAIRING are on the section.
 */
#define GROW_LIQUIDATE_MAGIC 0x474C5131UL
typedef struct GrowLiquidateSpec GrowLiquidateSpec;
bool grow_liquidate_applies(const Plan *plan, FillTarget target);
bool grow_liquidate_generate(const Plan *plan, FillTarget target, FillRng *rng, const GrowContext *context,
                             FillCandidateList *out);
PlanResult grow_liquidate_apply(Plan *plan, FillTarget target, const GrowLiquidateSpec *spec);
/* The checker's verdict on a liquidation candidate: NULL when it holds, else the hard reason; soft rules in *soft. */
const char *grow_liquidate_judge(const GrowLiquidateSpec *spec, unsigned *held, unsigned *total);

/*
 * Codas (R-507): a section whose function is a coda is 8 bars at home in three phrases of 4, 2 and 2 bars, each ending in a
 * perfect authentic cadence: the main theme quoted, then liquidated, then its head and a held tonic (grow_coda.c).
 * grow-theme builds it when no ARCHETYPE and THEME_PAIRING are on the section.
 */
#define GROW_CODA_MAGIC 0x47434F31UL
typedef struct GrowCodaSpec GrowCodaSpec;
bool grow_coda_applies(const Plan *plan, FillTarget target);
bool grow_coda_generate(const Plan *plan, FillTarget target, FillRng *rng, const GrowContext *context,
                        FillCandidateList *out);
PlanResult grow_coda_apply(Plan *plan, FillTarget target, const GrowCodaSpec *spec);
/* The checker's verdict on a coda candidate: NULL when it holds, else the hard reason; soft rules in *soft. */
const char *grow_coda_judge(const GrowCodaSpec *spec, unsigned *held, unsigned *total);
/* The main theme head: m0's leading notes that fit `half` (a half bar), 3 at most and 2 at least, as a literal motive with V for its own harmony. */
bool grow_main_theme_head(const Motive *source, Rational half, Motive *out);

/* The ARCHETYPE (PlanArchetype) a pairing is, or -1 for a pairing standard-form does not know. */
int grow_pairing_archetype(const SectionPairing *pairing);
/*
 * The chords a phrase model of this shape and cadence has before its last: a tonic unless the shape is cadential, the
 * predominants the key's mode has, a dominant unless the cadence is half.
 */
size_t grow_chords_before_last(const GrowThemeRequest *request, PlanHarmonyShapeKind shape, CadenceType cadence);
/*
 * Whether the chords of a half of the theme of half_bars bars can be kept from crossing a barline: a phrase model of this cadence has
 * only so many chords, and each may be no longer than a bar. False when they cannot cover the half's cells.
 */
bool grow_split_possible(const GrowThemeRequest *request, size_t half_bars, PlanHarmonyShapeKind shape,
                         CadenceType cadence);
/* An eighth of the theme. */
Rational grow_unit(const GrowThemeRequest *request);
/* Where each idea of the request's theme lies; false when the theme has no length or a length does not fit a Rational. */
bool grow_layout_of(const GrowThemeRequest *request, GrowLayout *out);
/*
 * Whether an extension of this kind can follow or stretch the idea under the pairing (R-468): a repeat follows the
 * repetition, the contrasting idea, fragment 1, fragment 2, the consequent contrasting idea or cadential 1; a stretch
 * lengthens the idea that ends the theme (the cadential idea, the consequent contrasting idea, cadential 2) or an
 * antecedent's contrasting idea. An addition and an evaded cadence name no idea: they are always allowed here.
 */
bool grow_extension_allowed(const SectionPairing *pairing, SectionExtensionKind kind, GrowIdea idea);
/*
 * The motives of the extensions of the spec's layout, drawn after the beginning and the ending: a repeat's is its idea's
 * developed motive in sequence one step down (or, varied, with its last interval changed), an addition's the trailing
 * segment of the theme's last idea ending on the cadence's tone. Each is kept in spec->extended and fits its bars. False,
 * with nothing to build, when one cannot be made or an evaded cadence's idea cannot restate the last idea's motive.
 */
bool grow_extensions_draw(const GrowThemeRequest *request, GrowThemeSpec *spec);
/* The bars the made motives of the spec's extensions take in the material, one bar at least each. */
size_t grow_extended_bars(const GrowThemeSpec *spec, Rational bar);
/*
 * Where the ideas and the extensions of a construction lie, as grow_construction_describe counts them: 0-based first bars
 * and bars, a stretched idea with its stretch, an extension with its bars made explicit (a stretch spans the idea it
 * lengthens). An idea the pairing does not have has 0 bars; `halves` are the halves' bars, the ending with the idea after an
 * evaded cadence.
 */
typedef struct {
    size_t halves[2];
    size_t idea_first[GROW_IDEA_COUNT];
    size_t idea_bars[GROW_IDEA_COUNT];
    size_t extension_first[SECTION_CONSTRUCTION_EXTENSIONS];
    size_t extension_bars[SECTION_CONSTRUCTION_EXTENSIONS];
} GrowConstructionSpans;
void grow_construction_spans(const SectionPairing *pairing, const SectionConstruction *construction, GrowConstructionSpans *out);
/*
 * The sentence grow_construction_describe writes for the theme section's CONSTRUCTION and THEME_PAIRING constraints, ""
 * (and 0) for a section without a construction.
 */
size_t grow_section_describe(const Plan *plan, NodeId section, char *text, size_t size);
/* The bars a construction's repeats and additions need in the material at most: a bar each at least, else their own. */
size_t grow_extension_material_bars(const SectionPairing *pairing, const SectionConstruction *construction);
/*
 * As grow_add_chord_targets, over `span` of the owner, which may stop short of the owner's end (the harmony of an ending
 * up to the idea after an evaded cadence, R-468).
 */
PlanResult grow_add_chord_targets_over(GrowBuild *build, NodeId owner, PlanSpan span, const PlanHarmonyShape *shape,
                                       const PlanConstraint *cadence);
/* The idea node of the repeat layout.extensions[k] in the container, named "<the idea it follows> repeated". */
PlanResult grow_add_repeat_node(GrowBuild *build, NodeId container, size_t k, NodeId *out);
/* The ref of an extension's idea: its motive node (`extension <k>`), restated exactly. */
void grow_extension_ref(const GrowBuild *build, size_t k, PlanMotiveRef *out);
/* standard-form's own beginning and ending for the plan's. */
int grow_phrase_beginning(SectionBeginning beginning);
int grow_phrase_ending(SectionEnding ending);
/* Whether two motives go up and down in the same places. */
bool grow_same_contour(const Motive *a, const Motive *b);
/*
 * Makes the source of the idea at `place` fit the idea: when it is longer than the idea's room, its leading notes with the
 * most notes that fit become spec->shortened[place] (has_shortened), which grow_idea_source then returns. True with nothing
 * set when the source fits; false when no leading fragment of two notes or more does.
 */
bool grow_shorten_source(GrowThemeSpec *spec, GrowPlace place);
/* The development of m0 the contrasting idea is, drawn from rng so that its contour differs from m0's and the result
   fits the idea at `place`. want_pc is the pitch class its last note should land on (negative for any); avoid, if given, is a
   development it may not repeat. False when there is none. */
bool grow_draw_contrast(const GrowThemeRequest *request, FillRng *rng, const GrowThemeSpec *spec,
                        GrowPlace place, const Motive *source, int want_pc, const MotiveRelationStep *avoid,
                        MotiveRelationStep *out);
/* How a contrasting idea is made (R-475, R-477): similar to the basic idea, distant from it, or of new material. */
typedef enum { GROW_CONTRAST_KIND_SIMILAR, GROW_CONTRAST_KIND_DISTANT, GROW_CONTRAST_KIND_NEW } GrowContrastKind;
/* The kind of a contrasting idea: the request's weights, new material counted only when `new_allowed`. All weights 0 read
   as similar 1; similar is 0 only when another weight is given and the distance weights are both 0. No random number is
   drawn when only similar has weight. */
GrowContrastKind grow_draw_contrast_kind(const GrowThemeRequest *request, FillRng *rng, bool new_allowed);
/* A distant contrast for the idea at `place` (R-475): the development `step` of source gives the pitches and a rhythm drawn
   from the motif generator the rhythm; the contour must differ from source's. want_pc is the pitch class its last note
   should land on (negative for any). True sets spec->distant[place] and has_distant[place]; false when none is made. */
/*
 * The contrast target of the idea at `place` (R-710): with functions.contrast on, a knowledge snapshot, no motive of the idea's own and
 * a theme type for the pairing whose idea there has a formal function with a contrast, sets spec->contrast_function[place] and
 * spec->contrast_against[place] and returns true. Draws no random number; false (and nothing set) otherwise.
 */
bool grow_contrast_target(const GrowThemeRequest *request, GrowThemeSpec *spec, GrowPlace place);

/* Whether the motive contrasts with `against` (m0) by at least every amount of the function's contrast (dimension_contrast). */
bool grow_contrast_met(const GrowThemeRequest *request, const Motive *against, const Motive *motive, const FormalFunction *function);

/* Adds the idea's contrast constraint to its node when the spec has a target for the place; PLAN_OK with none. */
PlanResult grow_add_contrast_constraint(GrowBuild *build, NodeId node, GrowPlace place);

/* The harmony shape a progression type's code stands for (`prolongation`, `cadential`, `phrase_model`); false for a code with none (`sequence`). */
bool grow_progression_shape(const char *code, PlanHarmonyShapeKind *kind);

/* The formal function of the idea at a place under the pairing's theme type (the request's snapshot); NULL without a snapshot or a type. */
const FormalFunction *grow_idea_function(const GrowThemeRequest *request, const SectionPairing *pairing, GrowPlace place);

/*
 * Decides, at the draw, whether each half's harmony follows the formal functions of its ideas (R-711, functions.harmony): an
 * antecedent (the beginning) or a continuation or a consequent (the ending) with no construction, pedal, key change at its end or
 * Given material in it, whose theme type has a progression shape for each idea. Sets spec->function_type and
 * spec->function_harmony. grow_add_function_harmony then writes the chords of the half's ideas, nodes[i] the idea node of the i-th
 * idea in time order, over the container; the caller adds no chord target of its own.
 */
void grow_function_harmony_decide(const GrowThemeRequest *request, GrowThemeSpec *spec);
PlanResult grow_add_function_harmony(GrowBuild *build, NodeId container, const NodeId *nodes, bool beginning);

bool grow_make_distant(const GrowThemeRequest *request, FillRng *rng, GrowThemeSpec *spec, GrowPlace place,
                       const Motive *source, const MotiveRelationStep *step, int want_pc);
/* New material for the contrasting slot (R-477): a motive of the key and the meter from the motif generator, up to two bars,
   that does not keep m0's contour, in the contrast's range. want_pc is the pitch class its last note should land on
   (negative for any). True sets slot_source, has_slot_source of the contrasting slot and has_new_material; false when none
   is made. */
bool grow_make_new_material(const GrowThemeRequest *request, FillRng *rng, GrowThemeSpec *spec, int want_pc);
/* The development of m0 an idea is made as, and whether the idea is made from m0 at all. The first idea of a slot with
   a motive of its own is that motive exact. */
bool grow_idea_dev(const GrowThemeSpec *spec, GrowPlace idea, MotiveRelationStep *out);

/*
 * The slot an idea belongs to under the pairing, and whether it is the slot's first idea (the one that takes the slot's
 * motive itself): the repetition of a presentation, the consequent basic idea and the basic idea are the basic slot's.
 */
GrowSlot grow_idea_slot(const SectionPairing *pairing, GrowPlace idea, bool *first);
/* Whether the pairing has an idea of the slot, and the eighths of the theme its first idea has. */
bool grow_slot_used(const SectionPairing *pairing, GrowSlot slot, size_t *units);
/* Whether the idea's motive is one given for it: its own (R-206), or its slot's for the slot's first idea. */
bool grow_idea_own(const GrowThemeSpec *spec, GrowPlace idea);
/* The material node of an idea's own motive for a section (R-799): the section's own, named "i<k> <section id>", else the shared "i<k>"; else PLAN_NODE_NONE. */
NodeId grow_find_idea_node_in(const Plan *plan, NodeId section, GrowIdea idea);
/* The name of the idea's material node. */
const char *grow_idea_node_name(GrowIdea idea, char *buffer, size_t size);
/* Whether the idea is a segment of m0 (a continuation's fragment, ch. VIII), and the segment when it is. */
bool grow_idea_segment(const GrowThemeSpec *spec, GrowPlace idea, const MotiveSketchFeature **segment);
/* The motive an idea is made from: its own, else its slot's, else the spec's source. */
const Motive *grow_idea_source(const GrowThemeSpec *spec, GrowPlace idea);
/* The motive node an idea's motive ref names: its slot's own node, else the build's source. */
NodeId grow_idea_node(const GrowBuild *build, GrowPlace idea);
/* The material node of the slot's motive ("s1" to "s3"), else PLAN_NODE_NONE. */
NodeId grow_find_slot_node(const Plan *plan, GrowSlot slot);
/* The name of the slot's material node; NULL for the basic slot. */
const char *grow_slot_node_name(GrowSlot slot);

/* The beginning of the theme: the choices it draws, and its nodes, motives and open lanes. */
bool grow_beginning_draw(const GrowThemeRequest *request, FillRng *rng, GrowThemeSpec *spec);
PlanResult grow_beginning_build(GrowBuild *build);
/* The ending of the theme; false when the draw does not make an ending the motive fits. */
bool grow_ending_draw(const GrowThemeRequest *request, FillRng *rng, GrowThemeSpec *spec);
PlanResult grow_ending_build(GrowBuild *build);

/*
 * Whether grow-theme can build a theme of these bars, pairing and cadence in the meter: a supported meter, 4 or 8
 * bars, a pairing standard-form knows, a PAC, IAC or HC with room in half the theme, and for an antecedent a weaker
 * first cadence (HC or IAC) that has room too.
 */
bool grow_theme_buildable(const PlanMeter *meter, size_t bars, const SectionPairing *pairing,
                          CadenceType cadence, CadenceType first);
/*
 * The same for a theme with a construction (R-468): 3 to 16 bars, the construction's ideas fit the pairing and add up
 * to the bars, and each half has room for its cadence by the bars the construction gives it.
 */
bool grow_construction_buildable(const PlanMeter *meter, size_t bars, const SectionPairing *pairing,
                                 CadenceType cadence, CadenceType first, const SectionConstruction *construction);
/* Whether an accompaniment can be written in the meter, as a homophonic texture, Alberti only in a simple meter. */
bool grow_accompaniment_valid(const PlanMeter *meter, const PlanAccompaniment *accompaniment);

/* How a motif compares with the idea it fills: shorter (grown to the idea), as long (placed as written), longer. */
typedef enum { GROW_FIT_SHORTER, GROW_FIT_WHOLE, GROW_FIT_LONGER } GrowMotiveFit;
/*
 * The motif's bars, ceil((length less its pickup) / bar), against the bars of the idea it fills. A pickup stays before
 * the idea's first barline, so it does not count. A motif of no length is shorter.
 */
GrowMotiveFit grow_motive_fit(const Motive *motive, Rational bar, size_t idea_bars);
/* Whether the motive fits an idea of idea_bars bars: not longer by grow_motive_fit, and its length (pickup included) within it. */
/*
 * Whether every given chord in a bar the cadence fixes (the last bar of the theme, and of the first part of an antecedent)
 * is one that cadence allows; else GROW_ERR_BAD_REQUEST with the first refusal, at /chords/<entry>. `first` is the
 * antecedent's cadence.
 */
GrowResult grow_check_given_cadences(const GrowRequest *request, CadenceType first, GrowRefusal *refusal);
bool grow_motive_fits_idea(const Motive *motive, Rational bar, size_t idea_bars);
/*
 * Whether a motive longer than the basic idea is exactly as long as the first part of the theme, part_bars bars, and the
 * beginning is one with a part to fill whole: a presentation or an antecedent (a compound basic idea is one idea).
 */
bool grow_motive_fills_part(const Motive *motive, Rational bar, size_t part_bars, SectionBeginning beginning);
/*
 * The basic idea a part-length motive gives the rest of the theme: its leading notes that start inside the idea's
 * bars, as the MotiveRelationStep (a leading fragment) that makes it from the motive. False when the motive is not
 * part-length, fewer than two notes start inside the idea, or a note runs past the idea's end.
 */
bool grow_part_basic_idea(const Motive *motive, Rational bar, size_t part_bars, size_t basic_bars,
                          SectionBeginning beginning, Motive *basic, MotiveRelationStep *step);
/* The bars a motive's node takes in the material, ceil(length / bar), at least one: its pickup is part of the node. */
size_t grow_motive_layout_bars(const Motive *motive, Rational bar);

/* The node named "m0" of the plan (its Given source motive), else PLAN_NODE_NONE. */
NodeId grow_find_source(const Plan *plan);
/* Reads the motive on a motive node's Given or Realized melody lane span, with the meter and key given. */
bool grow_read_motive(const Plan *plan, NodeId node, const PlanMeter *meter, const SpelledKey *key, Motive *out);

/*
 * One segment of a motive as a motive of its own: its notes from time 0 (no pickup), with the source's meter and key, the
 * base harmony chords that sound under it (onsets moved to the segment) and the tone roles of its notes. False for a
 * segment of fewer than two notes or one that does not lie in the source.
 */
bool grow_segment_motive(const Motive *source, const MotiveSketchFeature *segment, Motive *out);

/* The development of m0 each idea after the basic idea is, as a spec the motive operators read. */
void grow_idea_ref(const GrowThemeSpec *spec, GrowPlace idea, NodeId source, PlanMotiveRef *out);
/*
 * The motive the ref makes from source through the variant registry: one chain (no step or an exact step is `exact`; a
 * liquidation with ref->steps is that many liquidate-features steps; every other kind the registry row of that relation,
 * its parameters set from the step). Deterministic: a fixed seed of 1 draws any open parameter. False when it does not apply.
 */
bool grow_develop_motive(const Motive *source, const PlanMotiveRef *ref, Motive *out);
/* Whether every pitch of the motive is within low to high and, with in_scale and a key, in its scale (a minor key also has the raised seventh). */
bool grow_motive_in_range(const Motive *motive, int low, int high, bool in_scale);
/* The chain grow_develop_motive applies, and the seed it draws open parameters from. False when the ref has no chain. */
#define GROW_DEVELOP_SEED 1ul
bool grow_develop_chain(const PlanMotiveRef *ref, VariantChain *chain);
/* The specs those refs make, to make the result here with the same Ursatz call the operators use. */
bool grow_idea_develop(const GrowThemeSpec *spec, GrowPlace idea, Motive *out);

/*
 * Fidelity of an idea to its source, read from the plan (R-354, grow_fidelity.c). Nothing in src/ calls these yet.
 * The role an idea has by its name (R-355): presentation (basic idea, repetition, consequent basic idea), continuation
 * (fragment 1 and 2), cadential (cadential, cadential 1 and 2) and contrast (contrasting idea, consequent contrasting idea).
 */
/* GROW_ROLE_NONE for a NULL name or one that is no idea's. */
GrowIdeaRole grow_idea_role(const char *idea_name);
/* The default table: the minimums grow_fidelity_minimum_in reads. */
void grow_fidelity_table_default(GrowFidelityTable *out);
/*
 * The least fidelity (R-354's score) an idea of the role may have under the development setting before the melody stage
 * refuses it (R-355); 0 for GROW_ROLE_NONE, GROW_ROLE_CONTRAST and values out of range. Over a table (R-411); a NULL
 * table is the default one.
 */
MotiveScore grow_fidelity_minimum_in(const GrowFidelityTable *table, GrowDevelopment development, GrowIdeaRole role);
/*
 * The motive an idea's melody span asks for is made from, as the ref says: the span's MOTIVE_REF names the idea's motive
 * node; that node's own MOTIVE_REF gives the source node and the ref (a node with none, m0 or a motive given for the idea,
 * is its own source, with the span's ref). A ref that names a segment makes the source that segment of m0 (the labelled
 * feature of basic when its notes are m0's, else the proposal) and sets *from_segment; a liquidation by segments is made
 * from m0 whole. basic may be NULL. False when the span has no MOTIVE_REF or its nodes cannot be read.
 */
bool grow_idea_fidelity_source(const Plan *plan, LaneSpanId melody, const Motive *basic, Motive *source,
                               PlanMotiveRef *ref, bool *from_segment);
/*
 * The notes the idea's melody span holds inside its motive node's length (onsets from the span's start, the pickup part of
 * the length), as a motive in the key and meter of the lanes over the span. False when no note falls inside.
 */
bool grow_idea_realized(const Plan *plan, LaneSpanId melody, Motive *out);
/* The two above and motive_fidelity. */
bool grow_idea_fidelity(const Plan *plan, LaneSpanId melody, const Motive *basic, MotiveFidelity *out);

/*
 * Whether the ref itself makes the idea differ from its source (a liquidation, a fragment by notes, an inversion, any relation
 * but exact, a transposition, a dominant form and a segment's own fragment, R-355), so its fidelity is low by what it was asked
 * to be. Such an idea is ranked but never refused.
 */
bool grow_ref_departs(const PlanMotiveRef *ref, bool from_segment);

/*
 * The melody stage's fidelity checker (R-355). Measuring is the costly part (the recognizer, R-307), so a candidate whose
 * realized notes were measured before for the same span, in any octave, is not measured again: the cache holds those
 * results for the length of one stage run (zero it before use; NULL in the context means none).
 */
#define GROW_FIDELITY_CACHE 128
typedef struct {
    struct {
        unsigned long long key;
        MotiveFidelity fidelity;
        bool departs;
    } entries[GROW_FIDELITY_CACHE];
    size_t count; /* entries made so far; the oldest is replaced once full */
} GrowFidelityCache;

typedef struct {
    GrowDevelopment development;
    const Motive *basic;      /* the basic motive the run was made from (grow_idea_fidelity_source), may be NULL */
    FillCheckerFn inner;      /* the melody stage's own checker, run first */
    void *inner_context;
    GrowFidelityCache *cache; /* NULL for none */
    const MotiveScore *minimum; /* NULL for the table's (grow_fidelity_minimum_in); else the minimum of every role, for tests */
    const GrowFidelityTable *table; /* NULL for the default table */
    const GrowSectionSettings *sections; /* the sections with a table of their own (R-801); NULL for none */
    size_t section_count;
} GrowFidelityContext;

/*
 * Runs context->inner first; a hard violation stands. For a melody-fill candidate whose target span has a MOTIVE_REF and
 * whose owner idea has a role (grow_idea_role): the realized notes (melody_candidate_realized) are measured against the
 * idea's source, and a score under the role's minimum (grow_fidelity_minimum_in) is a hard violation, "motive fidelity n/d
 * under n/d (role)". Otherwise the score becomes
 *   ((agree * 100 + floor(100 * fidelity)) * (total + 1) + held) / (201 * (total + 1))
 * where held/total is the inner score, so agreement ranks first, then fidelity, then the melody rules' share; the style
 * part the inner left (a part of held/total) is scaled as held is, so it stays a part of the score. An idea whose ref makes
 * it differ from its source (grow_ref_departs) is ranked but never refused. Every other candidate passes through unchanged.
 * A cadential idea is for its cadence: it is refused under its minimum (its score only; the search never reaches its residue)
 * but ranked by the melody rules alone, which put the cadence tone first.
 */
bool grow_fidelity_checker(const Plan *plan, FillTarget target, const FillOperator *operator_,
                           const FillCandidate *candidate, void *context, FillCheck *out);

/* The first section that asks for an archetype and a theme pairing; with open_only, a Constrained one. */
NodeId grow_find_theme(const Plan *plan, bool open_only);

/* --- shared by the files that grow a theme (grow_theme.c reads, grow_idea.c, grow_contrast.c and grow_draw.c draw, grow_apply.c applies) --- */

/* How many candidates are drawn for each one asked for before the search is given up. */
#define DRAWS_PER_CANDIDATE 6

/* One kind of spec the candidate loop draws (coda, liquidation, free phrase, theme): its size, the draw of one spec from the request
   (the context is NULL or the shared one), whether two specs are the same, and the label of one. */
typedef struct {
    size_t size;
    bool (*draw)(const Plan *plan, const void *request, const GrowContext *context, FillRng *rng, void *spec);
    bool (*same)(const void *a, const void *b);
    void (*label)(const void *spec, char *out, size_t size);
} GrowSpecKind;

/*
 * The candidate loop of every grow generator: up to context->candidates (GROW_DEFAULT_CANDIDATES when none, at most 16) distinct
 * specs, each added to out with its label and freed with it. A draw that fails and a repeat both count against the
 * DRAWS_PER_CANDIDATE draws each candidate gets; one draw call per iteration. False on a failed allocation.
 */
bool grow_generate_specs(const Plan *plan, const void *request, const GrowContext *context, FillRng *rng, const GrowSpecKind *kind,
                         FillCandidateList *out);

/*
 * What a coda, a liquidation and a free phrase read the same way of their target section (each keeps its own guard, role, cadence and key
 * checks): the section and its span, the cadence if it has one, the accompaniment and voicing constraints, the one meter lane that holds
 * the span (*meter_start is its start), the keys (grow_read_keys), the bar, the source motive and the cells per bar. False when the section
 * has no cadence, no single meter lane over it, or no source; the caller judges the cadence's type and the key changes.
 */
bool grow_read_section_target(const Plan *plan, FillTarget target, GrowThemeRequest *theme, Rational *meter_start);

/* Whether the span of theme is `bars` whole bars that start on a barline of the meter lane that starts at meter_start. */
bool grow_whole_bars(const GrowThemeRequest *theme, Rational meter_start, size_t bars);

/* Sets up the GrowBuild of a coda, a liquidation or a free phrase over theme: its plan, cadence, the material the source is in, and
   the first bar of the material `bars` motive slots are free from (slot_base). */
void grow_build_init(GrowBuild *build, Plan *plan, const GrowThemeRequest *theme, size_t bars);

/* Whether each of count ideas is no longer than its span (the hard rule "an idea is longer than its bars"). */
bool grow_ideas_fit(const Motive *const *ideas, const PlanSpan *spans, size_t count);

/* How many notes a liquidation drops of a motive of count notes: one draw, 1 to half of them (at least 1), fewer than all. */
size_t grow_draw_drop(FillRng *rng, size_t count);

/*
 * The residues of a motive (a coda's phrase 2, a retransition): the drop of grow_draw_drop, then the motive liquidated by it and
 * once more by one note further. In the plan value[2] is 0, the least the operator keeps. False when a residue does not fit the bar
 * or the form's range, or the second is not shorter than the first (the next is drawn); the drop is then not set.
 */
bool grow_draw_residues(const Motive *source, FillRng *rng, Rational bar, Motive *liquidated, Motive *repeated,
                        MotiveRelationStep *liquidation, MotiveRelationStep *repetition, size_t *drop);
/* The most gaps Given material leaves in one idea or one subphrase for one lane. */
#define GROW_MAX_GAPS 16

/* Reads the request of a target; false when the target is not one grow-theme grows. */
bool grow_read_request(const Plan *plan, FillTarget target, GrowThemeRequest *out);
/* Whether two developments are the same kind of change by the same amount. */
bool grow_same_kind(const MotiveRelationStep *a, const MotiveRelationStep *b);
/* The bars of the material section the spec's motives take. */
size_t grow_derived_bars(const GrowThemeSpec *spec, Rational bar);
/* The bars of the material section's span, a bar each. */
size_t grow_count_bars(PlanSpan material_span, Rational bar);
/* Draws a spec (the candidates of one seed); false when it does not come out. */
bool grow_draw_spec(const Plan *plan, const GrowThemeRequest *request, const GrowContext *shared, FillRng *rng, GrowThemeSpec *spec);
/* Whether two specs are the same theme. */
bool grow_same_spec(const GrowThemeSpec *a, const GrowThemeSpec *b);
/* The label of a spec, as the candidate list shows it. */
void grow_spec_label(const GrowThemeSpec *spec, char *label, size_t size);
/* Applies a candidate to the plan: the nodes, the targets and the motives of the theme. */
PlanResult grow_apply(Plan *plan, FillTarget target, const FillCandidate *candidate, void *context);

/* The widest interval of the motive, in semitones. */
int grow_widest_leap(const Motive *motive);
/* Whether the two motives have the same pitches and durations, note for note. */
bool grow_same_notes(const Motive *a, const Motive *b);
/* Whether every pitch of the motive is within the range a form may have, so the melody has room to place it. */
bool grow_motive_in_form_range(const Motive *motive);

/* --- theme blueprints (R-743, grow_blueprint.c, docs/blueprints.md) --------------------------------------------------------- */

struct cJSON;

#define GROW_BLUEPRINT_BARS 16
#define GROW_BLUEPRINT_NOTES 63
#define GROW_BLUEPRINT_ANCHORS 8
#define GROW_BLUEPRINT_EVENTS 4
#define GROW_BLUEPRINT_INNER 8
#define GROW_BLUEPRINT_TEXT 96
#define GROW_BLUEPRINT_SOURCE 64

/* The job of a bar's rhythm (K11, R-745): a cell of the meter tagged with the job, a relation to another bar, or one named entry. */
typedef enum {
    GROW_JOB_NONE,
    GROW_JOB_MOTIF,       /* the basic idea's bar at the same place in its idea */
    GROW_JOB_VARIANT,     /* that rhythm with one note split in two or two neighbours joined */
    GROW_JOB_CONTRAST,    /* a cell of the meter whose rhythm is at most half similar to that bar's */
    GROW_JOB_RUNNING,
    GROW_JOB_LONG,
    GROW_JOB_SYNCOPATED,
    GROW_JOB_LIQUIDATION, /* the rhythm of the bar before */
    GROW_JOB_CADENCE,
    GROW_JOB_FRAGMENT,    /* the basic idea's first half bar, then again one cell later (R-782) */
    GROW_JOB_ENTRY        /* the rhythm of the K11 entry the job names by its id */
} GrowJob;

/* The notes of one bar of a blueprint, offsets from the bar's start; a gap is a rest. */
typedef struct {
    size_t count;
    PlanNote notes[GROW_BLUEPRINT_NOTES];
} GrowBlueprintLine;

/* One bar: each part given or left open (a count of 0, "" or false). Offsets are whole notes from the bar's start. */
typedef struct {
    char chords[GROW_BLUEPRINT_TEXT];
    bool has_melody;
    GrowBlueprintLine melody;
    bool has_rhythm;
    GrowBlueprintLine rhythm; /* the pitches are not read */
    GrowJob job;
    const PatternEntry *job_entry; /* GROW_JOB_ENTRY's */
    size_t anchor_count;
    PlanAnchor anchors[GROW_BLUEPRINT_ANCHORS];
    size_t event_count;
    PlanEvent events[GROW_BLUEPRINT_EVENTS];
    bool has_bass;
    GrowBlueprintLine bass;
    size_t inner_count;
    GrowBlueprintLine inner[GROW_BLUEPRINT_INNER];
} GrowBlueprintBar;

/* A theme request's blueprint, read and checked bar by bar (grow_blueprint_read). */
typedef struct GrowBlueprint {
    size_t bar_count;
    GrowBlueprintBar bars[GROW_BLUEPRINT_BARS];
    bool has_climax;
    size_t climax_bar;
    Rational climax_at; /* from the bar's start */
    int climax_midi;
    char climax_name[16]; /* the pitch as the request writes it */
    bool has_accompaniment; /* blueprint.accompaniment is given (the request's brief reads it) */
} GrowBlueprint;

/*
 * Reads the `blueprint` member of a theme request (R-743) for a theme of `bars` bars in the meter: each bar's members, the climax
 * and whether an accompaniment is given, with every check one bar or the whole list can make (see docs/blueprints.md). A note list,
 * a rhythm and the pitches of anchors are read with the note-list reader, a bar long, a rest allowed at the end; a job is a K11
 * rhythm job word or the id of a K11 rhythm entry of the meter (the snapshot's). URSATZ_OK, or URSATZ_ERR_REQUEST with the path
 * and the message in error.
 */
UrsatzStatus grow_blueprint_read(const struct cJSON *json, const KnowledgeSnapshot *knowledge, const PlanMeter *meter, size_t bars,
                                 GrowBlueprint *out, UrsatzError *error);

/*
 * The checks that need the ideas of the form (grow_layout_of): an idea's bars give a melody in all or none and a rhythm or a job in
 * all or none; the bars of an extension give no rhythm or job; the basic idea gives a melody, a rhythm or a job, or `basic_slot`
 * (slots.basic) gives it and then its bars give none of them; motif, variant and contrast name the basic idea's bars, so they are
 * not in them, and the first bar has no bar before for liquidation. construction is NULL for a theme of 4 or 8 bars without one.
 */
UrsatzStatus grow_blueprint_check_ideas(const GrowBlueprint *blueprint, const SectionPairing *pairing, const PlanMeter *meter,
                                        size_t bars, const SectionConstruction *construction, bool basic_slot, UrsatzError *error);

/*
 * Gives the bass and the inner voices of the blueprint's bars to the theme section (R-743), bar by bar: the bass with
 * plan_give_bass where it fills its bar and, under a Given melody, with plan_give_bass_with_rests; each inner voice k of a bar that
 * has a note as voice k + 1 (plan_give_inner_voice). GROW_ERR_BAD_REQUEST, with the bar's path in refusal, when a span does not fit.
 */
GrowResult grow_blueprint_give_voices(Plan *plan, NodeId theme, const GrowBlueprint *blueprint, GrowRefusal *refusal);

/*
 * What a blueprint draws when the plan is built (R-743), with one FillRng seeded with the run's seed + 9: first each bar's job in
 * bar order, then the basic motive. rhythm[bar] is the bar's rhythm where it is known before the stages run (its melody, its
 * rhythm, its job's, or the basic idea's bar at its place when its idea restates the basic motive), known[bar] says so. basic is the
 * basic motive: slots.basic's, else the basic idea's melody as a full motive, else drawn from its bars' rhythm, chords, anchors and
 * events (composer_blueprint_motive). idea[k] is the rhythm-only motive of an idea after the basic idea whose bars give rhythms. source[bar] is the
 * text of where the bar's rhythm comes from (R-783): `motif`, `restate`, `variant:<bar>`, `contrast`, `fragment:<bar>`, `liquidation:<bar>`,
 * `cell:<K11 id>`, `given` for a melody or rhythm the blueprint gives, `open` for a bar with none.
 */
typedef struct GrowBlueprintDraw {
    GrowBlueprintLine rhythm[GROW_BLUEPRINT_BARS];
    bool known[GROW_BLUEPRINT_BARS];
    char source[GROW_BLUEPRINT_BARS][GROW_BLUEPRINT_SOURCE]; /* where each bar's rhythm comes from (R-783): "motif", "restate", "variant:<bar>", ... */
    Motive basic;
    bool has_idea[GROW_IDEA_COUNT];
    Motive idea[GROW_IDEA_COUNT];
} GrowBlueprintDraw;

/*
 * The draw of the request's blueprint for its seed (request->seed + 9), in the request's key, meter, bars, pairing and construction
 * (the theme's construction when it is not 4 or 8 bars), with request->knowledge for the K11 cells and the chords. request->motive is
 * slots.basic's motive when the request gives one (not read otherwise). GROW_ERR_BAD_REQUEST, with the path and the reason in
 * refusal, when a job has no cell ("no running rhythm in 3/4"), a relation has no rhythm to take, an anchor or event lies on no note
 * onset (grow_blueprint_check_marks), or the basic motive cannot be drawn.
 */
GrowResult grow_blueprint_draw(const GrowRequest *request, GrowBlueprintDraw *out, GrowRefusal *refusal);

/* The bars of the basic idea of the request's theme (grow_layout_of): the first and how many; false when the ideas cannot be laid out over the bars. */
bool grow_blueprint_basic_bars(const GrowRequest *request, size_t *first, size_t *count);

/* The K11 rhythm cells of the meter that have the job's bit (a mask of 0: every one), up to `capacity` (grow_blueprint.c). */
size_t grow_blueprint_cells(const KnowledgeSnapshot *knowledge, const PlanMeter *meter, unsigned job, const PatternEntry **out, size_t capacity);

/* The rhythm of a K11 cell as a bar's line; false when it does not read as a bar of the meter (grow_blueprint.c). */
bool grow_blueprint_cell_line(const PatternEntry *entry, const KnowledgeSnapshot *knowledge, const PlanMeter *meter, Rational bar_length,
                              GrowBlueprintLine *out);

/* The notes of a motive that start in bar `bar` of it, offsets from that bar's start (grow_blueprint.c). */
void grow_blueprint_motive_bar(const Motive *motive, size_t bar, Rational bar_length, GrowBlueprintLine *out);

/* Whether two bars' lines have the same notes' offsets and durations (the pitches are not read). */
bool grow_blueprint_lines_equal(const GrowBlueprintLine *a, const GrowBlueprintLine *b);

/* The fragment job's segment (R-782): the notes of `basic` (a bar's line) that start before the end of the bar's first harmony cell, into
   `segment`, and the cell's length. False when the meter has one cell a bar, no note starts in the cell or a note ends after it. */
bool grow_blueprint_fragment_segment(const PlanMeter *meter, Rational bar_length, const GrowBlueprintLine *basic, GrowBlueprintLine *segment,
                                     Rational *cell);

/* The fragment segment of the motive's first bar, with its notes' pitches (the first notes of the motive), and the cell's length: the count of
   its notes, 0 when the job has no segment (grow_blueprint_fragment_segment). */
size_t grow_blueprint_fragment_of(const PlanMeter *meter, const Motive *motive, GrowBlueprintLine *segment, Rational *cell);

/*
 * The blueprint the Composer writes itself from a motif (R-751, grow_blueprint_generate.c, docs/blueprint-generator.md): an 8-bar sentence
 * or period (request->pairing) over the basic motive request->motive, from the K8 slot expectations of its theme type and the blueprint
 * preferences (NULL for the defaults), with rng drawing. Zeroes *out and gives it, bar by bar, the chords (the basic idea's read from the
 * motive's own harmony, the other ideas' one alternative of the expectations, none with a tritone or other augmented or diminished interval
 * between neighbouring basses) and the jobs of the bars of the ideas that give rhythms (a K11 cell as a GROW_JOB_ENTRY, or variant,
 * contrast or liquidation). GROW_ERR_STUCK, with the reason in refusal, when no chords fit; the next seed draws others.
 */
GrowResult grow_blueprint_generate(const GrowRequest *request, const BlueprintPreferences *preferences, FillRng *rng, GrowBlueprint *out,
                                   GrowRefusal *refusal);

/*
 * The climax and the sounds of a generated blueprint (R-751), once grow_blueprint_draw has made every bar's rhythm (drawn->rhythm,
 * drawn->known) with the blueprint's jobs: the climax in a bar of the K8 climax units, drawn by climax.m6 and climax.m7, on the longest note
 * a beat or more into the bar, the lowest chord tone at least 8 semitones above the basic motive's highest note and not above the melody's
 * high; then the sounds of the K8 sound places in bar order (a ninth, a major seventh, a suspended fourth, an appoggiatura or the leading
 * tone), each as anchors, events and a changed chord text of its bar, the sounds of a basic-slot idea left out (the motif stays as written).
 * On entry *melody_low and *melody_high are the melody's range; on return the range the run is narrowed to: the climax at the top, and below
 * it the least of preferences->range and the climax's distance above the motive's lowest note. GROW_ERR_STUCK, with the reason in refusal,
 * when no chord tone of the climax's chord lies in reach; the next seed draws other chords and another climax bar.
 */
GrowResult grow_blueprint_generate_marks(const GrowRequest *request, const BlueprintPreferences *preferences, const GrowBlueprintDraw *drawn,
                                         FillRng *rng, GrowBlueprint *out, int *melody_low, int *melody_high, GrowRefusal *refusal);

/* A time in beats of the meter's beat unit as a chord onset or an anchor writes it ("3/2", "2"). */
void grow_blueprint_beats_text(Rational time, const PlanMeter *meter, char *out, size_t size);

/*
 * The blueprint a run wrote as the request's `blueprint` member reads it (R-752): each bar's chords; for every bar outside the basic-slot
 * ideas (the sentence's first four bars, the period's first two and bars 4 and 5, which restate the motif) its drawn rhythm as a rhythm
 * text, with the bar's anchors and events as note names and onsets in beats; and the climax. `rhythm` and `known` are the draw's. Sent back
 * with the same motif it composes the theme again. NULL when memory runs out.
 */
struct cJSON *grow_blueprint_write(const GrowBlueprint *blueprint, const GrowBlueprintLine rhythm[], const bool known[], const SectionPairing *pairing,
                                   const PlanMeter *meter, const SpelledKey *key);

/* The sources of the run's 8 bars as the theme's `blueprint_sources`: an array of 8 texts (R-783), `source` the draw's. NULL when memory runs out. */
struct cJSON *grow_blueprint_write_sources(const char source[][GROW_BLUEPRINT_SOURCE], size_t bars);

/*
 * The checks of the climax against the draw (R-743): a note of the bar's rhythm starts at its onset, a Given melody note there is
 * its pitch, and no other Given note or anchor reaches it ("the climax Ab5 is not the theme's highest note: bar 3 has A5").
 */
GrowResult grow_blueprint_check_climax(const GrowBlueprint *blueprint, const GrowBlueprintDraw *drawn, const PlanMeter *meter,
                                       GrowRefusal *refusal);

/*
 * Whether each anchor and event of the blueprint lies on a note onset of its bar's rhythm as the draw knows it (the bar's melody,
 * rhythm, job, or the basic motive's notes it restates): refused before composing otherwise ("bar 2 anchor at 3/2: no note starts
 * there").
 */
GrowResult grow_blueprint_check_marks(const GrowBlueprint *blueprint, const GrowBlueprintDraw *drawn, const PlanMeter *meter,
                                      GrowRefusal *refusal);

/* Gives each bar's melody to the theme section, a span a bar (plan_give_melody). */
GrowResult grow_blueprint_give_melody(Plan *plan, NodeId theme, const GrowBlueprint *blueprint, GrowRefusal *refusal);

/*
 * Puts the blueprint's anchors, events and climax on the melody spans of the theme section that hold their onsets, as `anchor`,
 * `event` and `climax` constraints (R-746) at their offsets from the span's start, once the structure stage has made the spans.
 * A mark no span holds is left out (a voicing that writes the soprano makes none).
 */
PlanResult grow_blueprint_place(Plan *plan, NodeId theme, const GrowBlueprint *blueprint);

#endif
