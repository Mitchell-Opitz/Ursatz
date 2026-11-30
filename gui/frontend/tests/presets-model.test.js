/* The model of the Presets page (models/presets-model.js, R-809, R-810, R-813): the entry a draft keeps, the content with only the members she set, the weight
 * groups from the vocabulary's preference keys, a kept preset as a draft again, the refusal paths as fields and the apply command. Plain Node script,
 * run through ctest (it reads the vocabulary the build generates). */
import PresetsModel from "../public/models/presets-model.js";
import { check, finish } from "./support/check.js";
import { openPage } from "./support/page.js";

await openPage({});

const sorted = (value) => (Array.isArray(value) ? value.map(sorted) : value && typeof value === "object" ? Object.fromEntries(Object.keys(value).sort().map((key) => [key, sorted(value[key])])) : value);
const same = (a, b) => JSON.stringify(sorted(a)) === JSON.stringify(sorted(b));

/* A new page: an empty draft with nothing set, and an empty content. */
const state = PresetsModel.initialState();
check(state.selected === "" && state.draft.name === "" && state.draft.id === "", "a new page has an empty draft and nothing selected");
check(same(PresetsModel.contentOf(state.draft), {}), "an empty draft has an empty content");
check(PresetsModel.keepRequest(state.draft) === null, "a draft with no name cannot be kept");
check(PresetsModel.idOf("Boss  Fight!") === "user.preset.boss-fight" && PresetsModel.idOf("  ") === "", "the id is user.preset. and the name as lower-case words joined by hyphens");

/* contentOf holds only what is set. */
const draft = PresetsModel.emptyDraft();
draft.name = "Boss";
draft.tempo = "168";
draft.mode = "omt.material.phrygian";
draft.weights = { "blueprint.chords.sus4": "6", "blueprint.jobs.contrasting.running": "4", "blueprint.sounds.long_weak": "" };
draft.pattern = "michelle.pattern.octave-pulse";
draft.operations = [{ op: "augment", params: { ratio: "2:1" } }];
check(
  same(PresetsModel.contentOf(draft), {
    operations: [{ op: "augment", params: { ratio: "2:1" } }],
    mode: "omt.material.phrygian",
    tempo: 168,
    preferences: { blueprint: { chords: { sus4: 6 }, jobs: { contrasting: { running: 4 } } } },
    accompaniment: { pattern: "michelle.pattern.octave-pulse" },
  }),
  "the content has the operations, mode, tempo, the weights set (a blank one is left out) and the pattern, and no register",
);
draft.register = "-1";
check(PresetsModel.contentOf(draft).register === -1, "a register typed is a whole number");
draft.tempo = "fast";
check(PresetsModel.contentOf(draft).tempo === "fast", "a tempo that is not a number goes as typed, so the workshop refuses it at the field");

/* entryOf: the K14 entry. */
draft.tempo = "168";
const entry = PresetsModel.entryOf(draft);
check(entry.id === "user.preset.boss" && entry.kind === "preset" && entry.subtype === "transformation" && entry.name === "Boss" && entry.status === "active" && entry.version === 1, "the entry is a transformation preset named by the draft");
check(same(entry.citations, [{ source: "michelle", chapter: "presets", note: "made on the Presets page" }]) && same(entry.examples, []) && same(entry.content, PresetsModel.contentOf(draft)), "with her citation, no examples and the content");
check(PresetsModel.keepRequest(draft).name === "knowledge.add" && same(PresetsModel.keepRequest(draft).options, { params: { entry } }), "a new draft is kept with knowledge.add");
const kept = { ...draft, id: "user.preset.boss" };
const update = PresetsModel.keepRequest(kept);
check(update.name === "knowledge.update" && update.options.params.id === "user.preset.boss" && update.options.params.entry.id === "user.preset.boss", "a kept draft is kept with knowledge.update");
check(PresetsModel.deleteRequest("user.preset.boss").name === "knowledge.delete" && PresetsModel.deleteRequest("") === null, "delete names the id");

/* The weight groups come from the vocabulary's preference keys. */
const keys = [
  { key: "melody.range.low", min: 36, max: 96, default: 60 },
  { key: "blueprint.sounds.long_weak", min: 0, max: 20, default: 2 },
  { key: "blueprint.jobs.basic.running", min: 0, max: 20, default: 2 },
  { key: "blueprint.jobs.cadential.long", min: 0, max: 20, default: 2 },
  { key: "blueprint.chords.sus4", min: 0, max: 20, default: 2 },
  { key: "blueprint.climax.m6", min: 0, max: 20, default: 1 },
  { key: "blueprint.range", min: 12, max: 24, default: 16 },
];
const groups = PresetsModel.weightGroups(keys);
check(groups.map((group) => group.id).join() === "jobs.basic,jobs.cadential,sounds,chords,climax", "the groups are the rhythm jobs of each function, Sounds, Chords and Climax; other keys are left out");
check(groups[0].keys[0].label === "running" && groups[2].keys[0].label === "long weak" && groups[2].keys[0].max === 20, "a key's label is its last word and its limits are the vocabulary's");
check(PresetsModel.weightGroups().length > 4 && PresetsModel.modeOptions().length >= 2, "with no keys given the groups and the modes are the vocabulary's");

/* A kept preset is a draft again: its weights are texts, what the page does not edit is kept. */
const listed = {
  id: "user.preset.boss",
  name: "boss",
  user: true,
  content: { tempo: 168, mode: "omt.material.phrygian", preferences: { blueprint: { chords: { sus4: 6 }, range: 18 }, melody: { range: { low: 40 } } }, accompaniment: { pattern: "p", voicing: "v" } },
};
const again = PresetsModel.draftOf(listed);
check(again.id === "user.preset.boss" && again.name === "boss" && again.tempo === "168" && again.weights["blueprint.chords.sus4"] === "6" && again.pattern === "p", "a kept preset's draft has its id, name, tempo, weights and pattern");
check(same(PresetsModel.contentOf(again), listed.content), "its content is what it was");
again.weights["blueprint.chords.sus4"] = "";
check(PresetsModel.contentOf(again).preferences.blueprint.chords === undefined && PresetsModel.contentOf(again).preferences.melody.range.low === 40, "clearing a weight takes it out and keeps the rest of the preferences");
const copy = PresetsModel.draftOf({ ...listed, user: false, id: "michelle.preset.x" });
check(copy.id === "" && copy.name === "" && copy.tempo === "168", "a built-in preset is a copy to keep under a name of her own");

/* The list rows and their summaries. */
const rows = PresetsModel.rows({ presets: [listed, { id: "michelle.preset.a", name: "a", user: false, content: { register: -1, operations: [{ op: "x" }, { op: "y" }] } }] });
check(rows[0].id === "michelle.preset.a" && rows[0].user === false && rows[0].summary === "register -1, 2 operations", "built-in presets come first with what they set");
check(rows[1].summary.startsWith("phrygian, 168 qpm") && PresetsModel.rows(null).length === 0, "hers come after; no answer gives no rows");

/* A refusal's path is a field. */
check(PresetsModel.fieldOfPath("/entry/content/tempo") === "tempo" && PresetsModel.fieldOfPath("/entry/content/operations/0") === "operations", "a path under the content names the member");
check(PresetsModel.fieldOfPath("/entry/content/preferences/blueprint/x") === "weights" && PresetsModel.fieldOfPath("/entry/content/accompaniment/pattern") === "pattern" && PresetsModel.fieldOfPath("/entry/name") === "name", "preferences are the weights, accompaniment the pattern, the name its own");
check(PresetsModel.fieldOfPath("/params/x") === "" && PresetsModel.fieldOfPath("") === "", "any other path names no field");

/* Apply: a motif takes the form and the bars, a theme neither. */
const targets = PresetsModel.targetRows({ items: [{ id: "mot-1", name: "Knight", project_id: "p" }] }, { items: [{ id: "thm-1", name: "Theme", project_id: "p" }] });
check(targets.map((row) => `${row.id}:${row.type}`).join() === "mot-1:motif,thm-1:theme", "the targets are the motifs, then the themes");
const onMotif = PresetsModel.applyRequest({ target: "mot-1", into: "period", bars: "8", name: "Boss Knight" }, "user.preset.boss", targets);
check(onMotif.name === "item.apply-preset" && onMotif.options.target === "mot-1" && same(onMotif.options.params, { preset: "user.preset.boss", name: "Boss Knight", into: "period", bars: 8 }), "apply on a motif sends the preset, the name, the form and the bars");
const onTheme = PresetsModel.applyRequest({ target: "thm-1", into: "period", bars: "8", name: "" }, "user.preset.boss", targets);
check(same(onTheme.options.params, { preset: "user.preset.boss" }) && onTheme.type === "theme", "apply on a theme sends the preset alone");
check(PresetsModel.applyRequest({ target: "mot-1", into: "period", bars: "8" }, "", targets).error !== undefined, "apply needs a kept preset");
check(PresetsModel.applyRequest({ target: "", into: "period", bars: "8" }, "user.preset.boss", targets).error !== undefined, "apply needs a target");
check(PresetsModel.applyRequest({ target: "mot-1", into: "period", bars: "3" }, "user.preset.boss", targets).error !== undefined && PresetsModel.applyRequest({ target: "mot-1", into: "period", bars: "x" }, "user.preset.boss", targets).error !== undefined, "bars outside 4 to 16 are refused");

finish();
