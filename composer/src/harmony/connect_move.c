#include "harmony/connect_move.h"

#include <stdio.h>
#include <string.h>

#include <model/pitch/pitch_material.h>
#include <theory/tonality/modal_chords.h>
#include <theory/tonality/triad_rules.h>

#include "piece/request_chords.h"
#include "util/util.h"

/* A chord as pitch classes: root, third, fifth (and the seventh of a dominant seventh), and its degree in the key it is read in. */
typedef struct {
    int degree;
    size_t size;
    int notes[4];
} Chord;

/* The six orders of three notes, in the order itertools.permutations gives them in the reference script (ties keep the first). */
static const int PERMUTATIONS[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};

const char *connect_move_name(ConnectMove move) {
    switch (move) {
    case CONNECT_MOVE_PIVOT:
        return "pivot";
    case CONNECT_MOVE_COMMON_TONE:
        return "common-tone";
    case CONNECT_MOVE_CHROMATIC:
        return "chromatic";
    case CONNECT_MOVE_DIRECT:
        return "direct";
    }
    return "";
}

bool connect_move_from_name(const char *name, ConnectMove *out) {
    for (int i = CONNECT_MOVE_PIVOT; name != NULL && out != NULL && i <= CONNECT_MOVE_DIRECT; i++) {
        if (strcmp(name, connect_move_name((ConnectMove)i)) == 0) {
            *out = (ConnectMove)i;
            return true;
        }
    }
    return false;
}

const char *connect_smoothness_name(ConnectSmoothness smoothness) {
    return smoothness == CONNECT_ABRUPT ? "abrupt" : "smooth";
}

bool connect_smoothness_from_name(const char *name, ConnectSmoothness *out) {
    if (name == NULL || out == NULL) {
        return false;
    }
    if (strcmp(name, "smooth") == 0) {
        *out = CONNECT_SMOOTH;
        return true;
    }
    if (strcmp(name, "abrupt") == 0) {
        *out = CONNECT_ABRUPT;
        return true;
    }
    return false;
}

/* The triad on `degree` of the key: the notes a third apart in the key's material. False when the material has no such degrees. */
static bool key_triad(const SpelledKey *key, int degree, Chord *out) {
    int tonic = spelled_key_tonic_pitch_class(key);
    out->degree = degree;
    out->size = 3;
    for (int k = 0; k < 3; k++) {
        int step = pitch_material_step(key->material, (degree - 1 + 2 * k) % 7 + 1);
        if (step < 0) {
            return false;
        }
        out->notes[k] = util_pitch_class(tonic + step);
    }
    return true;
}

static StandardTonalityTriadQuality chord_quality(const Chord *chord, bool *found) {
    int third = util_pitch_class(chord->notes[1] - chord->notes[0]);
    int fifth = util_pitch_class(chord->notes[2] - chord->notes[0]);
    for (int q = 0; q < STANDARD_TONALITY_TRIAD_QUALITY_COUNT; q++) {
        int semitones[3];
        if (standard_tonality_triad_quality_semitones((StandardTonalityTriadQuality)q, semitones) && semitones[1] == third && semitones[2] == fifth) {
            *found = true;
            return (StandardTonalityTriadQuality)q;
        }
    }
    *found = false;
    return STANDARD_TONALITY_TRIAD_MAJOR;
}

static bool chord_is_diminished(const Chord *chord) {
    bool found;
    return chord_quality(chord, &found) == STANDARD_TONALITY_TRIAD_DIMINISHED;
}

static bool same_triad(const Chord *a, const Chord *b) {
    return a->notes[0] == b->notes[0] && a->notes[1] == b->notes[1] && a->notes[2] == b->notes[2];
}

static bool has_note(const Chord *chord, int note) {
    for (size_t i = 0; i < chord->size; i++) {
        if (chord->notes[i] == note) {
            return true;
        }
    }
    return false;
}

/* The pitch classes the two chords share, ascending (at most three). */
static size_t common_notes(const Chord *a, const Chord *b, int out[3]) {
    size_t count = 0;
    for (int note = 0; note < 12 && count < 3; note++) {
        if (has_note(a, note) && has_note(b, note)) {
            out[count++] = note;
        }
    }
    return count;
}

/* The dominant seventh of the key's tonic: major third and minor seventh whatever the mode. */
static Chord dominant_seventh(const SpelledKey *key) {
    int root = util_pitch_class(spelled_key_tonic_pitch_class(key) + 7);
    Chord chord = {5, 4, {root, util_pitch_class(root + 4), util_pitch_class(root + 7), util_pitch_class(root + 10)}};
    return chord;
}

static int note_motion(int a, int b) {
    int up = util_pitch_class(b - a);
    int down = util_pitch_class(a - b);
    return up < down ? up : down;
}

/* The least total semitone motion from the three notes of x to the three notes of y (root, third, fifth in any order); `steps` the motion of
   each note of the first least order, when given. */
static int chord_motion(const Chord *x, const Chord *y, int steps[3]) {
    int best = -1;
    for (int p = 0; p < 6; p++) {
        int each[3];
        int total = 0;
        for (int k = 0; k < 3; k++) {
            each[k] = note_motion(x->notes[k], y->notes[PERMUTATIONS[p][k]]);
            total += each[k];
        }
        if (best < 0 || total < best) {
            best = total;
            if (steps != NULL) {
                memcpy(steps, each, sizeof(each));
            }
        }
    }
    return best;
}

/* The chromatic test: no note shared, no note moves more than two semitones, and at least one moves a semitone onto a note the first key lacks. */
static bool moves_by_step(const Chord *x, const Chord *y, unsigned first_key_mask) {
    int shared[3];
    if (common_notes(x, y, shared) > 0) {
        return false;
    }
    int best = -1;
    int steps[3] = {0, 0, 0};
    int landing[3] = {0, 0, 0};
    for (int p = 0; p < 6; p++) {
        int each[3];
        int total = 0;
        for (int k = 0; k < 3; k++) {
            each[k] = note_motion(x->notes[k], y->notes[PERMUTATIONS[p][k]]);
            total += each[k];
        }
        if (best < 0 || total < best) {
            best = total;
            memcpy(steps, each, sizeof(each));
            for (int k = 0; k < 3; k++) {
                landing[k] = y->notes[PERMUTATIONS[p][k]];
            }
        }
    }
    bool small = steps[0] <= 2 && steps[1] <= 2 && steps[2] <= 2;
    bool semitone = false;
    for (int k = 0; k < 3; k++) {
        semitone = semitone || (steps[k] == 1 && (first_key_mask & (1u << landing[k])) == 0);
    }
    return small && semitone;
}

/* The text of the chord in the key, as request_read_chords reads it back as that chord; false when no text reads as it. */
static bool chord_text(const ComposerChords *chords, const SpelledKey *key, const Chord *chord, char out[PLAN_ROMAN_NUMERAL_MAX]) {
    const PitchMaterial *major = chords->materials.major;
    int root = util_pitch_class(chord->notes[0] - spelled_key_tonic_pitch_class(key));
    bool found;
    StandardTonalityTriadQuality quality = chord_quality(chord, &found);
    if (!found || major == NULL) {
        return false;
    }
    for (int degree = 1; degree <= 7; degree++) {
        int step = pitch_material_step(major, degree);
        if (step == root) {
            return composer_chord_text_of(chords, key, degree, 0, quality, NULL, out);
        }
        if (util_pitch_class(step - 1) == root) {
            return composer_chord_text_of(chords, key, degree, -1, quality, NULL, out);
        }
    }
    return false;
}

static void key_name_of(const SpelledKey *key, char *out, size_t size) {
    util_key_name(spelled_key_tonic_pitch_class(key), key->material, out, size);
}

static UrsatzStatus refuse(char *message, size_t size, const char *format, const char *first, const char *second) {
    if (message != NULL && size > 0) {
        snprintf(message, size, format, first, second);
    }
    return URSATZ_ERR_UNSATISFIABLE;
}

/* The chords Y can be: IV and II of the second key (IV and VI in minor) when smooth, its dominant seventh when abrupt. */
static size_t second_chords(const SpelledKey *to, ConnectSmoothness smoothness, Chord out[2], bool *good) {
    *good = true;
    if (smoothness == CONNECT_ABRUPT) {
        out[0] = dominant_seventh(to);
        return 1;
    }
    int second = composer_key_is_minor(to) ? 6 : 2;
    *good = key_triad(to, 4, &out[0]) && key_triad(to, second, &out[1]);
    return 2;
}

UrsatzStatus connect_move_plan(const ComposerChords *chords, const SpelledKey *from, const SpelledKey *to, ConnectMove move,
                               ConnectSmoothness smoothness, size_t bars, ConnectPlan *out, char *message, size_t message_size) {
    if (chords == NULL || from == NULL || to == NULL || out == NULL || from->material == NULL || to->material == NULL || (bars != 4 && bars != 8) ||
        (int)move < CONNECT_MOVE_PIVOT || (int)move > CONNECT_MOVE_DIRECT || (int)smoothness < CONNECT_SMOOTH || (int)smoothness > CONNECT_ABRUPT) {
        if (message != NULL && message_size > 0) {
            snprintf(message, message_size, "a connecting phrase needs two keys, a move and 4 or 8 bars");
        }
        return URSATZ_ERR_REQUEST;
    }
    if (pitch_material_is_modal_key(NULL, from->material) || pitch_material_is_modal_key(NULL, to->material)) {
        return refuse(message, message_size, "%s%s", "a connecting phrase joins major and minor keys", "");
    }
    char from_name[32];
    char to_name[32];
    key_name_of(from, from_name, sizeof(from_name));
    key_name_of(to, to_name, sizeof(to_name));

    Chord firsts[7];
    size_t first_count = 0;
    for (int d = 1; d <= 7; d++) {
        Chord triad;
        if (key_triad(from, d, &triad) && !chord_is_diminished(&triad)) {
            firsts[first_count++] = triad;
        }
    }
    Chord seconds[2];
    bool good;
    size_t second_count = second_chords(to, smoothness, seconds, &good);
    if (!good || first_count == 0) {
        return refuse(message, message_size, "%s and %s have no triads to connect", from_name, to_name);
    }
    unsigned first_key_mask = pitch_material_mask(from->material, spelled_key_tonic_pitch_class(from));
    bool minor_to = composer_key_is_minor(to);

    Chord x = {0, 0, {0, 0, 0, 0}};
    Chord y = {0, 0, {0, 0, 0, 0}};
    switch (move) {
    case CONNECT_MOVE_PIVOT: {
        static const int RANK_MAJOR[7] = {3, 0, 4, 1, 5, 2, 6}; /* rank of degree 1..7 in 2 4 6 1 3 5 7 */
        static const int RANK_MINOR[7] = {3, 6, 2, 0, 5, 1, 4}; /* rank of degree 1..7 in 4 6 3 1 7 5 2 */
        const int *rank = minor_to ? RANK_MINOR : RANK_MAJOR;
        bool found = false;
        int best_rank = 0;
        Chord own = {0, 0, {0, 0, 0, 0}};
        for (size_t i = 0; i < first_count; i++) {
            for (int d = 1; d <= 7; d++) {
                Chord candidate;
                if (!key_triad(to, d, &candidate) || chord_is_diminished(&candidate) || !same_triad(&firsts[i], &candidate)) {
                    continue;
                }
                if (!found || rank[d - 1] < best_rank) {
                    found = true;
                    best_rank = rank[d - 1];
                    x = firsts[i];
                    own = candidate;
                }
            }
        }
        if (!found) {
            return refuse(message, message_size, "%s and %s share no chord", from_name, to_name);
        }
        bool in_pre = smoothness == CONNECT_SMOOTH && (own.degree == 4 || own.degree == (minor_to ? 6 : 2));
        if (in_pre) {
            y = own;
        } else {
            int best = -1;
            for (size_t j = 0; j < second_count; j++) {
                int motion = chord_motion(&x, &seconds[j], NULL);
                if (best < 0 || motion < best) {
                    best = motion;
                    y = seconds[j];
                }
            }
        }
        break;
    }
    case CONNECT_MOVE_COMMON_TONE: {
        bool found = false;
        int best_common = 0;
        int best_motion = 0;
        for (size_t i = 0; i < first_count; i++) {
            for (size_t j = 0; j < second_count; j++) {
                int shared[3];
                size_t count = common_notes(&firsts[i], &seconds[j], shared);
                if (count == 0 || same_triad(&firsts[i], &seconds[j])) {
                    continue;
                }
                int motion = chord_motion(&firsts[i], &seconds[j], NULL);
                if (!found || (int)count > best_common || ((int)count == best_common && motion < best_motion)) {
                    found = true;
                    best_common = (int)count;
                    best_motion = motion;
                    x = firsts[i];
                    y = seconds[j];
                }
            }
        }
        if (!found) {
            const char *fmt = smoothness == CONNECT_ABRUPT ? "no chord of %s shares a tone with %s's V7"
                              : minor_to                    ? "no chord of %s shares a tone with %s's IV or VI"
                                                            : "no chord of %s shares a tone with %s's IV or II";
            return refuse(message, message_size, fmt, from_name, to_name);
        }
        break;
    }
    case CONNECT_MOVE_CHROMATIC: {
        bool found = false;
        int best_motion = 0;
        for (size_t i = 0; i < first_count; i++) {
            for (size_t j = 0; j < second_count; j++) {
                if (!moves_by_step(&firsts[i], &seconds[j], first_key_mask)) {
                    continue;
                }
                int motion = chord_motion(&firsts[i], &seconds[j], NULL);
                if (!found || motion < best_motion) {
                    found = true;
                    best_motion = motion;
                    x = firsts[i];
                    y = seconds[j];
                }
            }
        }
        if (!found) {
            const char *fmt = smoothness == CONNECT_ABRUPT ? "no chord of %s moves by step to %s's V7"
                              : minor_to                    ? "no chord of %s moves by step to %s's IV or VI"
                                                            : "no chord of %s moves by step to %s's IV or II";
            return refuse(message, message_size, fmt, from_name, to_name);
        }
        break;
    }
    case CONNECT_MOVE_DIRECT:
        if (!key_triad(from, 5, &x)) {
            return refuse(message, message_size, "%s and %s have no triads to connect", from_name, to_name);
        }
        if (smoothness == CONNECT_SMOOTH) {
            if (!key_triad(to, 1, &y)) {
                return refuse(message, message_size, "%s and %s have no triads to connect", from_name, to_name);
            }
        } else {
            y = dominant_seventh(to);
        }
        break;
    }

    ConnectPlan plan;
    memset(&plan, 0, sizeof(plan));
    plan.bars = bars;
    plan.x_degree = x.degree;
    plan.y_degree = y.degree;
    plan.y_dominant = y.size == 4;
    plan.common_count = common_notes(&x, &y, plan.common);
    {
        int best = -1;
        for (int p = 0; p < 6; p++) {
            int each[3];
            int total = 0;
            for (int k = 0; k < 3; k++) {
                each[k] = note_motion(x.notes[k], y.notes[PERMUTATIONS[p][k]]);
                total += each[k];
            }
            if (best < 0 || total < best) {
                best = total;
                for (int k = 0; k < 3; k++) {
                    plan.from_notes[k] = x.notes[k];
                    plan.to_notes[k] = y.notes[PERMUTATIONS[p][k]];
                    plan.steps[k] = each[k];
                }
            }
        }
    }
    plan.move = move;
    plan.smoothness = smoothness;

    Chord tonic;
    char texts[4][PLAN_ROMAN_NUMERAL_MAX];
    if (!key_triad(from, 1, &tonic) || !chord_text(chords, from, &tonic, texts[0]) || !chord_text(chords, from, &x, texts[1]) ||
        (!plan.y_dominant && !chord_text(chords, to, &y, texts[2]))) {
        return refuse(message, message_size, "%s and %s: a chord of the move has no chord text", from_name, to_name);
    }
    if (plan.y_dominant) {
        snprintf(texts[2], sizeof(texts[2]), "V7");
    }
    snprintf(texts[3], sizeof(texts[3]), "V7");
    size_t per_chord = bars / 4;
    for (size_t bar = 0; bar < bars; bar++) {
        snprintf(plan.chords[bar], sizeof(plan.chords[bar]), "%s", texts[bar / per_chord]);
    }
    *out = plan;
    return URSATZ_OK;
}

ConnectMove connect_move_default(const Relation *relation, const ComposerChords *chords, const SpelledKey *from, const SpelledKey *to,
                                 ConnectSmoothness smoothness) {
    ConnectPlan plan;
    char message[128];
    if (relation != NULL && relation->family == RELATION_FAMILY_TONAL) {
        for (size_t i = 0; i < relation->tonal.move_count; i++) {
            ConnectMove move;
            switch (relation->tonal.moves[i]) {
            case RELATION_MOVE_PIVOT:
                move = CONNECT_MOVE_PIVOT;
                break;
            case RELATION_MOVE_COMMON_TONE:
                move = CONNECT_MOVE_COMMON_TONE;
                break;
            case RELATION_MOVE_CHROMATIC:
                move = CONNECT_MOVE_CHROMATIC;
                break;
            case RELATION_MOVE_DIRECT:
                move = CONNECT_MOVE_DIRECT;
                break;
            default:
                continue;
            }
            if (connect_move_plan(chords, from, to, move, smoothness, 4, &plan, message, sizeof(message)) == URSATZ_OK) {
                return move;
            }
        }
    }
    if (connect_move_plan(chords, from, to, CONNECT_MOVE_PIVOT, smoothness, 4, &plan, message, sizeof(message)) == URSATZ_OK) {
        return CONNECT_MOVE_PIVOT;
    }
    if (connect_move_plan(chords, from, to, CONNECT_MOVE_CHROMATIC, smoothness, 4, &plan, message, sizeof(message)) == URSATZ_OK) {
        return CONNECT_MOVE_CHROMATIC;
    }
    return CONNECT_MOVE_DIRECT;
}
