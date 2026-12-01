import { text } from "../core/values.js";

/* The Lines and instruments panel of the theme page (R-825): what its controls hold, the theme request's `lines` member they write, the params of
 * lines.arrange, and the table of the parts and lines of a version's realization.json. Every id and word comes from the Composer's knowledge (the
 * grooves and ensembles from knowledge.find, the layers from knowledge.patterns), not from here. No DOM. */

const SIDES = ["below", "above"];
const PREFERS = ["thirds", "sixths"];
const LAYERS = ["chords", "bass", "arpeggio", "pad"];
const MAX_LAYERS = 4;
const MAX_BREAKS = 32;

/* A panel with every line off. */
function emptyState() {
  return { harmony: { side: "", prefer: "thirds", breaks: "" }, counter: "", drums: "", layers: [] };
}

/* The break bars typed ("cadence 3 7"): "cadence" and whole bar numbers from 1, at most 32; null for a word that is neither. */
function breaksFrom(textValue) {
  const words = text(textValue).split(/[\s,]+/).filter((word) => word !== "");
  const breaks = [];
  for (const word of words) {
    if (word === "cadence") {
      breaks.push(word);
    } else if (/^[1-9]\d*$/.test(word)) {
      breaks.push(Number(word));
    } else {
      return null;
    }
  }
  return breaks.length <= MAX_BREAKS ? breaks : null;
}

/* The `lines` member of the theme request for the panel: only the lines that are on; null when none is (the lines are cleared). A layer with no pattern is left
 * out, and a layer's own word is written only when it is one of the four. */
function linesRequest(state) {
  const s = state || emptyState();
  const lines = {};
  if (SIDES.includes(s.harmony.side)) {
    const harmony = { side: s.harmony.side };
    if (PREFERS.includes(s.harmony.prefer)) {
      harmony.prefer = s.harmony.prefer;
    }
    const breaks = breaksFrom(s.harmony.breaks);
    if (breaks !== null && breaks.length > 0) {
      harmony.break = breaks;
    }
    lines.harmony = harmony;
  }
  if (SIDES.includes(s.counter)) {
    lines.counter_melody = { side: s.counter };
  }
  if (text(s.drums) !== "") {
    lines.drums = { groove: s.drums };
  }
  const layers = (s.layers || [])
    .filter((layer) => text(layer.pattern) !== "")
    .slice(0, MAX_LAYERS)
    .map((layer) => (LAYERS.includes(layer.layer) ? { pattern: layer.pattern, layer: layer.layer } : { pattern: layer.pattern }));
  if (layers.length > 0) {
    lines.layers = layers;
  }
  return Object.keys(lines).length > 0 ? lines : null;
}

/* The panel for a request's `lines` (the inverse of linesRequest): a layer given as an id alone has no layer word. */
function linesState(request) {
  const state = emptyState();
  const lines = request && typeof request === "object" && request.lines && typeof request.lines === "object" ? request.lines : request;
  if (!lines || typeof lines !== "object") {
    return state;
  }
  if (lines.harmony && typeof lines.harmony === "object") {
    state.harmony = {
      side: SIDES.includes(lines.harmony.side) ? lines.harmony.side : "below",
      prefer: PREFERS.includes(lines.harmony.prefer) ? lines.harmony.prefer : "thirds",
      breaks: Array.isArray(lines.harmony.break) ? lines.harmony.break.join(" ") : "",
    };
  }
  if (lines.counter_melody && typeof lines.counter_melody === "object") {
    state.counter = SIDES.includes(lines.counter_melody.side) ? lines.counter_melody.side : "below";
  }
  if (lines.drums && typeof lines.drums === "object") {
    state.drums = text(lines.drums.groove);
  }
  if (Array.isArray(lines.layers)) {
    state.layers = lines.layers.slice(0, MAX_LAYERS).map((layer) => (typeof layer === "string" ? { pattern: layer, layer: "" } : { pattern: text(layer.pattern), layer: text(layer.layer) }));
  }
  return state;
}

/* The params of lines.arrange for a choice {mode: "none" | "ensemble" | "parts", ensemble, parts: [{id, instrument, lines}]} (lines typed as words, comma or
 * space apart): {} clears the arrangement. A mode with nothing to send (no ensemble, no part) clears it too. */
function arrangeParams(choice) {
  const c = choice || { mode: "none" };
  if (c.mode === "ensemble" && text(c.ensemble) !== "") {
    return { arrangement: { ensemble: c.ensemble } };
  }
  if (c.mode === "parts") {
    const parts = (c.parts || [])
      .filter((part) => text(part.id) !== "" && text(part.instrument) !== "")
      .map((part) => ({
        id: part.id,
        instrument: part.instrument,
        lines: (Array.isArray(part.lines) ? part.lines : text(part.lines).split(/[\s,]+/)).filter((word) => word !== ""),
      }))
      .filter((part) => part.lines.length > 0);
    if (parts.length > 0) {
      return { arrangement: { parts } };
    }
  }
  return {};
}

/* The choice for a request's `arrangement` (the inverse of arrangeParams). */
function arrangeChoice(request) {
  const arrangement = request && typeof request === "object" ? request.arrangement : null;
  if (arrangement && typeof arrangement === "object") {
    if (typeof arrangement.ensemble === "string") {
      return { mode: "ensemble", ensemble: arrangement.ensemble, parts: [] };
    }
    if (Array.isArray(arrangement.parts)) {
      return { mode: "parts", ensemble: "", parts: arrangement.parts.map((part) => ({ id: text(part.id), instrument: text(part.instrument), lines: Array.isArray(part.lines) ? part.lines.join(" ") : "" })) };
    }
  }
  return { mode: "none", ensemble: "", parts: [] };
}

/* The piano choices of the request's `keyboard` member (R-833): how the hands and the sustain pedal of a piano part are written. */
const HANDS = [{ value: "fit", label: "Playable" }, { value: "lines", label: "By line" }];
const PEDALS = [
  { value: "pattern", label: "As each pattern says" },
  { value: "chords", label: "At every chord" },
  { value: "none", label: "None" },
];

/* The piano group for a request (the inverse of keyboardParams): {use: false} for a request with no `keyboard` member, else {use: true, hands, pedal}, each left
 * out of the member at its default (fit, pattern). */
function keyboardState(request) {
  const keyboard = request && typeof request === "object" ? request.keyboard : null;
  if (!keyboard || typeof keyboard !== "object") {
    return { use: false };
  }
  return {
    use: true,
    hands: HANDS.some((hands) => hands.value === keyboard.hands) ? keyboard.hands : "fit",
    pedal: PEDALS.some((pedal) => pedal.value === keyboard.pedal) ? keyboard.pedal : "pattern",
  };
}

/* The params of lines.keyboard for the piano group: {} clears the member (the piano is written as the plan says); with the group on, both words are sent,
 * a word that is none of the choices as its default. */
function keyboardParams(state) {
  if (!state || !state.use) {
    return {};
  }
  return {
    keyboard: {
      hands: HANDS.some((hands) => hands.value === state.hands) ? state.hands : "fit",
      pedal: PEDALS.some((pedal) => pedal.value === state.pedal) ? state.pedal : "pattern",
    },
  };
}

/* The findings of a result's `playability` (R-833) as the messages to list: [] for no findings, null when the result has no such member (the request has no
 * keyboard). */
function playabilityMessages(result) {
  const findings = result && typeof result === "object" ? result.playability : null;
  if (!Array.isArray(findings)) {
    return null;
  }
  return findings.map((finding) => text(finding && finding.message)).filter((message) => message !== "");
}

/* The rows of the parts table from a realization document (realization.json): each part of the first movement as {id, name, instrument, program, lines},
 * the lines it plays as {id, role, name} in the order of the assignments. An empty list for anything else. */
function partRows(realization) {
  const work = realization && typeof realization === "object" ? realization.work : null;
  const movement = work && Array.isArray(work.movements) ? work.movements[0] : null;
  if (!movement || !Array.isArray(movement.parts)) {
    return [];
  }
  const lineById = new Map((Array.isArray(movement.lines) ? movement.lines : []).map((line) => [line.id, line]));
  return movement.parts.map((part) => {
    const lines = [];
    for (const assignment of Array.isArray(movement.assignments) ? movement.assignments : []) {
      const line = lineById.get(assignment.line);
      if (assignment.part === part.id && line && !lines.some((entry) => entry.id === line.id)) {
        lines.push({ id: line.id, role: line.role, name: line.name });
      }
    }
    return { id: part.id, name: text(part.name), instrument: text(part.instrument), program: Number.isInteger(part.program) ? part.program : 0, lines };
  });
}

/* The options of a select from the items of a knowledge.find answer of the subtype: [{value: id, label: name}], by name. */
function optionsOf(entries, subtype) {
  return (Array.isArray(entries) ? entries : [])
    .filter((entry) => entry && entry.subtype === subtype)
    .map((entry) => ({ value: entry.id, label: text(entry.name) || entry.id }))
    .sort((a, b) => a.label.localeCompare(b.label));
}

/* The grooves (subtype "groove") of the entries. */
function grooveOptions(entries) {
  return optionsOf(entries, "groove");
}

/* The ensembles (subtype "ensemble") of the entries. */
function ensembleOptions(entries) {
  return optionsOf(entries, "ensemble");
}

export default { SIDES, PREFERS, LAYERS, MAX_LAYERS, HANDS, PEDALS, emptyState, breaksFrom, linesRequest, linesState, arrangeParams, arrangeChoice, keyboardState, keyboardParams, playabilityMessages, partRows, grooveOptions, ensembleOptions };
