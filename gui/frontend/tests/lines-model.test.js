/* The model of the Lines and instruments panel (public/models/lines-model.js): the panel's choices as the theme request's lines member and back, the break
 * words, the params of lines.arrange (an ensemble, parts, and the clear case), the table of the parts of a realization with five parts, and the options
 * of knowledge.find items. Plain Node script, run through ctest. */
import LinesModel from "../public/models/lines-model.js";
import { check, finish, same } from "./support/check.js";

/* Nothing on is no lines: the lines are cleared. */
check(LinesModel.linesRequest(LinesModel.emptyState()) === null, "a panel with every line off writes no lines");

/* Every line on, and back. */
const state = {
  harmony: { side: "above", prefer: "sixths", breaks: "cadence 3, 7" },
  counter: "below",
  drums: "omt.pattern.rock-beat",
  layers: [{ pattern: "michelle.pattern.octave-pulse", layer: "bass" }, { pattern: "michelle.pattern.compound-oom-pah", layer: "" }, { pattern: "", layer: "pad" }],
};
const request = LinesModel.linesRequest(state);
check(
  same(request, {
    harmony: { side: "above", prefer: "sixths", break: ["cadence", 3, 7] },
    counter_melody: { side: "below" },
    drums: { groove: "omt.pattern.rock-beat" },
    layers: [{ pattern: "michelle.pattern.octave-pulse", layer: "bass" }, { pattern: "michelle.pattern.compound-oom-pah" }],
  }),
  "each line that is on is written; a layer with no pattern is left out and a layer with no word of its own has none",
);
const back = LinesModel.linesState({ lines: request });
check(same(LinesModel.linesRequest(back), request), "the lines of a request give a panel that writes the same lines");
check(back.harmony.breaks === "cadence 3 7" && back.layers[1].layer === "" && back.counter === "below", "the panel holds the break words and the layers as written");
check(same(LinesModel.linesState({ lines: null }), LinesModel.emptyState()) && same(LinesModel.linesState(null), LinesModel.emptyState()), "a request with no lines (or none at all) is the empty panel");
check(same(LinesModel.linesRequest({ ...LinesModel.emptyState(), harmony: { side: "below", prefer: "thirds", breaks: "" } }), { harmony: { side: "below", prefer: "thirds" } }), "a harmony line with no breaks writes none");
check(same(LinesModel.linesRequest({ ...LinesModel.emptyState(), harmony: { side: "below", prefer: "", breaks: "" } }), { harmony: { side: "below" } }), "and no preference when there is none");

/* The break words. */
check(same(LinesModel.breaksFrom("cadence 2"), ["cadence", 2]) && LinesModel.breaksFrom("") .length === 0, "break words are cadence and bar numbers");
check(LinesModel.breaksFrom("cadence bar") === null && LinesModel.breaksFrom("0") === null && LinesModel.breaksFrom(Array(40).fill("1").join(" ")) === null, "any other word, bar 0 and more than 32 breaks are refused");

/* Four layers at most. */
const many = { ...LinesModel.emptyState(), layers: Array.from({ length: 6 }, (_, index) => ({ pattern: `p${index}`, layer: "" })) };
check(LinesModel.linesRequest(many).layers.length === 4, "at most four layers are written");

/* The arrangement. */
check(same(LinesModel.arrangeParams({ mode: "ensemble", ensemble: "general-midi.instrument.horn-band", parts: [] }), { arrangement: { ensemble: "general-midi.instrument.horn-band" } }), "an ensemble is the params' arrangement");
check(same(LinesModel.arrangeParams({ mode: "none" }), {}) && same(LinesModel.arrangeParams(null), {}), "no arrangement clears it: empty params");
check(same(LinesModel.arrangeParams({ mode: "ensemble", ensemble: "" }), {}), "an ensemble mode with no ensemble clears it");
check(
  same(
    LinesModel.arrangeParams({ mode: "parts", parts: [{ id: "lead", instrument: "general-midi.instrument.trumpet", lines: "melody, harmony-line" }, { id: "", instrument: "x", lines: "bass" }, { id: "low", instrument: "y", lines: "" }] }),
    { arrangement: { parts: [{ id: "lead", instrument: "general-midi.instrument.trumpet", lines: ["melody", "harmony-line"] }] } },
  ),
  "parts are written with their lines as words; a part with no id or no lines is left out",
);
check(same(LinesModel.arrangeParams({ mode: "parts", parts: [] }), {}), "parts mode with no part clears the arrangement");
const choice = LinesModel.arrangeChoice({ arrangement: { parts: [{ id: "lead", instrument: "i", lines: ["melody", "bass"] }] } });
check(choice.mode === "parts" && choice.parts[0].lines === "melody bass" && same(LinesModel.arrangeParams(choice), { arrangement: { parts: [{ id: "lead", instrument: "i", lines: ["melody", "bass"] }] } }), "the parts of a request give the choice that writes them again");
check(LinesModel.arrangeChoice({ arrangement: { ensemble: "e" } }).mode === "ensemble" && LinesModel.arrangeChoice({}).mode === "none", "an ensemble gives the ensemble mode, none the none mode");

/* The parts table of a realization with five parts. */
const line = (id, role, name) => ({ id, role, name });
const part = (id, name, instrument, program) => ({ id, name, instrument, program });
const assign = (lineId, partId) => ({ id: `a-${lineId}`, line: lineId, part: partId });
const realization = {
  work: {
    movements: [
      {
        lines: [line("melody", "melody", "melody"), line("bass", "bass", "bass"), line("inner-1", "accompaniment", "inner_voice_1"), line("inner-31", "harmony-line", "harmony line"), line("inner-41", "drums", "kick")],
        parts: [
          part("trumpets", "Trumpets", "general-midi.instrument.trumpet", 56),
          part("horns", "Horns", "general-midi.instrument.french-horn", 60),
          part("bass", "Bass", "general-midi.instrument.electric-bass", 33),
          part("piano", "Piano", "omt.instrument.piano", 0),
          part("drums", "Drum kit", "general-midi.instrument.percussion", 0),
        ],
        assignments: [assign("melody", "trumpets"), assign("inner-31", "horns"), assign("bass", "bass"), assign("inner-1", "piano"), assign("inner-41", "drums"), assign("inner-41", "drums")],
      },
    ],
  },
};
const rows = LinesModel.partRows(realization);
check(rows.length === 5 && rows.map((row) => row.id).join() === "trumpets,horns,bass,piano,drums", "each of the five parts is a row, in order");
check(rows[0].instrument === "general-midi.instrument.trumpet" && rows[0].program === 56 && rows[0].lines.map((entry) => entry.id).join() === "melody", "a row holds the instrument, the program and the lines of the part");
check(rows[1].lines[0].role === "harmony-line" && rows[4].lines.length === 1, "a line named twice in the assignments is listed once");
check(LinesModel.partRows(null).length === 0 && LinesModel.partRows({ work: { movements: [] } }).length === 0, "anything else has no rows");

/* The options of knowledge.find items. */
const entries = [
  { id: "omt.pattern.rock-beat", subtype: "groove", name: "Rock beat" },
  { id: "omt.pattern.dembow", subtype: "groove", name: "Dembow" },
  { id: "michelle.pattern.octave-pulse", subtype: "accompaniment", name: "octave pulse" },
  { id: "general-midi.instrument.horn-band", subtype: "ensemble", name: "Horn band" },
  { id: "omt.instrument.solo-piano", subtype: "ensemble", name: "Solo piano" },
];
check(same(LinesModel.grooveOptions(entries), [{ value: "omt.pattern.dembow", label: "Dembow" }, { value: "omt.pattern.rock-beat", label: "Rock beat" }]), "the grooves are the entries of the subtype groove, by name");
check(same(LinesModel.ensembleOptions(entries).map((option) => option.value), ["general-midi.instrument.horn-band", "omt.instrument.solo-piano"]) && LinesModel.grooveOptions(null).length === 0, "the ensembles are the entries of the subtype ensemble; no entries give no options");

/* The piano group (P75, R-837): a request with no keyboard member is off; the member's words are kept and the defaults fill what is left out. */
check(same(LinesModel.keyboardState({}), { use: false }) && same(LinesModel.keyboardState(null), { use: false }) && same(LinesModel.keyboardState({ keyboard: null }), { use: false }), "a request with no keyboard member has the piano group off");
check(same(LinesModel.keyboardState({ keyboard: {} }), { use: true, hands: "fit", pedal: "pattern" }), "an empty keyboard member is the defaults, fit and pattern");
check(same(LinesModel.keyboardState({ keyboard: { hands: "lines", pedal: "chords" } }), { use: true, hands: "lines", pedal: "chords" }), "a keyboard member's words are kept");
check(same(LinesModel.keyboardState({ keyboard: { hands: "both", pedal: 4 } }), { use: true, hands: "fit", pedal: "pattern" }), "a word that is no choice reads as its default");
check(same(LinesModel.keyboardParams({ use: false }), {}) && same(LinesModel.keyboardParams(null), {}) && same(LinesModel.keyboardParams(LinesModel.keyboardState({})), {}), "the group off sends no params: the keyboard member is cleared");
check(same(LinesModel.keyboardParams({ use: true, hands: "lines", pedal: "none" }), { keyboard: { hands: "lines", pedal: "none" } }), "the group on sends the hands and the pedal");
check(same(LinesModel.keyboardParams({ use: true }), { keyboard: { hands: "fit", pedal: "pattern" } }) && same(LinesModel.keyboardParams({ use: true, hands: "x", pedal: "y" }), { keyboard: { hands: "fit", pedal: "pattern" } }), "a missing or unknown word is sent as its default");
const keyboardBack = LinesModel.keyboardState({ keyboard: LinesModel.keyboardParams({ use: true, hands: "lines", pedal: "chords" }).keyboard });
check(keyboardBack.use && keyboardBack.hands === "lines" && keyboardBack.pedal === "chords", "the params give the same group back");
check(same(LinesModel.HANDS.map((hands) => [hands.value, hands.label]), [["fit", "Playable"], ["lines", "By line"]]) && same(LinesModel.PEDALS.map((pedal) => pedal.value), ["pattern", "chords", "none"]), "the hands and the pedals are the Composer's words with their labels");
check(LinesModel.playabilityMessages({}) === null && LinesModel.playabilityMessages(null) === null, "a result with no playability member has no findings to list");
check(same(LinesModel.playabilityMessages({ playability: [] }), []) && same(LinesModel.playabilityMessages({ playability: [{ message: "a" }, { rule: "x" }, { message: "b" }] }), ["a", "b"]), "the findings' messages are listed, a finding with none is left out");

finish();
