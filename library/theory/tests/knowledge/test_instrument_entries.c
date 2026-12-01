#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "theory/knowledge/knowledge_snapshot.h"

/*
 * The K12 instrument entries: the piano's fields as the build embeds them, the range test at both ends, the solo piano ensemble
 * resolving its one slot to the piano, user files with a reversed range and with an unknown instrument refused with the file, the id
 * and the field, and the lookups of other kinds returning NULL.
 */

static KnowledgeSnapshot *build(const KnowledgeUserFile *files, size_t count) {
    KnowledgeSnapshot *snapshot = NULL;
    char message[256];
    assert(knowledge_snapshot_build(files, count, &snapshot, message, sizeof(message)) == KNOWLEDGE_OK);
    assert(snapshot != NULL && message[0] == '\0');
    return snapshot;
}

static void test_piano(void) {
    KnowledgeSnapshot *snapshot = build(NULL, 0);
    const Instrument *piano = knowledge_snapshot_instrument(snapshot, "omt.instrument.piano");
    assert(piano != NULL && strcmp(piano->id, "omt.instrument.piano") == 0 && strcmp(piano->name, "Piano") == 0);
    assert(strcmp(piano->family, "keyboard") == 0 && piano->transposition == 0);
    assert(piano->staff_count == 2 && piano->clefs[0] == INSTRUMENT_CLEF_TREBLE && piano->clefs[1] == INSTRUMENT_CLEF_BASS);
    assert(piano->lowest == 21 && piano->highest == 108 && !piano->has_comfortable_range);
    assert(piano->general_midi_program == 0 && piano->sustain_pedal);
    assert(piano->has_keyboard && piano->hand_span == 12 && piano->notes_per_hand == 5 && piano->hand_crossing);
    assert(!instrument_in_range(piano, 20) && instrument_in_range(piano, 21));
    assert(instrument_in_range(piano, 108) && !instrument_in_range(piano, 109));
    assert(!instrument_in_range(NULL, 60));
    knowledge_snapshot_destroy(snapshot);
}

/* The General MIDI entries (R-817): no range, so every MIDI number is in range; the program, the transposition and the clefs of each. */
static void test_general_midi(void) {
    KnowledgeSnapshot *snapshot = build(NULL, 0);
    const Instrument *trumpet = knowledge_snapshot_instrument(snapshot, "general-midi.instrument.trumpet");
    assert(trumpet != NULL && strcmp(trumpet->name, "Trumpet") == 0 && strcmp(trumpet->family, "brass") == 0);
    assert(trumpet->general_midi_program == 56 && trumpet->transposition == -2);
    assert(trumpet->staff_count == 1 && trumpet->clefs[0] == INSTRUMENT_CLEF_TREBLE);
    assert(!trumpet->has_range && !trumpet->percussion && !trumpet->sustain_pedal && !trumpet->has_keyboard);
    assert(instrument_in_range(trumpet, 0) && instrument_in_range(trumpet, 127) && !instrument_in_range(trumpet, 128) && !instrument_in_range(trumpet, -1));
    const struct {
        const char *id;
        int program;
        int transposition;
        size_t staves;
    } expected[] = {{"trombone", 57, 0, 1}, {"french-horn", 60, -7, 1}, {"electric-bass", 33, -12, 1}, {"strings", 48, 0, 2},
                    {"flute", 73, 0, 1},    {"clarinet", 71, -2, 1},    {"square-lead", 80, 0, 1}};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        char id[64];
        snprintf(id, sizeof(id), "general-midi.instrument.%s", expected[i].id);
        const Instrument *found = knowledge_snapshot_instrument(snapshot, id);
        assert(found != NULL && found->general_midi_program == expected[i].program && found->transposition == expected[i].transposition);
        assert((size_t)found->staff_count == expected[i].staves && !found->has_range && !found->percussion);
    }
    const Instrument *strings = knowledge_snapshot_instrument(snapshot, "general-midi.instrument.strings");
    assert(strings->clefs[0] == INSTRUMENT_CLEF_TREBLE && strings->clefs[1] == INSTRUMENT_CLEF_BASS);
    const Instrument *kit = knowledge_snapshot_instrument(snapshot, "general-midi.instrument.percussion");
    assert(kit != NULL && strcmp(kit->name, "Drum kit") == 0 && strcmp(kit->family, "percussion") == 0);
    assert(kit->percussion && kit->staff_count == 1 && kit->clefs[0] == INSTRUMENT_CLEF_PERCUSSION && kit->general_midi_program == 0 && !kit->has_range);
    /* the piano still has its range and is not percussion */
    const Instrument *piano = knowledge_snapshot_instrument(snapshot, "omt.instrument.piano");
    assert(piano->has_range && !piano->percussion);
    knowledge_snapshot_destroy(snapshot);
}

static void test_horn_band(void) {
    KnowledgeSnapshot *snapshot = build(NULL, 0);
    const EnsembleTemplate *band = knowledge_snapshot_ensemble(snapshot, "general-midi.instrument.horn-band");
    assert(band != NULL && strcmp(band->name, "Horn band") == 0 && band->slot_count == 6);
    static const char *const names[6] = {"Trumpets", "Horns", "Bass", "Piano", "Strings", "Drums"};
    static const int players[6] = {2, 2, 1, 1, 1, 1};
    for (size_t i = 0; i < 6; i++) {
        assert(strcmp(band->slots[i].name, names[i]) == 0 && band->slots[i].players == players[i]);
        assert(knowledge_snapshot_instrument(snapshot, band->slots[i].instrument) != NULL);
    }
    assert(band->slots[0].role_count == 1 && strcmp(band->slots[0].roles[0], "melody") == 0);
    assert(band->slots[1].role_count == 2 && strcmp(band->slots[1].roles[0], "harmony-line") == 0 &&
           strcmp(band->slots[1].roles[1], "counter-melody") == 0);
    assert(strcmp(band->slots[3].instrument, "omt.instrument.piano") == 0 && band->slots[3].role_count == 2 &&
           strcmp(band->slots[3].roles[1], "accompaniment") == 0);
    assert(band->slots[5].role_count == 1 && strcmp(band->slots[5].roles[0], "drums") == 0);
    /* the solo piano names no roles */
    const EnsembleTemplate *solo = knowledge_snapshot_ensemble(snapshot, "omt.instrument.solo-piano");
    assert(solo->slots[0].role_count == 0);
    knowledge_snapshot_destroy(snapshot);
}

static void test_ensemble(void) {
    KnowledgeSnapshot *snapshot = build(NULL, 0);
    const EnsembleTemplate *solo = knowledge_snapshot_ensemble(snapshot, "omt.instrument.solo-piano");
    assert(solo != NULL && strcmp(solo->name, "Solo piano") == 0 && solo->slot_count == 1);
    assert(strcmp(solo->slots[0].name, "Piano") == 0 && solo->slots[0].players == 1);
    assert(knowledge_snapshot_instrument(snapshot, solo->slots[0].instrument) ==
           knowledge_snapshot_instrument(snapshot, "omt.instrument.piano"));
    knowledge_snapshot_destroy(snapshot);
}

static const char *USER_HEAD = "{\"schema\":\"ursatz-knowledge\",\"schema_version\":1,\"source\":\"user\",\"entries\":[";

static void refused(const char *entries, const char *path, const char *id, const char *field) {
    char text[1024];
    snprintf(text, sizeof(text), "%s%s]}", USER_HEAD, entries);
    KnowledgeUserFile file = {path, text};
    KnowledgeSnapshot *snapshot = NULL;
    char message[256];
    assert(knowledge_snapshot_build(&file, 1, &snapshot, message, sizeof(message)) == KNOWLEDGE_ERR_FIELD);
    assert(snapshot == NULL);
    assert(strstr(message, path) != NULL && strstr(message, id) != NULL && strstr(message, field) != NULL);
}

static void test_refusals(void) {
    refused("{\"id\":\"user.instrument.flute\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"flute\","
            "\"content\":{\"family\":\"woodwinds\",\"transposition\":0,\"clefs\":[\"treble\"],"
            "\"range\":{\"lowest\":96,\"highest\":60},\"general_midi_program\":73},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "flute.json", "user.instrument.flute", "content.range");
    refused("{\"id\":\"user.instrument.flute\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"flute\","
            "\"content\":{\"family\":\"woodwinds\",\"transposition\":0,\"clefs\":[\"treble\",\"bass\",\"alto\",\"tenor\",\"treble\"],"
            "\"range\":{\"lowest\":60,\"highest\":96},\"general_midi_program\":73},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "flute.json", "user.instrument.flute", "content.clefs");
    refused("{\"id\":\"user.instrument.duo\",\"kind\":\"instrument\",\"subtype\":\"ensemble\",\"name\":\"duo\","
            "\"content\":{\"slots\":[{\"instrument\":\"user.instrument.none\",\"name\":\"One\",\"players\":1}]},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "duo.json", "user.instrument.duo", "content.slots");
    /* the keyboard fields (R-828): only a keyboard instrument has them, and the numbers are bounded */
    refused("{\"id\":\"user.instrument.horn\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"horn\","
            "\"content\":{\"family\":\"brass\",\"transposition\":0,\"clefs\":[\"treble\"],"
            "\"range\":{\"lowest\":40,\"highest\":80},\"general_midi_program\":60,"
            "\"keyboard\":{\"hand_span\":12,\"notes_per_hand\":5,\"hand_crossing\":true}},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "horn.json", "user.instrument.horn", "content.keyboard");
    refused("{\"id\":\"user.instrument.organ\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"organ\","
            "\"content\":{\"family\":\"keyboard\",\"transposition\":0,\"clefs\":[\"treble\",\"bass\"],"
            "\"range\":{\"lowest\":36,\"highest\":96},\"general_midi_program\":19,"
            "\"keyboard\":{\"hand_span\":30,\"notes_per_hand\":5,\"hand_crossing\":true}},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "organ.json", "user.instrument.organ", "content.keyboard");
    /* only a General MIDI entry may leave the range out */
    refused("{\"id\":\"user.instrument.flute\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"flute\","
            "\"content\":{\"family\":\"woodwinds\",\"transposition\":0,\"clefs\":[\"treble\"],\"general_midi_program\":73},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "flute.json", "user.instrument.flute", "content.range");
    refused("{\"id\":\"user.instrument.duo\",\"kind\":\"instrument\",\"subtype\":\"ensemble\",\"name\":\"duo\","
            "\"content\":{\"slots\":[{\"instrument\":\"omt.instrument.piano\",\"name\":\"One\",\"players\":1,\"roles\":[\"tuba\"]}]},"
            "\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "duo.json", "user.instrument.duo", "content.slots");
    refused("{\"id\":\"user.instrument.duo\",\"kind\":\"instrument\",\"subtype\":\"ensemble\",\"name\":\"duo\","
            "\"content\":{\"slots\":[{\"instrument\":\"omt.instrument.piano\",\"name\":\"One\",\"players\":1,"
            "\"roles\":[\"melody\",\"melody\"]}]},\"citations\":[],\"status\":\"reference\",\"version\":1}",
            "duo.json", "user.instrument.duo", "content.slots");
}

static void test_user_ensemble(void) {
    const char *entries =
        "{\"id\":\"user.instrument.flute\",\"kind\":\"instrument\",\"subtype\":\"instrument\",\"name\":\"flute\","
        "\"content\":{\"family\":\"woodwinds\",\"transposition\":0,\"clefs\":[\"treble\"],"
        "\"range\":{\"lowest\":60,\"highest\":96},\"comfortable_range\":{\"lowest\":62,\"highest\":90},\"general_midi_program\":73},"
        "\"citations\":[],\"status\":\"reference\",\"version\":1},"
        "{\"id\":\"user.instrument.duo\",\"kind\":\"instrument\",\"subtype\":\"ensemble\",\"name\":\"duo\","
        "\"content\":{\"slots\":[{\"instrument\":\"user.instrument.flute\",\"name\":\"Flute\",\"players\":1},"
        "{\"instrument\":\"omt.instrument.piano\",\"name\":\"Piano\",\"players\":1}]},"
        "\"citations\":[],\"status\":\"reference\",\"version\":1}";
    char text[2048];
    snprintf(text, sizeof(text), "%s%s]}", USER_HEAD, entries);
    KnowledgeUserFile file = {"duo.json", text};
    KnowledgeSnapshot *snapshot = build(&file, 1);
    const Instrument *flute = knowledge_snapshot_instrument(snapshot, "user.instrument.flute");
    assert(flute != NULL && flute->staff_count == 1 && flute->has_comfortable_range && flute->comfortable_lowest == 62);
    assert(!flute->sustain_pedal && !flute->has_keyboard);
    const EnsembleTemplate *duo = knowledge_snapshot_ensemble(snapshot, "user.instrument.duo");
    assert(duo != NULL && duo->slot_count == 2);
    assert(knowledge_snapshot_instrument(snapshot, duo->slots[1].instrument) ==
           knowledge_snapshot_instrument(snapshot, "omt.instrument.piano"));
    knowledge_snapshot_destroy(snapshot);
}

static void test_other_kinds(void) {
    KnowledgeSnapshot *snapshot = build(NULL, 0);
    assert(knowledge_snapshot_instrument(snapshot, "omt.material.major") == NULL);
    assert(knowledge_snapshot_ensemble(snapshot, "omt.material.major") == NULL);
    assert(knowledge_snapshot_instrument(snapshot, "omt.instrument.none") == NULL);
    assert(knowledge_snapshot_instrument(NULL, "omt.instrument.piano") == NULL);
    knowledge_snapshot_destroy(snapshot);
}

int main(void) {
    test_piano();
    test_general_midi();
    test_horn_band();
    test_ensemble();
    test_refusals();
    test_user_ensemble();
    test_other_kinds();
    puts("instrument_entries: all tests passed");
    return 0;
}
