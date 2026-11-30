#include "piece/connect_build.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <theory/knowledge/knowledge_snapshot.h>
#include <ursatz_composer/harmony_chords.h>
#include <ursatz_composer/melody_fill.h>

#include "piece/section_blueprint.h"

#include "util/util.h"

static void say(char *message, size_t size, const char *format, const char *first, const char *second) {
    if (message != NULL && size > 0) {
        snprintf(message, size, format, first, second);
    }
}

static ConnectMove connect_move_of(SectionMove move) {
    switch (move) {
    case SECTION_MOVE_COMMON_TONE:
        return CONNECT_MOVE_COMMON_TONE;
    case SECTION_MOVE_CHROMATIC:
        return CONNECT_MOVE_CHROMATIC;
    case SECTION_MOVE_DIRECT:
        return CONNECT_MOVE_DIRECT;
    case SECTION_MOVE_PIVOT:
        break;
    }
    return CONNECT_MOVE_PIVOT;
}

PieceResult piece_connect_chords(const PieceRequest *request, const PieceRegion *regions, size_t index, const KnowledgeSnapshot *knowledge,
                                 ConnectPlan *out, char *message, size_t size) {
    if (request == NULL || regions == NULL || out == NULL || knowledge == NULL || index >= request->section_count) {
        return PIECE_ERR_NULL;
    }
    const PieceSection *section = &request->sections[index];
    if (index == 0) {
        say(message, size, "a connecting phrase needs a section before it%s%s", "", "");
        return PIECE_ERR_BAD_REQUEST;
    }
    const SpelledKey *from = &regions[index - 1].key;
    const SpelledKey *to = &regions[index].key;
    if (spelled_key_equals(from, to)) {
        char name[32];
        util_key_name(spelled_key_tonic_pitch_class(to), to->material, name, sizeof(name));
        if (message != NULL && size > 0) {
            snprintf(message, size, "'%s' connects %s to %s", section->description.id, name, name);
        }
        return PIECE_ERR_BAD_REQUEST;
    }
    ComposerChords tones;
    char why[160] = "";
    if (!composer_chords_init(&tones, knowledge, why, sizeof(why))) {
        say(message, size, "%s%s", why, "");
        return PIECE_ERR_BAD_REQUEST;
    }
    ConnectSmoothness smoothness = section->description.connect.has_smoothness && section->description.connect.smoothness == SECTION_ABRUPT
                                       ? CONNECT_ABRUPT
                                       : CONNECT_SMOOTH;
    size_t per_bar = (size_t)request->meter.beats_per_bar;
    size_t bars = per_bar > 0 ? section->description.beats / per_bar : 0;
    ConnectMove move;
    if (section->description.connect.has_move) {
        move = connect_move_of(section->description.connect.move);
    } else {
        const Relation *relation = regions[index].relation[0] != '\0' ? knowledge_snapshot_relation(knowledge, regions[index].relation) : NULL;
        move = connect_move_default(relation, &tones, from, to, smoothness);
    }
    if (per_bar == 0 || section->description.beats % per_bar != 0 || (bars != 4 && bars != 8)) {
        say(message, size, "a connecting phrase is 4 or 8 whole bars%s%s", "", "");
        return PIECE_ERR_BAD_REQUEST;
    }
    char reason[192] = "";
    if (connect_move_plan(&tones, from, to, move, smoothness, bars, out, reason, sizeof(reason)) != URSATZ_OK) {
        say(message, size, "%s%s", reason, "");
        return PIECE_ERR_BAD_REQUEST;
    }
    return PIECE_OK;
}

/* The pitch with the pitch class nearest the middle of the melody's default range. */
static int nearest_in_range(int pitch_class) {
    const MelodyFillParams params = melody_fill_params_default();
    int middle = (params.range_low + params.range_high) / 2;
    int best = params.range_low;
    for (int midi = params.range_low; midi <= params.range_high; midi++) {
        if (midi % 12 == pitch_class && (best % 12 != pitch_class || abs(midi - middle) < abs(best - middle))) {
            best = midi;
        }
    }
    return best;
}

static void add_anchor(GrowBlueprintBar *bar, Rational offset, int midi) {
    for (size_t k = 0; k < bar->anchor_count; k++) {
        if (rational_cmp(bar->anchors[k].offset, offset) == 0) {
            return; /* the blueprint's own anchor stays */
        }
    }
    if (bar->anchor_count < GROW_BLUEPRINT_ANCHORS) {
        bar->anchors[bar->anchor_count].offset = offset;
        bar->anchors[bar->anchor_count].midi = midi;
        bar->anchor_count++;
    }
}

PieceResult piece_connect_blueprint(const PieceSection *section, const ConnectPlan *plan, const PlanMeter *meter, GrowBlueprint *out) {
    if (section->fill == PIECE_FILL_BLUEPRINT && section->blueprint) {
        *out = *section->blueprint;
    } else {
        memset(out, 0, sizeof(*out));
    }
    if (plan->bars > GROW_BLUEPRINT_BARS || (out->bar_count != 0 && out->bar_count != plan->bars)) {
        return PIECE_ERR_BAD_REQUEST;
    }
    out->bar_count = plan->bars;
    for (size_t b = 0; b < plan->bars; b++) {
        if (out->bars[b].chords[0] == '\0') {
            snprintf(out->bars[b].chords, sizeof(out->bars[b].chords), "%s", plan->chords[b]);
        }
    }
    piece_blueprint_accent(section, meter, true, out);
    const size_t half = plan->bars / 2;
    if (half == 0 || (plan->move != CONNECT_MOVE_COMMON_TONE && plan->move != CONNECT_MOVE_CHROMATIC)) {
        return PIECE_OK;
    }
    GrowBlueprintBar *before = &out->bars[half - 1];
    GrowBlueprintBar *after = &out->bars[half];
    if (!before->has_rhythm || before->rhythm.count == 0 || !after->has_rhythm || after->rhythm.count == 0 ||
        rational_cmp(after->rhythm.notes[0].offset, (Rational){0, 1}) != 0) {
        return PIECE_OK;
    }
    const Rational last = before->rhythm.notes[before->rhythm.count - 1].offset;
    if (plan->move == CONNECT_MOVE_COMMON_TONE && plan->common_count > 0) {
        const int midi = nearest_in_range(plan->common[0]);
        add_anchor(before, last, midi);
        add_anchor(after, (Rational){0, 1}, midi);
    } else if (plan->move == CONNECT_MOVE_CHROMATIC) {
        for (int k = 0; k < 3; k++) {
            if (plan->steps[k] != 1) {
                continue;
            }
            const int first = nearest_in_range(plan->from_notes[k]);
            const int up = ((plan->to_notes[k] - plan->from_notes[k]) % 12 + 12) % 12 == 1;
            add_anchor(before, last, first);
            add_anchor(after, (Rational){0, 1}, first + (up ? 1 : -1));
            break;
        }
    }
    return PIECE_OK;
}
