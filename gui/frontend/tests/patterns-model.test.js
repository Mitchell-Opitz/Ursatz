/* The model of the Patterns page (models/patterns-model.js, R-793): the list rows with a layer filter, the progression request that hears a pattern, the params
 * of knowledge.extract and their refusals, the keep options. Plain Node script, run through ctest. */
import PatternsModel from "../public/models/patterns-model.js";
import { check, finish } from "./support/check.js";
import { openPage } from "./support/page.js";

await openPage({});

const answer = {
  patterns: [
    { id: "user.pattern.mine", name: "mine", layer: "arpeggio", character: ["lyrical", "calm"], user: true },
    { id: "michelle.pattern.octave-pulse", name: "octave pulse", layer: "bass", character: [], user: false },
    { id: "michelle.pattern.arpeggio-eight", name: "eight-note arpeggio", layer: "chords", character: [], user: false },
  ],
};
const all = PatternsModel.rows(answer, "");
check(all.map((row) => row.id).join() === "michelle.pattern.arpeggio-eight,michelle.pattern.octave-pulse,user.pattern.mine", "the rows are the built-in patterns in id order, then hers");
check(all[2].user === true && all[2].words === "lyrical, calm" && all[0].words === "", "hers is marked and the character words are joined");
check(PatternsModel.rows(answer, "bass").map((row) => row.id).join() === "michelle.pattern.octave-pulse", "a layer filter keeps the patterns of that layer");
check(PatternsModel.rows(null, "").length === 0 && PatternsModel.rows({}, "bass").length === 0, "no answer gives no rows");

const state = PatternsModel.initialState();
check(state.progression === "I vi IV V" && state.selected === "" && state.layer === "" && state.entry === null, "a new page has the default progression and nothing selected");
check(PatternsModel.hearRequest(state) === null, "Hear needs a pattern");
const hear = PatternsModel.hearRequest({ ...state, selected: "michelle.pattern.octave-pulse", meter: "6/8" });
check(hear.accompaniment.pattern === "michelle.pattern.octave-pulse" && hear.meter === "6/8" && hear.bars === 4 && hear.cadence === "none", "Hear asks for the pattern in the chosen meter over four bars");
check(JSON.stringify(hear.palette.chords) === JSON.stringify([{ bar: 1, text: "I" }, { bar: 2, text: "vi" }, { bar: 3, text: "IV" }, { bar: 4, text: "V" }]), "one chord a bar from the typed progression");
check(/^[A-G][#b]? \w+/.test(hear.key), "the key is the page's, as the Composer writes it");
check(PatternsModel.hearRequest({ ...state, selected: "x", progression: "  " }) === null && PatternsModel.hearRequest({ ...state, selected: "x", progression: "I I I I I I I I I" }) === null, "no chords or more than eight are refused");

const form = { piece: "pce-1", part: "0", staff: "1", bars: "2-5", name: "field-left-hand", layer: "" };
const made = PatternsModel.extractParams(form);
check(JSON.stringify(made.params) === JSON.stringify({ piece: "pce-1", part: 0, bars: "2-5", name: "field-left-hand", staff: 1 }), "the form becomes the params of knowledge.extract");
check(PatternsModel.extractParams({ ...form, staff: "", layer: "pad" }).params.layer === "pad" && PatternsModel.extractParams({ ...form, staff: "" }).params.staff === undefined, "a layer is sent when chosen and a blank staff is left out");
check(PatternsModel.extractParams({ ...form, piece: "" }).error.includes("piece") && PatternsModel.extractParams({ ...form, bars: "5-2" }).error.includes("bars") &&
  PatternsModel.extractParams({ ...form, bars: "0-2" }).error.includes("bars") && PatternsModel.extractParams({ ...form, name: "Bad Name" }).error.includes("name") &&
  PatternsModel.extractParams({ ...form, part: "-1" }).error.includes("part") && PatternsModel.extractParams({ ...form, staff: "0" }).error.includes("staff") &&
  PatternsModel.extractParams({ ...form, layer: "drums" }).error.includes("layer"), "each field of the form is checked before anything is sent");

const entry = { id: "user.pattern.x", content: { grid: "eighth", steps: [{ role: "root", octave: 0 }, "rest", { role: "fifth", octave: 1 }, "chord", { bass_octave: 1 }] } };
check(PatternsModel.stepsText(entry) === "root@0 rest fifth@1 chord bass+8", "the figure is shown as one line of steps");
check(JSON.stringify(PatternsModel.keepOptions(entry)) === JSON.stringify({ params: { entry } }), "Keep sends the entry to knowledge.add");

finish();
