#ifndef URSATZ_THEORY_KNOWLEDGE_PERCUSSION_MAP_H
#define URSATZ_THEORY_KNOWLEDGE_PERCUSSION_MAP_H

/*
 * The General MIDI Level 1 percussion key map (R-816, R-823): the 47 keys 35 to 81 a drum kit plays on channel 10, each with its
 * General MIDI name, the name K11 grooves use for it (`drum`, NULL for a key no groove names) and where and how a percussion staff
 * writes it (a display step and octave on the five-line staff and a MusicXML notehead). Source: General MIDI System Level 1,
 * percussion key map (MIDI Manufacturers Association, 1991). The table is static; nothing is allocated.
 */

typedef struct {
    int key;
    const char *name;
    const char *drum;
    char display_step;
    int display_octave;
    const char *notehead;
} PercussionKey;

#define PERCUSSION_KEY_LOWEST 35
#define PERCUSSION_KEY_HIGHEST 81

/* The entry of a key, or NULL outside 35 to 81. */
const PercussionKey *percussion_map_key(int key);

/* The entry whose `drum` is `drum`, or NULL for a name the table does not hold. */
const PercussionKey *percussion_map_drum(const char *drum);

#endif
