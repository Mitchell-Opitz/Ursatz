import HarmonyLabModel from "./harmony-lab-model.js";
import { text } from "../core/values.js";

/* The state of the Patterns page (R-793) and what it sends: the list of accompaniment patterns (knowledge.patterns) with a filter by layer, the progression
 * request that hears one (composer.progression with accompaniment.pattern the entry's id, I vi IV V by default), the params of knowledge.extract for a
 * library piece, and the command that keeps the extracted entry (knowledge.add). The layers are the schema's four words; every other list comes from the
 * Composer's vocabulary or from the answers. No music tables (R-218, R-270). No DOM. */

const LAYERS = ["bass", "chords", "arpeggio", "pad"];
const PROGRESSION = "I vi IV V";
const CHORDS_MAX = 8;

/* A new page: the key and meter of the Harmony Lab's new page, the default progression, nothing selected, the extract form empty. */
function initialState() {
  const lab = HarmonyLabModel.initialState();
  return {
    tonic: lab.tonic,
    material: lab.material,
    meter: lab.meter,
    progression: PROGRESSION,
    layer: "",
    selected: "",
    extract: { piece: "", part: "0", staff: "", bars: "1-4", name: "", layer: "" },
    entry: null,
  };
}

/* The rows of the list: the answer's patterns, only those of the layer when one is chosen, built-in first and hers after, each as {id, name, layer, words, user}. */
function rows(answer, layer) {
  const patterns = answer && Array.isArray(answer.patterns) ? answer.patterns : [];
  return patterns
    .filter((pattern) => !text(layer) || pattern.layer === layer)
    .map((pattern) => ({ id: pattern.id, name: pattern.name, layer: pattern.layer, words: Array.isArray(pattern.character) ? pattern.character.join(", ") : "", user: Boolean(pattern.user) }))
    .sort((a, b) => Number(a.user) - Number(b.user) || a.id.localeCompare(b.id));
}

/* The chords typed as a progression ("I vi IV V"): one {bar, text} each, 1 to 8 of them; null for none or too many. */
function progressionChords(progression) {
  const words = text(progression).split(/\s+/).filter((word) => word !== "");
  if (words.length < 1 || words.length > CHORDS_MAX) {
    return null;
  }
  return words.map((word, index) => ({ bar: index + 1, text: word }));
}

/* The progression request that hears the selected pattern under the typed progression in the chosen key and meter, one chord a bar; null with no pattern or no progression. */
function hearRequest(state) {
  const chords = progressionChords(state.progression);
  if (!text(state.selected) || chords === null) {
    return null;
  }
  return {
    key: HarmonyLabModel.keyText(state),
    meter: state.meter,
    bars: chords.length,
    cadence: "none",
    palette: { chords },
    accompaniment: { pattern: state.selected },
  };
}

/* The params of knowledge.extract for the form: {params} or {error}. The bars are "first-last" from 1, the name lower-case letters, digits and hyphens. */
function extractParams(form) {
  const f = form || {};
  if (!text(f.piece)) {
    return { error: "Choose a library piece first." };
  }
  const bars = /^(\d+)-(\d+)$/.exec(text(f.bars));
  if (!bars || Number(bars[1]) < 1 || Number(bars[2]) < Number(bars[1])) {
    return { error: "The bars are first-last from 1, as 2-5." };
  }
  if (!/^[a-z0-9-]+$/.test(text(f.name))) {
    return { error: "The name is lower-case letters, digits and hyphens." };
  }
  if (!/^\d+$/.test(text(f.part))) {
    return { error: "The part is a whole number from 0." };
  }
  if (text(f.staff) !== "" && !/^[1-9]\d*$/.test(text(f.staff))) {
    return { error: "The staff is a whole number from 1." };
  }
  if (text(f.layer) !== "" && !LAYERS.includes(text(f.layer))) {
    return { error: "The layer is bass, chords, arpeggio or pad." };
  }
  const params = { piece: text(f.piece), part: Number(text(f.part)), bars: text(f.bars), name: text(f.name) };
  if (text(f.staff) !== "") {
    params.staff = Number(text(f.staff));
  }
  if (text(f.layer) !== "") {
    params.layer = text(f.layer);
  }
  return { params };
}

/* The options of the command knowledge.add that keeps an extracted entry as hers. */
function keepOptions(entry) {
  return { params: { entry } };
}

/* A one-line text for an entry's steps, "root@0 rest fifth@1": what the page shows of an extracted figure. */
function stepsText(entry) {
  const steps = entry && entry.content && Array.isArray(entry.content.steps) ? entry.content.steps : [];
  return steps.map((step) => (typeof step === "string" ? step : step.role ? `${step.role}@${step.octave || 0}` : step.member !== undefined ? `member ${step.member}` : "bass+8")).join(" ");
}

const PatternsModel = { LAYERS, PROGRESSION, initialState, rows, progressionChords, hearRequest, extractParams, keepOptions, stepsText, errorText: HarmonyLabModel.errorText };

export default PatternsModel;
