#include "theory/knowledge/percussion_map.h"

#include <stddef.h>
#include <string.h>

#define KEYS (PERCUSSION_KEY_HIGHEST - PERCUSSION_KEY_LOWEST + 1)

static const PercussionKey kKeys[KEYS] = {
    {35, "Acoustic Bass Drum", NULL, 'F', 4, "normal"},
    {36, "Bass Drum 1", "kick", 'F', 4, "normal"},
    {37, "Side Stick", "side-stick", 'C', 5, "x"},
    {38, "Acoustic Snare", "snare", 'C', 5, "normal"},
    {39, "Hand Clap", "clap", 'C', 5, "x"},
    {40, "Electric Snare", NULL, 'C', 5, "normal"},
    {41, "Low Floor Tom", "floor-tom", 'G', 4, "normal"},
    {42, "Closed Hi-Hat", "closed-hat", 'G', 5, "x"},
    {43, "High Floor Tom", NULL, 'A', 4, "normal"},
    {44, "Pedal Hi-Hat", "pedal-hat", 'D', 4, "x"},
    {45, "Low Tom", "low-tom", 'B', 4, "normal"},
    {46, "Open Hi-Hat", "open-hat", 'G', 5, "circle-x"},
    {47, "Low-Mid Tom", "mid-tom", 'D', 5, "normal"},
    {48, "Hi-Mid Tom", NULL, 'D', 5, "normal"},
    {49, "Crash Cymbal 1", "crash", 'A', 5, "x"},
    {50, "High Tom", "high-tom", 'E', 5, "normal"},
    {51, "Ride Cymbal 1", "ride", 'F', 5, "x"},
    {52, "Chinese Cymbal", NULL, 'A', 5, "x"},
    {53, "Ride Bell", "ride-bell", 'F', 5, "diamond"},
    {54, "Tambourine", "tambourine", 'B', 4, "x"},
    {55, "Splash Cymbal", NULL, 'A', 5, "x"},
    {56, "Cowbell", "cowbell", 'E', 5, "triangle"},
    {57, "Crash Cymbal 2", NULL, 'A', 5, "x"},
    {58, "Vibraslap", NULL, 'C', 5, "normal"},
    {59, "Ride Cymbal 2", NULL, 'F', 5, "x"},
    {60, "Hi Bongo", NULL, 'C', 5, "normal"},
    {61, "Low Bongo", NULL, 'C', 5, "normal"},
    {62, "Mute Hi Conga", NULL, 'C', 5, "normal"},
    {63, "Open Hi Conga", NULL, 'C', 5, "normal"},
    {64, "Low Conga", NULL, 'C', 5, "normal"},
    {65, "High Timbale", NULL, 'C', 5, "normal"},
    {66, "Low Timbale", NULL, 'C', 5, "normal"},
    {67, "High Agogo", NULL, 'C', 5, "normal"},
    {68, "Low Agogo", NULL, 'C', 5, "normal"},
    {69, "Cabasa", NULL, 'C', 5, "normal"},
    {70, "Maracas", NULL, 'C', 5, "normal"},
    {71, "Short Whistle", NULL, 'C', 5, "normal"},
    {72, "Long Whistle", NULL, 'C', 5, "normal"},
    {73, "Short Guiro", NULL, 'C', 5, "normal"},
    {74, "Long Guiro", NULL, 'C', 5, "normal"},
    {75, "Claves", NULL, 'C', 5, "normal"},
    {76, "Hi Wood Block", NULL, 'C', 5, "normal"},
    {77, "Low Wood Block", NULL, 'C', 5, "normal"},
    {78, "Mute Cuica", NULL, 'C', 5, "normal"},
    {79, "Open Cuica", NULL, 'C', 5, "normal"},
    {80, "Mute Triangle", NULL, 'C', 5, "normal"},
    {81, "Open Triangle", NULL, 'C', 5, "normal"},
};

const PercussionKey *percussion_map_key(int key) {
    if (key < PERCUSSION_KEY_LOWEST || key > PERCUSSION_KEY_HIGHEST) {
        return NULL;
    }
    return &kKeys[key - PERCUSSION_KEY_LOWEST];
}

const PercussionKey *percussion_map_drum(const char *drum) {
    if (drum == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < KEYS; i++) {
        if (kKeys[i].drum != NULL && strcmp(kKeys[i].drum, drum) == 0) {
            return &kKeys[i];
        }
    }
    return NULL;
}
