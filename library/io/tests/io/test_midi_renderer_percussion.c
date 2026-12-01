#include "io/tests/io/midi_render_test_util.h"

/*
 * Percussion parts and one channel a part (R-816): a pitched part of two voices and a percussion part of two voices with
 * channel_per_part put the pitched notes on channel 0 under one program change and the drum notes on channel 9 under C9 00; without
 * channel_per_part and without percussion the part keeps one channel a voice; a percussion part on channel 9 in either mode;
 * overlapping notes of one channel and one pitch are joined into one; more than 15 pitched parts are refused and the drums do not
 * count against the 15.
 */

typedef struct {
    uint32_t tick;
    unsigned char status;
    unsigned char first;
    unsigned char second;
    int meta;
    char text[64];
} Ev;

static size_t read_events(const SmfTrack *track, Ev *out) {
    size_t position = 0, count = 0;
    uint32_t tick = 0;
    while (position < track->size) {
        tick += test_read_vlq(track, &position);
        Ev *e = &out[count++];
        memset(e, 0, sizeof(*e));
        e->tick = tick;
        e->meta = -1;
        unsigned char status = track->data[position++];
        e->status = status;
        if (status == 0xFF) {
            e->meta = track->data[position++];
            uint32_t length = test_read_vlq(track, &position);
            if (length < sizeof(e->text)) {
                memcpy(e->text, track->data + position, length);
            }
            position += length;
        } else if ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0) {
            e->first = track->data[position++];
        } else {
            e->first = track->data[position++];
            e->second = track->data[position++];
        }
    }
    return count;
}

static MidiRenderResult render(const TestNotes *notes, const MidiRenderOptions *options, unsigned char **data, size_t *size) {
    return midi_renderer_render_with_options(notes->events, notes->pitches, notes->count, NULL, NULL, NULL, 0, options, 480, data, size);
}

/* The note-ons of a track on `channel`, and how many events of each kind it holds. */
typedef struct {
    size_t note_ons;
    size_t note_offs;
    size_t program_changes;
    unsigned char program;
    unsigned channel_of_program;
    unsigned off_channels_other;
} Counts;

static Counts count_track(const SmfTrack *track, unsigned channel) {
    Ev events[256];
    size_t n = read_events(track, events);
    Counts c;
    memset(&c, 0, sizeof(c));
    for (size_t i = 0; i < n; i++) {
        unsigned kind = events[i].status & 0xF0, on = events[i].status & 0x0F;
        if (kind == 0x90 || kind == 0x80) {
            if (on != channel) {
                c.off_channels_other++;
            }
            if (kind == 0x90) {
                c.note_ons++;
            } else {
                c.note_offs++;
            }
        } else if (kind == 0xC0) {
            c.program_changes++;
            c.program = events[i].first;
            c.channel_of_program = on;
        }
    }
    return c;
}

static void test_pitched_and_drums(void) {
    TestNotes notes;
    test_notes_init(&notes);
    test_notes_add(&notes, 0, 1, 1, 4, 60, "pa");
    test_notes_add(&notes, 0, 1, 1, 4, 64, "pb");
    test_notes_add(&notes, 1, 4, 1, 4, 62, "pa");
    test_notes_add(&notes, 0, 1, 1, 8, 36, "da");
    test_notes_add(&notes, 1, 8, 1, 8, 42, "db");
    test_notes_add(&notes, 1, 4, 1, 8, 38, "da");
    const char *pitched_voices[2] = {"pa", "pb"};
    const char *drum_voices[2] = {"da", "db"};
    MidiRenderPart parts[2] = {{"Piano", 0, pitched_voices, 2, NULL, 0, false}, {"Drums", 0, drum_voices, 2, NULL, 0, true}};
    MidiRenderOptions options;
    memset(&options, 0, sizeof(options));
    options.parts = parts;
    options.part_count = 2;
    options.channel_per_part = true;
    unsigned char *data = NULL;
    size_t size = 0;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    TestSmf smf;
    test_smf_parse(data, size, &smf);
    assert(smf.track_count == 3);
    Counts piano = count_track(&smf.tracks[1], 0);
    assert(piano.note_ons == 3 && piano.note_offs == 3 && piano.off_channels_other == 0);
    assert(piano.program_changes == 1 && piano.channel_of_program == 0 && piano.program == 0);
    Counts drums = count_track(&smf.tracks[2], 9);
    assert(drums.note_ons == 3 && drums.note_offs == 3 && drums.off_channels_other == 0);
    assert(drums.program_changes == 1 && drums.channel_of_program == 9 && drums.program == 0);
    Ev events[256];
    size_t n = read_events(&smf.tracks[2], events);
    assert(n >= 4 && events[0].meta == 0x03 && strcmp(events[0].text, "Drums") == 0);
    assert(events[1].status == 0xC9 && events[1].first == 0x00 && events[1].tick == 0);
    free(smf.tracks);
    free(data);

    /* without channel_per_part the pitched part keeps one channel a voice, the drums stay on channel 9 */
    options.channel_per_part = false;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    test_smf_parse(data, size, &smf);
    assert(smf.track_count == 3);
    n = read_events(&smf.tracks[1], events);
    assert(events[1].status == 0xC0 && events[2].status == 0xC1);
    drums = count_track(&smf.tracks[2], 9);
    assert(drums.note_ons == 3 && drums.off_channels_other == 0 && drums.program_changes == 1 && drums.channel_of_program == 9);
    free(smf.tracks);
    free(data);

    /* the same pitched part alone, channel_per_part false: one channel a voice, as before parts had percussion */
    options.part_count = 1;
    TestNotes pitched_only;
    test_notes_init(&pitched_only);
    test_notes_add(&pitched_only, 0, 1, 1, 4, 60, "pa");
    test_notes_add(&pitched_only, 0, 1, 1, 4, 64, "pb");
    test_notes_add(&pitched_only, 1, 4, 1, 4, 62, "pa");
    assert(render(&pitched_only, &options, &data, &size) == MIDI_RENDER_OK);
    test_smf_parse(data, size, &smf);
    assert(smf.track_count == 2);
    n = read_events(&smf.tracks[1], events);
    assert(events[0].meta == 0x03 && events[1].status == 0xC0 && events[2].status == 0xC1);
    free(smf.tracks);
    free(data);
    test_notes_free(&pitched_only);
    test_notes_free(&notes);
}

static void test_overlap_joined(void) {
    TestNotes notes;
    test_notes_init(&notes);
    test_notes_add(&notes, 0, 1, 1, 2, 60, "va");  /* 0 to 960 */
    test_notes_add(&notes, 1, 4, 1, 2, 60, "vb");  /* 480 to 1440, the same pitch over an overlap */
    test_notes_add(&notes, 3, 4, 1, 4, 60, "va");  /* starts where the joined note ends: a note of its own */
    const char *voices[2] = {"va", "vb"};
    MidiRenderPart part = {"Part", 0, voices, 2, NULL, 0, false};
    MidiRenderOptions options;
    memset(&options, 0, sizeof(options));
    options.parts = &part;
    options.part_count = 1;
    options.channel_per_part = true;
    unsigned char *data = NULL;
    size_t size = 0;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    TestSmf smf;
    test_smf_parse(data, size, &smf);
    Ev events[256];
    size_t n = read_events(&smf.tracks[1], events);
    size_t ons = 0, offs = 0;
    for (size_t i = 0; i < n; i++) {
        ons += (events[i].status & 0xF0) == 0x90;
        offs += (events[i].status & 0xF0) == 0x80;
        if ((events[i].status & 0xF0) == 0x80 && offs == 1) {
            assert(events[i].tick == 1440 && events[i].first == 60);
        }
    }
    assert(ons == 2 && offs == 2);
    free(smf.tracks);
    free(data);
    /* without channel_per_part the same overlap on two channels is two notes */
    options.channel_per_part = false;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    test_smf_parse(data, size, &smf);
    n = read_events(&smf.tracks[1], events);
    ons = 0;
    for (size_t i = 0; i < n; i++) {
        ons += (events[i].status & 0xF0) == 0x90;
    }
    assert(ons == 3);
    free(smf.tracks);
    free(data);
    test_notes_free(&notes);
}

static void test_drum_overlap_joined(void) {
    TestNotes notes;
    test_notes_init(&notes);
    test_notes_add(&notes, 0, 1, 1, 4, 36, "da");
    test_notes_add(&notes, 0, 1, 1, 8, 36, "db"); /* the same key struck in two voices at once */
    const char *voices[2] = {"da", "db"};
    MidiRenderPart part = {"Drums", 0, voices, 2, NULL, 0, true};
    MidiRenderOptions options;
    memset(&options, 0, sizeof(options));
    options.parts = &part;
    options.part_count = 1;
    unsigned char *data = NULL;
    size_t size = 0;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    TestSmf smf;
    test_smf_parse(data, size, &smf);
    Counts counts = count_track(&smf.tracks[1], 9);
    assert(counts.note_ons == 1 && counts.note_offs == 1 && counts.off_channels_other == 0);
    free(smf.tracks);
    free(data);
    test_notes_free(&notes);
}

static void test_channel_limit(void) {
    enum { PARTS = 16 };
    TestNotes notes;
    test_notes_init(&notes);
    char voice_names[PARTS][8];
    const char *voice_ptrs[PARTS][1];
    MidiRenderPart parts[PARTS];
    for (int i = 0; i < PARTS; i++) {
        snprintf(voice_names[i], sizeof(voice_names[i]), "v%d", i);
        voice_ptrs[i][0] = voice_names[i];
        test_notes_add(&notes, i, 16, 1, 16, 60, voice_names[i]);
        parts[i] = (MidiRenderPart){NULL, 0, voice_ptrs[i], 1, NULL, 0, false};
    }
    MidiRenderOptions options;
    memset(&options, 0, sizeof(options));
    options.parts = parts;
    options.channel_per_part = true;
    unsigned char *data = NULL;
    size_t size = 0;
    /* 16 pitched parts: more than the 15 channels */
    options.part_count = 16;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_ERR_TOO_MANY_VOICES);
    /* 15 pitched parts and one drum part: the drums take no channel of the 15 */
    parts[15].percussion = true;
    assert(render(&notes, &options, &data, &size) == MIDI_RENDER_OK);
    TestSmf smf;
    test_smf_parse(data, size, &smf);
    assert(smf.track_count == 17); /* the conductor and 16 parts */
    Counts drums = count_track(&smf.tracks[16], 9);
    assert(drums.note_ons == 1 && drums.off_channels_other == 0);
    Counts last = count_track(&smf.tracks[15], 15);
    assert(last.note_ons == 1 && last.off_channels_other == 0 && last.channel_of_program == 15);
    free(smf.tracks);
    free(data);
    test_notes_free(&notes);
}

int main(void) {
    test_pitched_and_drums();
    test_overlap_joined();
    test_drum_overlap_joined();
    test_channel_limit();
    printf("test_midi_renderer_percussion: all tests passed\n");
    return 0;
}
