#include "piece/connect_build.h"

#include <stdio.h>
#include <string.h>

#include <theory/knowledge/knowledge_snapshot.h>
#include <ursatz_composer/harmony_chords.h>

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
