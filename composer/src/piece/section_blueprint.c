#include "piece/section_blueprint.h"

#include <stdio.h>
#include <string.h>

#include <ursatz_composer/harmony_chords.h>

#include "structure/plan_util.h"

PieceResult piece_blueprint_draw(const PieceRequest *request, const PieceSection *section, const SpelledKey *key, size_t index, GrowBlueprintDraw *out,
                                 GrowRefusal *refusal) {
    GrowRequest grow;
    SectionPairing pairing;
    memset(&grow, 0, sizeof(grow));
    memset(refusal, 0, sizeof(*refusal));
    const size_t per_bar = request->meter.beats_per_bar > 0 ? (size_t)request->meter.beats_per_bar : 1;
    if (!section->blueprint || !piece_section_pairing(section, &pairing)) {
        snprintf(refusal->message, sizeof(refusal->message), "the section has no blueprint");
        return PIECE_ERR_BAD_REQUEST;
    }
    grow.motive = section->motive;
    grow.key = *key;
    grow.meter = request->meter;
    grow.bars = section->description.beats / per_bar;
    grow.pairing = pairing;
    grow.construction = section->has_construction && !section->construction_auto ? &section->construction : NULL;
    grow.cadence = section->description.has_cadence ? section->description.cadence : CADENCE_TYPE_PERFECT_AUTHENTIC;
    grow.knowledge = request->knowledge;
    grow.blueprint = section->blueprint;
    grow.seed = request->seed + 64UL * (unsigned long)index;
    return grow_blueprint_draw(&grow, out, refusal) == GROW_OK ? PIECE_OK : PIECE_ERR_BAD_REQUEST;
}

PieceResult piece_blueprint_give(Plan *plan, const PieceRequest *request, const PieceSection *section, const SpelledKey *key, NodeId id,
                                 GrowRefusal *refusal) {
    ComposerChords tones;
    const ComposerChords *chords = request->knowledge != NULL && composer_chords_init(&tones, request->knowledge, NULL, 0) ? &tones : NULL;
    const GrowBlueprint *blueprint = section->blueprint;
    PieceResult result = PIECE_OK;
    /* The chords, a bar at a time: each bar's text is in the own-harmony syntax relative to the bar ("VI II@2"). */
    for (size_t bar = 0; result == PIECE_OK && blueprint != NULL && bar < blueprint->bar_count; bar++) {
        if (blueprint->bars[bar].chords[0] == '\0') {
            continue;
        }
        SectionHarmony harmony;
        if (strlen(blueprint->bars[bar].chords) >= sizeof(harmony.chords[0].text)) {
            snprintf(refusal->path, sizeof(refusal->path), "/blueprint/bars/%zu/chords", bar);
            snprintf(refusal->message, sizeof(refusal->message), "the chords of a bar are at most %zu characters", sizeof(harmony.chords[0].text) - 1);
            return PIECE_ERR_BAD_REQUEST;
        }
        memset(&harmony, 0, sizeof(harmony));
        harmony.kind = SECTION_HARMONY_CHORDS;
        harmony.chord_count = 1;
        harmony.chords[0].bar = (unsigned)bar + 1;
        snprintf(harmony.chords[0].text, sizeof(harmony.chords[0].text), "%.*s", (int)sizeof(harmony.chords[0].text) - 1, blueprint->bars[bar].chords);
        result = piece_give_harmony_in(plan, chords, id, &harmony, &request->meter, key, refusal->message, sizeof(refusal->message));
        if (result != PIECE_OK) {
            snprintf(refusal->path, sizeof(refusal->path), "/blueprint/bars/%zu/chords", bar);
        }
    }
    if (result == PIECE_OK && blueprint != NULL) {
        GrowResult given = grow_blueprint_give_melody(plan, id, blueprint, refusal);
        given = given == GROW_OK ? grow_blueprint_give_voices(plan, id, blueprint, refusal) : given;
        result = given == GROW_OK ? PIECE_OK : PIECE_ERR_BAD_REQUEST;
    }
    return result;
}
