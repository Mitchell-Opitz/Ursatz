#ifndef URSATZ_COMPOSER_COMPOSER_API_H
#define URSATZ_COMPOSER_COMPOSER_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <common/job.h>
#include <common/status.h>

/*
 * The Composer API (R-219, R-267): everything an application asks of the Composer, as in-process C calls that take a
 * JSON text request and fill a ComposerResponse. No Composer type, no cJSON type and no file path (except style models
 * and corpus directories) crosses it. See docs/api.md.
 *
 * Versioning: a request may carry "api_version": <major>; a different major is refused. The major version changes on any
 * removed or changed member or entry; the minor version on an addition (an entry, a request member, a response member).
 * 1.0 is the first stable API; 1.1 adds the theme form, style weight and seed vocabularies; 1.13 adds composer_api_forms and
 * the vocabulary members that drop the Pieces view's theme slot rules; 1.14 lets the piece entries compose, regenerate and
 * vary a piece of any built-in form (piece request schema version 2) and answer with the form's versions by name.
 * 1.15 adds the B3 text values (triplets) and the L2 motif settings (rhythm, endings, long non-chord tones).
 * 1.16 adds the section hearing, pedal and changes of piece rows and the forms entry's pedal.
 * 1.17 adds the L3 settings to the preferences document: syncopation, skips, a given chord plan and the continuation
 * settings, with their limits in the vocabulary.
 * 1.20 adds the performed piece (written-out repeats, parts), its rows' part, repeat_of, upbeat and connective, and the
 * forms entry's meters, tempo, repeats, parts and lead-in members.
 * 1.21 adds the planned key of each section's row, and the forms entry's modulates and a part's bars.
 * 1.22 adds each section's figure and skeleton to the rows, and a section's figure and mode to the forms entry.
 * 1.23 adds each section's function to the rows, independent and lyric to the forms entry, piece_functions to the vocabulary and a
 * section's function to the game loop request.
 * 1.24 adds each section's setting and the tonic major mode to the forms entry, the setting to the rows' changes, and the embellish and
 * setting variations.
 * 1.25 adds the home mode and the elaboration role to the forms entry, and the mode of a copy across modes to the rows' changes.
 * 2.0 names materials: the replies hold "material" (a K1 id) where they held "mode", the vocabulary holds "materials" and
 * "piece_materials" and the pitch class names by material, and a request names "api_version" 2.
 * 2.1 changes the layout of the MIDI and MusicXML files (R-599: every plan is one movement whose lines are all in one piano part: one
 * MIDI track named "Piano" with a channel per line, one MusicXML part of two staves; the notes are the same) and the replies' plans are
 * plan format 4 (every note has an id, R-601).
 * 3.0 seeds from passages given inline (R-619): grow and plan take "corpus_passages" (found by the Analyzer, ranked best first) where they took
 * "corpus" and "like", which are refused, and a "like_progression" given carries its own "corpus_passages". The reply's "versions" has no
 * "analyzer_version" from B8 of P61 on.
 * 3.1 writes plan format 6 (R-626): the versions response gives "plan_format_version" 6 and gains "composition_key", the key of the code that
 * composes. The plan object an API gives or takes is a plan of the current format (the formats before it are read).
 * 3.2 adds the output "layers" (R-634): a request that asks for it also gets "realization" and "reading" in its response document.
 * 4.0 answers with the common status set (R-639): UrsatzStatus, UrsatzError and UrsatzJob (<common/status.h>, <common/job.h>) replace the
 * Composer's own, and the versions response gives "producer_key" in place of "ursatz_commit".
 * 4.3 adds waive and reverse to the melody group of the preferences, and preference_keys and rules to the vocabulary (R-672),
 * the candidates group of the preferences and the random motive's avoid (R-673).
 * 4.4 adds write_in_c to the MIDI motive, and meter beat units and defaults to the vocabulary (R-693).
 * 4.5 adds the functions group of the development preferences (R-710 to R-712) and the theme response's contrasts (R-710).
 * 4.6 adds the critique entry and the critic group of the preferences (R-721, R-722).
 * 4.7 accepts the church modes as the material of a key (R-725): a request names "dorian", "lydian", "mixolydian", "phrygian" or "locrian".
 * 4.8 adds the theme request's blueprint (R-743): the theme given bar by bar, its chords (R-744), melody, rhythms or rhythm jobs, anchors,
 * events, bass and inner voices, its climax and accompaniment.
 * 4.9 adds blueprints from a motif (R-751, R-752): the preferences' blueprint group.
 * 4.10 adds the harmony lab (R-761 to R-766): given chords on beats and half beats, up to four a bar, chords named with a mode, IV:dorian, the palette entry.
 * 4.11 adds the blueprint generator's fragment job, bar sources, color chords and K8 harmony choices (R-782 to R-785, P69d): the preferences'
 * blueprint jobs gain `fragment`, the theme response's blueprint_sources.
 * 4.12 (P73, R-789, R-792): the random motive's avoid takes up to 256 motives; a theme request's later attempts draw their seeds from the request's seed
 * (a theme names the seed it composed at); accompaniment pattern steps by chord role.
 * 4.13 (P71, R-795 to R-797): a game loop section's `connect` (a connecting phrase: its move and smoothness) and its row's `connect`; the vocabulary's
 * `connect_moves`, `connect_smoothness` and each tonal relation's `moves`.
 * 4.14 (P72, R-808): composer_api_combine, a join of 2 to 4 motives' segments; the theme request's transform and the validate kind preset (R-809).
 * 4.15 (P74, R-819 to R-823): the arrangement (theme, piece and export requests; export's part, parts and realization); the theme request's lines.
 * 4.16 (P75, R-833, R-834): the keyboard member (theme, piece and export requests) and the playability response member; K11 patterns and section accompaniments in piece requests.
 * 4.17 (P76, R-840): the piece request's lines and the piece response's lines report.
 */

#define COMPOSER_API_VERSION_MAJOR 4
#define COMPOSER_API_VERSION_MINOR 17

/* "<major>.<minor>". */
const char *composer_api_version(void);

/*
 * Every output. An entry zeroes it first; on failure only error is set. The caller frees it with
 * composer_response_destroy. Unused members stay NULL (or 0).
 */
typedef struct {
    char *json;
    char *plan_json;
    uint8_t *midi;
    size_t midi_size;
    char *musicxml;
    UrsatzError error;
} ComposerResponse;

/*
 * The knowledge snapshot (theory/knowledge/knowledge_snapshot.h): opaque to a consumer of this header, which builds one with the
 * library's knowledge_snapshot_build and keeps it alive as long as the calls that take it.
 */
typedef struct KnowledgeSnapshot KnowledgeSnapshot;

/*
 * What the Composer knows: the knowledge snapshot every composing and reading entry takes first. The snapshot
 * holds the pitch materials, relations and chord types the Composer reads; the caller builds it once and keeps it alive
 * for the calls (a snapshot is read-only, so calls on several threads may share one). A NULL context, or one with a NULL
 * knowledge, is URSATZ_ERR_REQUEST with the message "a knowledge snapshot is required". composer_api_version,
 * composer_api_versions, composer_api_variant_operations and composer_api_forms take none.
 */
typedef struct {
    const KnowledgeSnapshot *knowledge;
} ComposerContext;

/* Frees and zeroes the response. Safe on a zeroed response and when called twice. */
void composer_response_destroy(ComposerResponse *response);

/* json: {"composer_version", "api_version", "producer_key", "composition_key", "plan_format_version"} */
UrsatzStatus composer_api_versions(ComposerResponse *out);

/*
 * Renders a plan once and exports it. Request: {"plan": <plan object>, "midi": bool, "musicxml": bool, "tempo": <quarter
 * notes per minute, 20 to 400, a whole number or a string like "195/2", or null>, "plain_midi": bool, "plan_file": bool}; each flag defaults
 * to false; "plan_file" fills plan_json with the plan as the library writes plan files. "loop": {"start": "2/1", "end": "14/1"} (times in whole notes from the start of the plan) puts the loopStart and
 * loopEnd markers into the MIDI file. midi/midi_size and musicxml are filled for the formats asked for. json: {"skipped":
 * [{"span", "lane", "reason"}]}, the lane spans the render left out.
 */
UrsatzStatus composer_api_export(const ComposerContext *context, const char *request_json,
                                   const UrsatzJob *job, ComposerResponse *out);

/*
 * Analyzes a motive: its intervals, contour, rhythm, range, scale degrees, implied harmony, base harmony and tones.
 * Request: {"input": {"format": "auto"|"notes"|"degrees"|"json"|"musicxml"|"rhythm"|"contour", "form": "full"|
 * "rhythm"|"contour", "text": "<the motive, as text>"}, "meter": "4/4", "key": "D minor", "pickup": 1 or "1/2" (beats
 * of the motive's meter), "harmony": "I V6@2" (the motive's own chords; "" clears them), "features": ["a:0-2", ...],
 * "role": "melodic"|"accompaniment", "tones": ["3=passing", ...] (note, 1-based, and a role)}. Only "input" with its
 * "text" is required; "format" defaults to auto, "form" to full. MusicXML arrives as text; MIDI as bytes through
 * composer_api_motive_from_midi. json: the analysis document the "motive" command prints with --json.
 */
UrsatzStatus composer_api_motive(const ComposerContext *context, const char *request_json,
                                   const UrsatzJob *job, ComposerResponse *out);

/*
 * As composer_api_motive for a motive that arrives as the bytes of a Standard MIDI File (type 0 or 1), read in memory.
 * The request has the same members without "input"; a file that declares a meter or a key conflicts with the request's
 * the way it does for the command line. A buffer that is not a MIDI file, or holds more than one voice, is
 * URSATZ_ERR_UNSATISFIABLE.
 */
UrsatzStatus composer_api_motive_from_midi(const ComposerContext *context, const uint8_t *bytes, size_t size,
                                             const char *request_json, const UrsatzJob *job, ComposerResponse *out);

/*
 * As composer_api_motive, and renders the motive: the request adds "render_key" ("G minor": hear the motive in this key,
 * the same degrees; default its own), "tempo" (quarter notes per minute, 20 to 400, a whole number or a string like
 * "195/2"), "musicxml": true and "midi": true. musicxml and midi/midi_size are filled for the files asked for (a pickup
 * is an implicit first measure). json: the analysis document with the top-level "rendered" object
 * {"key", "notes": [{"midi_pitch", "offset", "duration"}]}, always present. A key the motive cannot be moved to, or a file
 * that cannot be made, is URSATZ_ERR_UNSATISFIABLE with path /render_key, /midi or /musicxml.
 */
UrsatzStatus composer_api_motive_render(const ComposerContext *context, const char *request_json,
                                          const UrsatzJob *job, ComposerResponse *out);

/*
 * The variant operations of the registry: name, label, category, citation, parameters and the forms each applies to. json:
 * what `variants --list-ops --json` prints.
 */
UrsatzStatus composer_api_variant_operations(ComposerResponse *out);

/*
 * Variants of a motive: each applies a chain of up to 4 registry operations, and a parameter the chain leaves open is
 * drawn from the seed. Request: the motive request of composer_api_motive (input, meter, key, pickup, harmony, features,
 * role) plus "basic" (a motive request with its own input, pickup and harmony, read in the source's meter, key, form and
 * role: the basic motive remoteness is measured from; the source when absent), "functions" (up to 4 of "beginning",
 * "continuation", "contrast", "cadential": keep the variants that suit any), "distance" ("close", "medium" or "far"),
 * "chain" ({"steps": [{"op", "params"}]}: the same chain for every variant), "each_op" (one variant for every operation
 * that applies to the motive's form; not with chain, count, distance or functions), "count" (1 to 16, default 6) and
 * "seed" (0 to 4294967231; default from the clock; variant i uses seed + i). Progress is reported once for each variant
 * tried, stage "variants", and a cancel is honored there. json: {"seed", "source", "variants": [...]}, with "skipped" for
 * each_op and "notices" (strings) when a draw was skipped or fewer variants than asked for were found. "detail": true adds
 * to each variant "remoteness_fraction": [numerator, denominator] and "leaves_harmony".
 */
UrsatzStatus composer_api_variants(const ComposerContext *context, const char *request_json,
                                     const UrsatzJob *job, ComposerResponse *out);

/*
 * Names the chain of registry operations that turns a source motive into a target. Request: {"source": <motive request:
 * input, harmony, features>, "target": <the same>, "meter", "key", "pickup" (the source's), "target_pickup", "role", "basic"
 * (as for variants), "depth" (1 to 4, default 4)}; both motives are read in the meter, key and role of the request, and
 * the form of the source's input. json: {"found", "chain", "distance", "remoteness", "kept", "changed", "derivation"};
 * "detail": true adds "distance_fraction" and "remoteness_fraction", each [numerator, denominator].
 */
UrsatzStatus composer_api_recognize(const ComposerContext *context, const char *request_json,
                                      const UrsatzJob *job, ComposerResponse *out);

/*
 * A join of 2 to 4 motives' segments into one motive (R-808; docs/combine.md). Request: {"meter" (required), "key"
 * (default "C major"), "parts": 2 to 4 of {<a motive request: input, harmony, features, pickup>, "segment" (a label of the
 * part's segments, {"first", "last"} 0-based note indices, or null for the whole motive), "transpose" (steps of the key's
 * scale, -7 to 7, default 0)}, "detail"}; every part is read in the request's meter and key (a part's own is refused).
 * json: {"motive": <the motive entry's document of the joined motive>, "parts": [{"segment", "first", "last", "transpose",
 * "start" (beats of the meter), "notes"}], "derivation"}.
 */
UrsatzStatus composer_api_combine(const ComposerContext *context, const char *request_json, const UrsatzJob *job,
                                    ComposerResponse *out);

/*
 * Random motives that keep the hard melodic rules of standard counterpoint; their length, pickup, number of notes, rhythm
 * and range are drawn from defaults in the Composer. Request: {"material": "major"|"minor"|"random" (a material id, name, key word or alias; the old "mode" is read too, not both), "meter": "4/4", "key": "D minor"
 * (its mode must be "mode"; default C major or A minor), "form": "full"|"rhythm"|"contour", "role": "melodic"|
 * "accompaniment", "style": <a style model file path>, "style_without": [<style categories read without>, at most 8;
 * needs "style"], "count": 1 to 16 (default 1), "seed": 0 to 4294967295 (default from the clock), "preferences": <the
 * settings document, docs/preferences.md: its motif group steers the segments strategy; a bad member is refused with its
 * path under /preferences>}. "mode" and "meter" are
 * required; either may be "random", drawn from the seed by the rule the GUI used (R-269): with m = ((seed + 1) * 2654435761)
 * mod 2^32, the mode is major when (m >> 8) is even and minor when it is odd, and the meter is "4/4", "3/4", "2/4" or
 * "6/8" by (m >> 16) mod 4. The same request and seed give the same motives. json: {"seed", "motives": [<the motive entry's document>]},
 * and "drawn": {"mode", "meter"} (only the members that were drawn) when something was, and "preferences" (the full document
 * the settings made) when the request had the member.
 * A style that cannot be read is URSATZ_ERR_UNSATISFIABLE with path /style.
 */
UrsatzStatus composer_api_random_motive(const ComposerContext *context, const char *request_json,
                                          const UrsatzJob *job, ComposerResponse *out);

/*
 * Grows a theme from the theme request (docs/theme-request.md, schema "ursatz-theme-request" version 2) with its motives
 * inline ("degrees" text; a motive with a "path" or "file" is refused with its path) and the options the command takes:
 * "seed", "suggest" (1 to 16 themes), "check", "style" (a style model path), "blend", "blend_weight", "blend_weights",
 * "tempo", "plain_midi", "preferences" (the settings document, docs/preferences.md: the melody group and the development
 * group's fidelity minimums apply, the motif group shapes the rhythms and new material a theme draws, not the motives,
 * which come from the request), and what to make besides the document: "midi", "musicxml" (the first theme's files), "plans"
 * (each theme's plan in the document), "explain" ("text" or "json": each theme's explanation in the document).
 * json: what `theme --format json` prints (without the files it wrote), and "preferences" (the full document the settings
 * made) when the request had the member. plan_json: the first theme's plan. midi and
 * musicxml: the first theme's files, when asked. Progress per compose stage and per seed tried ("grow"); a cancel is
 * URSATZ_ERR_CANCELLED with no partial plan.
 */
UrsatzStatus composer_api_theme(const ComposerContext *context, const char *request_json,
                                  const UrsatzJob *job, ComposerResponse *out);

/*
 * Judges candidates with the critic (R-721, docs/critic.md). The request is {"schema": "ursatz-critique-request", "schema_version": 1,
 * "candidates": [...], "preferences": {...}}: 1 to 16 candidates, each {"plan": <plan document>} or {"motive": <motive document>},
 * and the optional preferences, of which the critic group counts. Every candidate is judged with the lines of all of them as the set
 * (one_rhythm compares them), and a plan with a node named "theme" is also observed against the Composer's hearing of it. The response
 * {"schema": "ursatz-critique", "schema_version": 1, "candidates": [{"index", "score", "evaluators", "observations"}]} has the
 * score and the penalty of each evaluator as {"numerator", "denominator"} and, for each observation, its rule, whether it is scored,
 * its bar and beat (null with no place) and its message. A candidate that is neither, an unreadable plan or motive and more than 16
 * are refused with a path under /candidates/<i>. job may be NULL.
 */
UrsatzStatus composer_api_critique(const ComposerContext *context, const char *request_json, const UrsatzJob *job, ComposerResponse *out);

/*
 * Composes a piece (docs/piece-request.md): the loop version and the ending version built from it, or the loop plan of an
 * earlier piece with one section written again; a piece of another form (schema_version 2, "form": a built-in name, "bars",
 * "count", "modulate" and no "sections") has the one version "piece", and "regenerate"."section" names a section of its plan
 * by name ("A", "variation 2"). Request: {"request": <the piece request: schema "ursatz-piece-request"
 * version 1 (the game loop) or 2, a theme fill carrying "plan": <plan object> and, for the display, "source": <a name> instead of a path>,
 * "from": <the loop plan object of an earlier piece, or absent>, "regenerate": {"section": <section id>|null, "lanes":
 * ["harmony"|"bass"|"melody"|"inner", ...] (none or "all": the whole section)} (null section: only the ending version is
 * built again; needs "from"), "seed" (0 to 4294967295; default from the clock), "check", "style" (a style model path that
 * replaces the request's), "midi", "musicxml" (the loop version's files), "ending_musicxml" (the ending version's MusicXML as
 * "ending_musicxml" in the document, refused for a form with no ending version; the ending version's MIDI file is composer_api_export of
 * "plans"."ending"), "musicxml_versions" (the MusicXML of every version after the first as "musicxml_versions": {<name>:
 * <MusicXML>} in the document), "plain_midi", "explain" ("text" or "json": the explanation of every version in the
 * document)}. json: what `piece --format json` prints (without the files it wrote), with
 * "plans": {<version>: <plan object>} ("loop" and "ending", or "piece"), the "plan" of each version null, and "explanation" when asked; a
 * section a regenerate left as it was has "in_scope": false. plan_json: the loop plan. midi and musicxml: the loop version's
 * files, when asked (the MIDI file has the loopStart and loopEnd markers). Progress per seed ("seed") and per compose stage; a
 * cancel is URSATZ_ERR_CANCELLED with no partial plan. A theme fill with a path in "plan" is refused with its path.
 */
UrsatzStatus composer_api_piece(const ComposerContext *context, const char *request_json,
                                  const UrsatzJob *job, ComposerResponse *out);

/*
 * Variations of one section of a loop plan: the section is written again from one seed after another (as a regenerate does,
 * the seam and the loop's end included) and a version is kept when it sounds different from the plan and from the ones kept
 * before. Request: {"request": <the piece request, as for composer_api_piece>, "from": <the loop plan object>, "variations":
 * {"section": <section id>, "lanes": [...] (as "regenerate" of composer_api_piece), "count": 1 to 8}, "seed", "check",
 * "plain_midi", "style", "musicxml" (each variation's MusicXML as "musicxml" in its entry; its MIDI file is
 * composer_api_export of its plan with its "loop_markers" as "loop")}. json: {"schema": "ursatz-piece-variations", "section", "lane", "brief", "variations": [{"index",
 * "seed", "loop": <the version, its "plan" the plan object>, "loop_markers": {"start", "end"}}], "kept", "requested",
 * "seeds_tried"}; the version of a form with sizes is "piece" and has no "loop_markers";
 * "loop_markers" is the region a MIDI file of the loop version marks with loopStart and loopEnd (composer_api_export's
 * "loop"). Progress once per seed tried, stage "variations" and the compose stages; a cancel is URSATZ_ERR_CANCELLED.
 * URSATZ_ERR_UNSATISFIABLE when no version differs from the plan.
 */
UrsatzStatus composer_api_piece_variations(const ComposerContext *context, const char *request_json,
                                             const UrsatzJob *job, ComposerResponse *out);

/*
 * Plans a whole short piece from a form template (cli/docs/cli-plan.md); nothing is composed. Request: {"form": a form name
 * (absent with "given": the ternary form of 24 bars, the material in section B), "key": "D" or "D minor", "material":
 * "major"|"minor" (or the old "mode"; not with a mode in "key"), "meter": "4/4", "bars", "count", "modulate", "motive": {"input": {"format",
 * "text"}, "source": <a name to show>} (a motive request, read in the meter and key), "corpus": <a corpus directory> with
 * "like": <a passage file> or a "like_progression" given, "accompaniment", "texture", "seed" (0 to 4294967295; default
 * from the clock), "style" (a style model path), "style_weight", "style_without", "blend", "blend_weight", "blend_weights",
 * "given": [{"kind": "melody"|"bass" with "motive" as above, or "progression" with "numerals", or "like_progression" with
 * "numerals", "at": "B:3" (the section's letter and the bar), "cells", "source": <a name to show>}]}. json: what `plan
 * --format json` prints, without "file"; plan_json: the plan. "notices" lists stale corpus documents.
 */
UrsatzStatus composer_api_plan(const ComposerContext *context, const char *request_json,
                                 const UrsatzJob *job, ComposerResponse *out);

/*
 * Realizes a plan (cli/docs/cli-fill.md). Request: {"plan": <plan object>, "seed", "check", "candidates" (1 to 32), "style",
 * "style_weight", "style_without", "blend", "blend_weight", "blend_weights" (as for composer_api_plan; they replace the
 * plan's own), "midi", "musicxml", "plain_midi", "tempo", "record": true (the text of the stage records in "record" of the
 * document), "explain" ("text" or "json": "explanation")}. json: what `fill --format json` prints, without "files".
 * plan_json, midi and musicxml are filled. When no seed completes the plan the status is URSATZ_ERR_UNSATISFIABLE and
 * json is {"stuck": {"first", "last", "stage", "key_rejected", "open": [{"what", "reason"}], "more"}}. Progress per seed
 * ("seed") and per compose stage; a cancel is URSATZ_ERR_CANCELLED.
 */
UrsatzStatus composer_api_fill(const ComposerContext *context, const char *request_json,
                                 const UrsatzJob *job, ComposerResponse *out);

/*
 * Locks a node of a plan, or one lane of it, as Given (cli/docs/cli-fill.md). Request: {"plan", "node" (an id) or "section" (a
 * letter), "lane"}. json: {"locked": {"nodes", "spans"}, "what": "section B"}; plan_json: the plan.
 */
UrsatzStatus composer_api_lock(const ComposerContext *context, const char *request_json,
                                 const UrsatzJob *job, ComposerResponse *out);

/*
 * Writes one node of a plan again (cli/docs/cli-regenerate.md). Request: {"plan", "node" or "section", "lane", "seed",
 * "midi", "musicxml", "plain_midi", "tempo", "record", "explain"}. json: what `regenerate --format json` prints, without
 * "files": as fill's, with "reopened": {"sections", "spans"}. plan_json, midi and musicxml are filled. A refused target is
 * URSATZ_ERR_UNSATISFIABLE.
 */
UrsatzStatus composer_api_regenerate(const ComposerContext *context, const char *request_json,
                                       const UrsatzJob *job, ComposerResponse *out);

/*
 * Several distinct versions of one node of a plan (cli/docs/cli-variations.md). Request: {"plan", "node" or "section", "lane",
 * "count" (1 to 16), "seed", "musicxml", "plain_midi", "tempo"}. json: {"variations": [{"index", "seed", "plan": <the plan
 * object>, "musicxml" (when asked), "sections": [...]}], "kept", "requested", "seeds_tried"}; the MIDI file of a
 * variation is composer_api_export of its plan. URSATZ_ERR_UNSATISFIABLE when none differs from the plan.
 */
UrsatzStatus composer_api_variations(const ComposerContext *context, const char *request_json,
                                       const UrsatzJob *job, ComposerResponse *out);

/*
 * As composer_api_variations for the harmony of a section whose melody is given (cli/docs/cli-variations.md, harmonize).
 * Request: {"plan", "section", "count", "seed", "musicxml", "plain_midi", "tempo"}.
 */
UrsatzStatus composer_api_harmonize(const ComposerContext *context, const char *request_json,
                                      const UrsatzJob *job, ComposerResponse *out);

/*
 * Writes a chord progression for one phrase, with a bass line, ending in the cadence asked for (cli/docs/cli-progression.md).
 * Request: {"key": "D minor", "meter": "4/4" (2/4, 3/4, 4/4 or 6/8), "bars": 1 to 64, "cadence": "PAC"|"IAC"|"HC"|"DC"|"PC"
 * (all four required), "seed" (0 to 4294967295; default from the clock; if no bass line suits the progression the next
 * seeds are tried, up to 16, and the one that worked is the "seed" of the document), "embellish" ("none", "low", "medium"
 * or "high"), "bass" (default true; false writes only the chords), "schema" and "sequence" (names: the start of the phrase
 * on a galant schema, a continuation on a harmonic sequence), "suggest" (1 to 8: that many alternatives instead of one),
 * "plans" (each progression's plan object in the document), "midi", "musicxml" (the first progression's files, which need
 * the bass), "tempo", "plain_midi"}. {"list_schemas": true} alone lists the names: {"schemas": [{"name", "function",
 * "modes": ["major", "minor"]}], "sequences": [name]}. json: {"key", "meter", "bars", "cadence", "seed", "heard",
 * "chords": [{"bar", "beat", "chord", "function", "bass"}]} (with "suggest": "alternatives": [{"heard", "chords"}] in
 * place of the last two; each entry adds "plan" with "plans" and "musicxml" with "musicxml"), and "notices" (strings) when
 * fewer alternatives than asked for were found. plan_json, midi and musicxml: the first progression's. Progress per seed
 * tried ("progression") and per fill stage; a cancel is URSATZ_ERR_CANCELLED. No seed that works is
 * URSATZ_ERR_UNSATISFIABLE, as is a schema that cannot be written in the key or a phrase too short for the cadence.
 */
UrsatzStatus composer_api_progression(const ComposerContext *context, const char *request_json,
                                        const UrsatzJob *job, ComposerResponse *out);

/*
 * The chords of a key's material and of a second material on the same tonic (R-765, composer/docs/harmony-lab.md). Request: {"key": "C
 * minor", "with": "dorian"} ("with" optional: a mode the Composer writes keys in other than the key's own). json: {"key", "materials":
 * [{"material" (K1 id), "word", "chords": [{"degree" (of the material), "numeral" (against the major scale of the tonic: i, bIII, vio),
 * "name" ("Cm", "Eb", "Adim"), "quality", "text" (the chord text the Composer reads for it, absent for a chord none of its texts reads),
 * "shared" (the other material holds it), "color" (it holds a tone the other lacks)}]}], "shared": [numerals of the key's material that
 * both hold], "color": [{"material", "numerals"}]} ("shared" and "color" are empty without "with").
 */
UrsatzStatus composer_api_palette(const ComposerContext *context, const char *request_json, ComposerResponse *out);

/*
 * Writes a counter-melody against a line in the first, second, third or fourth species of strict counterpoint
 * (cli/docs/cli-counterpoint.md). Request: the motive request of composer_api_motive for the line ("input": {"format", "form",
 * "text"}, "pickup", "harmony"...; any length) with "species" (1 to 4), "key" (a tonic alone with "material" or the old "mode": "major"|"minor"),
 * "meter" (all three required), "position" ("below": the line is the melody, the default; "above": the line is the bass),
 * "seed" (0 to 4294967295; default from the clock), "suggest" (1 to 16 different counter-melodies), "plans", "midi",
 * "musicxml" (the first counter-melody's files), "tempo", "plain_midi". json: {"species", "position", "key", "meter",
 * "results": [{"seed", "line": [{"midi_pitch", "offset": {"num", "den"}, "duration": {"num", "den"}}], "counter_melody":
 * [...], "groups": [{"name", "hard_held", "soft_held"}]}]} (each result adds "plan" with "plans" and "musicxml" with
 * "musicxml"), and "notices" when fewer than "suggest" were found. A line the species cannot be written against, or no
 * counter-melody that holds the rules from the seeds tried (16 for each one asked for), is URSATZ_ERR_UNSATISFIABLE.
 * Progress per seed ("counterpoint"); a cancel is URSATZ_ERR_CANCELLED.
 */
UrsatzStatus composer_api_counterpoint(const ComposerContext *context, const char *request_json,
                                         const UrsatzJob *job, ComposerResponse *out);

/*
 * Makes motives related to a motive, best first (cli/docs/cli-develop.md). Request: the motive request of composer_api_motive
 * ("input", "meter", "key", ...) with "op" (required: "restate", "invert", "retrograde", "interval", "fragment",
 * "liquidate", "augment" or "diminish"), "seed" (0 to 4294967295, default 0), "suggest" (1 to 16, default 5) and the members
 * the operation takes, each as the option of the command: "by", "degree", "tonal" (restate), "axis", "tonal" (invert),
 * "interval", "amount", "keep_contour" (interval), "position", "length", "min" (fragment), "drop", "keep_rhythm", "min"
 * (liquidate), "ratio" (augment, diminish); a member the operation does not take is refused. "midi", "musicxml", "tempo",
 * "plain_midi": the files of the source and the best candidate (midi, musicxml, plan_json). json: {"source": <note list>,
 * "operation", "seed", "candidates": [{"index", "label", "score_numerator", "score_denominator", "text"}]}. Nothing that
 * can be developed as asked is URSATZ_ERR_UNSATISFIABLE. Progress once ("develop"); a cancel is URSATZ_ERR_CANCELLED.
 */
UrsatzStatus composer_api_develop(const ComposerContext *context, const char *request_json,
                                    const UrsatzJob *job, ComposerResponse *out);

/*
 * Grows a theme from a motive (cli/docs/cli-grow.md): its structure, a harmony, a bass line and a melody, ending in the cadence
 * asked for. Request: the motive request of composer_api_motive ("input", "harmony", "features", "role"; or, instead of
 * "input", "corpus": a corpus directory with "like": a passage file, whose first bar of a similar passage becomes the motive,
 * which the document reports as "source") and the brief of the command: "into" ("sentence", "period" or "hybrid"), "hybrid"
 * ("<beginning>+<ending>"), "key", "material" or the old "mode" ("major", "minor" or "style"), "meter", "bars" (4 or 8), "cadence", "first_cadence",
 * "accompaniment", "accompaniment_motive" (a motive request of its own, read in the meter, role accompaniment), "texture",
 * "voicing" (true), "check", "style", "style_weight", "style_without" (up to 8 categories), "blend", "blend_weight",
 * "blend_weights", "seed" (0 to 4294967295; default from the clock; if a seed gets stuck the next, up to 16, are tried),
 * "suggest" (1 to 16 different themes), "tempo", and what to make besides the document: "midi", "musicxml" (the first theme's
 * files, and each theme's MusicXML as "musicxml" in its entry), "plans" (each theme's plan in the document), "explain"
 * ("text" or "json": each theme's explanation as "explanation"), "plain_midi". "into", "key" and "meter" are required.
 * json: what `grow --format json` prints (without the files it wrote), and "notices" (strings) when a corpus document is
 * stale or fewer themes than asked for were found. plan_json, midi and musicxml: the first theme's. Progress per compose stage
 * and per seed tried ("grow"); a cancel is URSATZ_ERR_CANCELLED with no partial plan.
 */
UrsatzStatus composer_api_grow(const ComposerContext *context, const char *request_json,
                                 const UrsatzJob *job, ComposerResponse *out);

/*
 * The words an application offers and the requests accept, in the order an application shows them (R-270: the Composer's
 * lists win). json: {"meters": [{"value", "label", "beats", "chord_onset_step", "second_chord_beat" (only for a meter whose
 * bar takes a second chord)}], "modes", "piece_modes" (modes and "style"), "keys" (the 24 keys spelled by the Composer),
 * "pitch_class_names": [{"value": 0 to 11, "major", "minor"}], "cadences" and "theme_cadences", "pickups" ({"<meter>":
 * ["0", "1/2", ...]} in beats), "motive_forms", "roles", "functions", "distances", "theme_slots", "theme_ideas" (each with
 * its "slot"), "theme_motive_categories", "theme_pools", "accompaniment_patterns", "piece_parts", "piece_intos",
 * "fill_kinds", "tone_labels" (each with an "abbreviation"), "variant_operations" (what composer_api_variant_operations
 * gives), "preferences" (the default settings document, docs/preferences.md), "limits" (with "preferences": the limits of
 * the settings as numbers)}. Every list but those noted is [{"value", "label"}]; a request accepts every value.
 */
UrsatzStatus composer_api_vocabulary(const ComposerContext *context, ComposerResponse *out);

/*
 * The built-in forms, in registry order (R-428; quick, no job, never cancelled). json: {"forms": [{"name", "label",
 * "closing", "sections" ("sizes": the sizes list the sections; "request": the piece request gives them), "versions" ([{"value",
 * "label", "loop", "after" (only on "ending")}]), "settings" ({"modulate", "accompaniment" ("required" or "optional"),
 * "voicing", "section_fills"}), "regions" (names), "sizes" ([{"bars", "count", "default", "sections": [{"name", "letter",
 * "role" {"value", "label"}, "bars" and "beats" (one of them null), "beginning" and "ending" {"value", "label"}, "cadence"
 * {"value", "label", "core"}, "closed", "keys" {"start", "end"}, "motive", "returns", "variation" (each null for none),
 * "layers" ("all" or lane names), "slots": [{"slot", "ideas": [names]}]}]}]), "roles" ([{"value", "label", "required"}]),
 * "loop_roles" (names), "cadences" ({"default", "last": [{"roles", "cadence"}]}) and "default_ending" ({"id", "letter",
 * "role", "bars", "cadence"}); the last four are [], [], null and null for a form whose sizes list the sections}]}.
 * URSATZ_ERR_INTERNAL if a built-in form does not parse.
 */
UrsatzStatus composer_api_forms(ComposerResponse *out);

/*
 * Reads a request as its entry does and composes nothing. kind: "motive" (the request of composer_api_motive), "theme" (of
 * composer_api_theme), "piece" (the piece request object, docs/piece-request.md, not the wrapper of composer_api_piece; one of a form with sizes
 * gets the "bars" and "count" of the size it chose and no section defaults) or
 * "random_motive" (of composer_api_random_motive). json: {"request": <the request with the Composer's defaults filled>}: a
 * motive with "stored": true is refused unless its key is C major or C minor (path /params/body, R-179); a
 * motive gets its "meter", "role", "input" "format" and "form" when it has none and its "harmony" as [{"numeral", "onset"}]
 * (the onset in beats of the meter, as "3/2"); a piece gets the "cadence" of every section that has none and the default
 * ending section; a random motive gets its "seed" and the "mode" and "meter" a "random" drew; a theme comes back as it is
 * after its plan is built without seeding: a theme request is refused as Compose would refuse it before seeding, with the
 * path of the field (URSATZ_ERR_UNSATISFIABLE), one refusal at a time.
 * A request that an entry would refuse is refused the same way, with its message and path. An unknown kind is
 * URSATZ_ERR_REQUEST with path /kind.
 */
UrsatzStatus composer_api_validate(const ComposerContext *context, const char *kind, const char *request_json,
                                     ComposerResponse *out);

#endif
