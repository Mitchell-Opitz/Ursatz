#include "piece/section_blueprint.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ursatz_composer/harmony_chords.h>

#include "structure/plan_util.h"

/*
 * A bar that gives no melody, rhythm or job takes the rhythm of the section's accents (R-798): a note on each accent lasting to the next, the last to the
 * bar's end, and a gap before the first when it is not at 0 (`x:q. x:q. x:q` for 0, 3/2 and 3 in 4/4). The basic idea's bars stay open when the section
 * brings a motive of its own: the motive gives them.
 */
static void give_accent_rhythm(GrowBlueprint *blueprint, const SectionDescription *description, const PlanMeter *meter, size_t basic_first, size_t basic_count,
                               bool own_motive) {
    Rational beat = {1, meter->beat_unit > 0 ? meter->beat_unit : 4};
    Rational bar;
    if (description->accent_count == 0 || rational_mul_int(beat, meter->beats_per_bar, &bar) != RATIONAL_OK) {
        return;
    }
    for (size_t b = 0; b < blueprint->bar_count; b++) {
        GrowBlueprintBar *bar_spec = &blueprint->bars[b];
        if (bar_spec->has_melody || bar_spec->has_rhythm || bar_spec->job != GROW_JOB_NONE || (own_motive && b >= basic_first && b < basic_first + basic_count)) {
            continue;
        }
        GrowBlueprintLine line;
        memset(&line, 0, sizeof(line));
        for (size_t a = 0; a < description->accent_count && line.count < GROW_BLUEPRINT_NOTES; a++) {
            Rational at, next, length;
            if (rational_mul(description->accents[a], beat, &at) != RATIONAL_OK ||
                (a + 1 < description->accent_count ? rational_mul(description->accents[a + 1], beat, &next) : rational_add(bar, (Rational){0, 1}, &next)) != RATIONAL_OK ||
                rational_sub(next, at, &length) != RATIONAL_OK || length.num <= 0) {
                return;
            }
            line.notes[line.count++] = plan_note(60, at, length);
        }
        bar_spec->has_rhythm = true;
        bar_spec->rhythm = line;
    }
}

void piece_blueprint_accent(const PieceSection *section, const PlanMeter *meter, bool own_motive, GrowBlueprint *blueprint) {
    if (section->description.accent_count == 0) {
        return;
    }
    GrowRequest grow;
    SectionPairing pairing;
    memset(&grow, 0, sizeof(grow));
    size_t basic_first = 0;
    size_t basic_count = 0;
    const size_t per_bar = meter->beats_per_bar > 0 ? (size_t)meter->beats_per_bar : 1;
    if (piece_section_pairing(section, &pairing)) {
        grow.meter = *meter;
        grow.pairing = pairing;
        grow.bars = section->description.beats / per_bar;
        grow.construction = section->has_construction && !section->construction_auto ? &section->construction : NULL;
        (void)grow_blueprint_basic_bars(&grow, &basic_first, &basic_count);
    }
    give_accent_rhythm(blueprint, &section->description, meter, basic_first, basic_count, own_motive);
}

void piece_blueprint_accented(const PieceSection *section, const PlanMeter *meter, bool own_motive, GrowBlueprint *out) {
    *out = *section->blueprint;
    piece_blueprint_accent(section, meter, own_motive, out);
}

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
    /* an accented section's open bars take the accents' rhythm: the draw sees them on a copy, the section's blueprint stays as it was given */
    GrowBlueprint *edited = NULL;
    if (section->description.accent_count > 0) {
        edited = malloc(sizeof(*edited));
        if (!edited) {
            return PIECE_ERR_ALLOC;
        }
        piece_blueprint_accented(section, &request->meter, section->motive != NULL, edited);
        grow.blueprint = edited;
    }
    PieceResult result = grow_blueprint_draw(&grow, out, refusal) == GROW_OK ? PIECE_OK : PIECE_ERR_BAD_REQUEST;
    free(edited);
    return result;
}

PieceResult piece_blueprint_give(Plan *plan, const PieceRequest *request, const PieceSection *section, const SpelledKey *first_key, const SpelledKey *key, NodeId id,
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
        const SpelledKey *bar_key = first_key != NULL && bar < blueprint->bar_count / 2 ? first_key : key;
        result = piece_give_harmony_in(plan, chords, id, &harmony, &request->meter, bar_key, refusal->message, sizeof(refusal->message));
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
