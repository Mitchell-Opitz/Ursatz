#ifndef URSATZ_COMPOSER_RENDER_MOVEMENT_BUILD_H
#define URSATZ_COMPOSER_RENDER_MOVEMENT_BUILD_H

#include <stdbool.h>
#include <stddef.h>

#include <realization/movement.h>
#include <realization/realization.h>
#include <realization/work.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/render.h>

/*
 * Private: not installed, not part of the API.
 *
 * A rendered plan as a work for the export (R-599, R-601): the work `w1` (no title, no composer) whose ensemble is the K12 entry
 * `omt.instrument.solo-piano`, with one movement `m1` titled for the form ("piece" when it has no name). The movement holds the plan's
 * meter map (a copy), the tempo of the export options as its tempo map, the key signatures of the render, the markers (each section's
 * label when `section_markers`, then `loopStart` and `loopEnd` when `loop_markers`), and one line per rendered part, in part order:
 * `melody`, `bass` and `inner-<voice>`, with the roles melody, bass and accompaniment, named as the export names its parts. A line's
 * notes are the render's events, in order: id `n<plan note id>`, onset, duration, MIDI number, the spelling of the event, and where the
 * plan names a source, a derivation (`n<source>` with the operation copy, motive or return; a source may be a plan note that is not
 * rendered, such as the motive of a material section). An inner voice takes its role and name from the render's lines table (R-818:
 * `inner-<voice>` keeps its id; an unknown role is PLAN_EXPORT_ERR_NOT_REPRESENTABLE, "line role <x> is not one Ursatz knows"), else it
 * is an accompaniment line. Then the lines are given to parts (R-819):
 *   - with a scoring (the options', else the plan's) by `movement_arrange`: the ensemble's slots (a part id is the slot name lowercased
 *     with hyphens, its roles are the lines it plays) or the scoring's own parts, and its assignments; the work then names that
 *     ensemble. An unknown ensemble or instrument is PLAN_EXPORT_ERR_NOT_REPRESENTABLE, naming it;
 *   - with no scoring and a line of the role `drums`, a part `piano` (every role but drums) and a part `drums` (the kit
 *     `general-midi.instrument.percussion`, the line role `drums`);
 *   - otherwise the movement is reduced to the piano of the snapshot: every line in one part `piano`, melody and bass on the staves the
 *     rule of R-599 gives, so every output without these writes the same bytes as before.
 * `options->only_part` keeps one part only. A note of a render that has no plan (id 0) is named `e<n>`.
 *
 * PLAN_EXPORT_ERR_NOT_REPRESENTABLE, with a message, when the snapshot lacks the ensemble or its instrument or a value cannot be held.
 */
PlanExportResult rendered_plan_work(const RenderedPlan *rendered, const PlanExportOptions *options, const KnowledgeSnapshot *knowledge,
                                    Work **out, PlanExportError *error);

/*
 * The performer note id the work of rendered_plan_work gives rendered event `event` (an index among rendered->events): `piano-n<plan note id>`,
 * or `piano-e<event + 1>` for an event with no plan note (id 0): the line note id of the rule above, which the piano reduction prefixes with
 * the part's id `piano`. A reading names the notes of the work by these ids. False (out untouched) for an event the render does not have.
 * An id that two notes would share (the reduction adds -2, -3) does not occur: a plan note is written once.
 */
bool rendered_plan_note_id(const RenderedPlan *rendered, size_t event, char out[REALIZATION_ID_MAX]);

/*
 * The sustain pedal and the hands of a movement's keyboard parts (R-832), called by rendered_plan_work after the lines are scored when
 * the render has the plan's keyboard choices (`has_keyboard`). For each part whose K12 instrument has a sustain pedal, unless the
 * pedal is `none`: `chords` writes a sustain marking per chord of the render, clipped to the piece's end (a chord that starts before
 * the last marking ends, and an empty one, are skipped); `pattern` writes one only for a chord that starts inside an accompaniment whose
 * K11 pattern has `pedal` chord (the entry of `pattern_id`, else of the four words), clipped to that accompaniment's end. Then with
 * hands `fit` each part whose instrument has keyboard fields is fitted to two hands (keyboard_fit.h) under that pedal.
 * PLAN_EXPORT_ERR_NOT_REPRESENTABLE ("the pedal of part <id> cannot be written", "the hands of part <id> cannot be fitted").
 */
PlanExportResult movement_keyboard(Movement *movement, const RenderedPlan *rendered, const KnowledgeSnapshot *knowledge,
                                   PlanExportError *error);

/* Writes a printf-style message into the export error (nothing for a NULL error). */
void render_set_message(PlanExportError *error, const char *format, ...);

#endif
