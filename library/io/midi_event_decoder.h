#ifndef MUSIC_IO_MIDI_EVENT_DECODER_H
#define MUSIC_IO_MIDI_EVENT_DECODER_H

#include <stddef.h>
#include <stdint.h>

#include "io/midi_key_signature.h"
#include "io/smf_reader.h"
#include "model/time/time_signature.h"

/*
 * midi_event_decoder: walks the decoded byte stream of a single MTrk
 * chunk (as produced by smf_reader) and extracts note-on/note-off
 * events only. All other MIDI event types (controller/CC, program
 * change, pitch bend, aftertouch, tempo and other meta-events, sysex)
 * are recognized only enough to skip their bytes correctly -- they are
 * never decoded into MidiNoteEvent and never treated as an error. The
 * one pass midi_event_decoder_scan (below) also keeps the sustain pedal,
 * controller 64, in byte order.
 *
 * Running status (an omitted status byte reusing the previous event's
 * status) is handled, since real-world SMF files rely on it.
 *
 * A note-on with velocity 0 is treated as a note-off, per the MIDI
 * spec.
 *
 * Time signature meta-events (0xFF 0x58), set-tempo meta-events (0xFF 0x51), program changes, sustain pedal
 * events (controller 64), track names and key signatures are read by the one pass midi_event_decoder_scan makes, below.
 */

typedef enum {
    MIDI_NOTE_ON = 0,
    MIDI_NOTE_OFF = 1
} MidiNoteEventKind;

typedef struct {
    MidiNoteEventKind kind;
    uint32_t tick;   /* absolute tick position, accumulated from delta-times */
    uint8_t channel; /* 0-15 */
    uint8_t note;    /* 0-127 */
    uint8_t velocity;
} MidiNoteEvent;

typedef enum {
    MIDI_EVENT_DECODER_OK = 0,
    MIDI_EVENT_DECODER_ERR_NULL_TRACK,
    MIDI_EVENT_DECODER_ERR_TRUNCATED,
    MIDI_EVENT_DECODER_ERR_ALLOC
} MidiEventDecoderResult;

/*
 * Reads a MIDI variable-length quantity from data[*pos..size) (at most 4 bytes) and advances *pos past
 * it. Returns 0 on success, -1 if the bytes run out before a terminating byte (top bit clear) or the
 * quantity is longer than 4 bytes; *pos and *out are then untouched. Internal to the io module.
 */
int midi_event_decoder_read_vlq(const unsigned char *data, size_t size, size_t *pos, uint32_t *out);

/*
 * Time signature meta-events: 0xFF 0x58, length 4, payload nn dd cc bb. nn is the top number and
 * dd the bottom number as a power of two (dd = 3 is an eighth-note bottom, so nn dd = 6 3 is 6/8).
 * cc (MIDI clocks per metronome click) and bb (32nd notes per quarter) are not read except that
 * the event must be 4 bytes long. The result is a TimeSignature, which makes no claim about beats.
 *
 * Collected from every track and merged in time order. Order: by tick, then track index, then byte
 * order within a track. At most one event per tick: an exact duplicate (same tick, same
 * signature) is merged, and if different signatures share a tick the last one in track order (then
 * byte order) wins and the tick is reported in conflict_ticks. The library does not print the
 * warning; the caller decides what to do with conflict_ticks.
 *
 * Malformed events are skipped, as the key signature list skips its malformed events: a length
 * other than 4, nn outside 1..TIME_SIGNATURE_MAX_TOP_NUMBER, or dd above
 * TIME_SIGNATURE_MAX_BOTTOM_UNIT_EXPONENT (a bottom number the TimeSignature type cannot hold).
 * A track whose bytes are structurally malformed fails the scan with TRUNCATED. An SMPTE division
 * never reaches the scan: smf_reader_parse rejects it when the tracks are read. No time signature events is OK with zero events.
 */

typedef struct {
    TimeSignature *time_signature; /* owned */
    uint64_t tick;                 /* absolute tick position */
    size_t track_index;            /* the track of the event that was kept */
} MidiTimeSignatureEvent;

typedef struct {
    MidiTimeSignatureEvent *events; /* owned; NULL when count is 0 */
    size_t count;
    uint64_t *conflict_ticks; /* owned; NULL when conflict_count is 0 */
    size_t conflict_count;
} MidiTimeSignatureEvents;

/* Destroys every event's TimeSignature, and the lists. NULL is a no-op. */
void midi_time_signature_events_destroy(MidiTimeSignatureEvents *events);

/*
 * Set-tempo meta-events: 0xFF 0x51, length 3, one big-endian 24-bit value: microseconds per quarter
 * note (500,000 is 120 quarter notes per minute, MIDI's default when a file sets none). The value
 * is carried as read. Which tempo applies where, the default, and what a tempo means in seconds are
 * TempoMap's concern (time/tempo_map.h); this decoder reads the bytes and their tick positions.
 *
 * Collected from every track and merged in time order, with the same rules as time signatures:
 * order is by tick, then track index, then byte order within a track; at most one event per tick;
 * an exact duplicate (same tick, same tempo) is merged; if different tempos share a tick the last in
 * track order (then byte order) wins and the tick is reported in conflict_ticks, which the library
 * does not print. Tempo changes are never merged across ticks: every distinct tick is its own
 * event, even if the value repeats.
 *
 * Malformed events are skipped: a length other than 3, or a tempo of 0 (no quarter note can last no
 * time). A track whose bytes are structurally malformed fails the scan with TRUNCATED. An SMPTE division
 * never reaches the scan: smf_reader_parse rejects it when the tracks are read. No set-tempo events is OK with zero events.
 */

typedef struct {
    uint32_t microseconds_per_quarter; /* 1..16777215 */
    uint64_t tick;                     /* absolute tick position */
    size_t track_index;                /* the track of the event that was kept */
} MidiTempoEvent;

typedef struct {
    MidiTempoEvent *events; /* owned; NULL when count is 0 */
    size_t count;
    uint64_t *conflict_ticks; /* owned; NULL when conflict_count is 0 */
    size_t conflict_count;
} MidiTempoEvents;

/* Destroys the lists. NULL is a no-op. */
void midi_tempo_events_destroy(MidiTempoEvents *events);

/*
 * One pass over every track (internal to the io module; the importer's complete import is built on
 * it). Each track is walked once and yields, together: its note events (note-on and note-off, a note-on of velocity 0 as a note-off),
 * its program changes (0xC0, with the tick and channel they happen at, in byte order), its sustain pedal events (controller 64,
 * 0xB0 with data byte 1 equal to 64: the tick, channel and value, in byte order), its name (the
 * first 0xFF 0x03 in the track; NULL if none) and the time signature and set-tempo events, merged
 * across tracks with the rules above. When keys is not NULL, every 0xFF 0x59 meta-event is also handed
 * to that collector (midi_key_signature.h), so the key signatures come from the same walk.
 *
 * A structurally malformed track fails with TRUNCATED. On OK, *out owns
 * everything (midi_file_scan_destroy); otherwise *out is untouched. keys is not destroyed here.
 */

typedef struct {
    uint32_t tick;
    uint8_t channel; /* 0-15 */
    uint8_t program; /* 0-127 */
} MidiProgramEvent;

typedef struct {
    uint32_t tick;
    uint8_t channel; /* 0-15 */
    uint8_t value;   /* 0-127: 64 or more is the pedal down, below 64 up */
} MidiSustainEvent;

typedef struct {
    MidiNoteEvent *notes; /* owned; NULL when note_count is 0 */
    size_t note_count;
    MidiProgramEvent *programs; /* owned; NULL when program_count is 0 */
    size_t program_count;
    MidiSustainEvent *sustains; /* owned; NULL when sustain_count is 0 */
    size_t sustain_count;
    char *name; /* owned, NUL-terminated; NULL when the track has no name event */
} MidiTrackScan;

typedef struct {
    MidiTrackScan *tracks; /* owned; track_count entries, NULL when track_count is 0 */
    size_t track_count;
    MidiTimeSignatureEvents time_signatures;
    MidiTempoEvents tempos;
} MidiFileScan;

MidiEventDecoderResult midi_event_decoder_scan(const SmfTrack *tracks, size_t track_count,
                                                MidiKeySignatureCollector *keys, MidiFileScan *out);

/* Destroys everything the scan owns. NULL is a no-op; leaves *scan zeroed. */
void midi_file_scan_destroy(MidiFileScan *scan);

#endif
