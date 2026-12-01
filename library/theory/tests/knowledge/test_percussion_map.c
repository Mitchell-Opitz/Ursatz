#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "theory/knowledge/percussion_map.h"

/*
 * The General MIDI percussion key map (R-816): the 47 keys from 35 to 81, the K11 drum names of the keys a groove can name, where
 * and how each key is written, and the lookups that miss.
 */

static void test_keys(void) {
    int count = 0;
    for (int key = 0; key <= 127; key++) {
        const PercussionKey *entry = percussion_map_key(key);
        if (key < 35 || key > 81) {
            assert(entry == NULL);
            continue;
        }
        assert(entry != NULL && entry->key == key && entry->name != NULL && entry->name[0] != '\0' && entry->notehead != NULL);
        assert(entry->display_step >= 'A' && entry->display_step <= 'G' && entry->display_octave >= 4 && entry->display_octave <= 5);
        count++;
    }
    assert(count == 47);
    assert(percussion_map_key(34) == NULL && percussion_map_key(82) == NULL && percussion_map_key(-1) == NULL);
    assert(strcmp(percussion_map_key(35)->name, "Acoustic Bass Drum") == 0);
    assert(strcmp(percussion_map_key(81)->name, "Open Triangle") == 0);
}

static void test_display(void) {
    const PercussionKey *kick = percussion_map_key(36);
    assert(strcmp(kick->drum, "kick") == 0 && kick->display_step == 'F' && kick->display_octave == 4 && strcmp(kick->notehead, "normal") == 0);
    const PercussionKey *snare = percussion_map_key(38);
    assert(strcmp(snare->drum, "snare") == 0 && snare->display_step == 'C' && snare->display_octave == 5);
    const PercussionKey *hat = percussion_map_key(42);
    assert(strcmp(hat->drum, "closed-hat") == 0 && hat->display_step == 'G' && hat->display_octave == 5 && strcmp(hat->notehead, "x") == 0);
    assert(strcmp(percussion_map_key(46)->notehead, "circle-x") == 0);
    assert(strcmp(percussion_map_key(53)->notehead, "diamond") == 0);
    assert(strcmp(percussion_map_key(56)->notehead, "triangle") == 0);
    assert(percussion_map_key(44)->display_step == 'D' && percussion_map_key(44)->display_octave == 4);
    assert(percussion_map_key(35)->drum == NULL && percussion_map_key(40)->drum == NULL);
}

static void test_drums(void) {
    static const struct {
        const char *drum;
        int key;
    } named[] = {{"kick", 36},      {"side-stick", 37}, {"snare", 38},    {"clap", 39},       {"floor-tom", 41}, {"closed-hat", 42},
                 {"pedal-hat", 44}, {"low-tom", 45},    {"open-hat", 46}, {"mid-tom", 47},    {"crash", 49},     {"high-tom", 50},
                 {"ride", 51},      {"ride-bell", 53},  {"tambourine", 54}, {"cowbell", 56}};
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        const PercussionKey *entry = percussion_map_drum(named[i].drum);
        assert(entry != NULL && entry->key == named[i].key && strcmp(entry->drum, named[i].drum) == 0);
    }
    assert(percussion_map_drum("snare")->key == 38);
    assert(percussion_map_drum("triangle") == NULL && percussion_map_drum("") == NULL && percussion_map_drum(NULL) == NULL);
}

int main(void) {
    test_keys();
    test_display();
    test_drums();
    puts("percussion_map: all tests passed");
    return 0;
}
