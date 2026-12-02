import { text } from "../core/values.js";

/* The Passes panel of the game loop page (R-849): what its controls hold, the piece request's `passes` member they write, and the rows of the result's
 * `passes` report. The dynamics and the energies are the Composer vocabulary's (`dynamics`, `passes_energies`), passed in as lists of words; nothing about
 * them is known here. No DOM. */

const COUNTS = [0, 2, 3, 4];
const OCTAVES = [-1, 0, 1];
const BAR_WIDTH = 20;
const DEFAULT_ENERGY = "rise";

/* A panel with no passes: the loop is played once. */
function emptyState() {
  return { count: 0, energy: DEFAULT_ENERGY, peak: "", dynamics: [], rows: [] };
}

/* A row of a line: it plays in every pass, the intro and the ending, an octave lower or higher in none. */
function emptyRow(line, count) {
  return { line, plays: Array.from({ length: count }, () => true), intro: true, ending: true, octave: Array.from({ length: count }, () => 0) };
}

/* A row's lists made `count` long: the pass a new count adds plays and is not moved. */
function fitRow(row, count) {
  const plays = Array.from({ length: count }, (_, index) => (index < row.plays.length ? row.plays[index] : true));
  const octave = Array.from({ length: count }, (_, index) => (index < row.octave.length ? row.octave[index] : 0));
  return { ...row, plays, octave };
}

/* The state of the request's `passes` member (none: the empty panel). A row written with `plays` lists only those passes. */
function passesState(request) {
  const passes = request && typeof request === "object" ? request.passes : null;
  if (!passes || typeof passes !== "object" || !COUNTS.includes(passes.count) || passes.count === 0) {
    return emptyState();
  }
  const count = passes.count;
  const state = {
    count,
    energy: text(passes.energy) || DEFAULT_ENERGY,
    peak: Number.isInteger(passes.peak) ? String(passes.peak) : "",
    dynamics: Array.from({ length: count }, (_, index) => (Array.isArray(passes.dynamics) ? text(passes.dynamics[index]) : "")),
    rows: [],
  };
  for (const entry of Array.isArray(passes.lines) ? passes.lines : []) {
    if (!entry || typeof entry !== "object" || text(entry.line) === "") {
      continue;
    }
    const row = emptyRow(entry.line, count);
    if (Array.isArray(entry.plays)) {
      row.plays = row.plays.map((_, index) => entry.plays.includes(index + 1));
    }
    row.intro = entry.intro !== false;
    row.ending = entry.ending !== false;
    if (Array.isArray(entry.octave)) {
      row.octave = row.octave.map((_, index) => (OCTAVES.includes(entry.octave[index]) ? entry.octave[index] : 0));
    }
    state.rows = state.rows.filter((known) => known.line !== row.line).concat([row]);
  }
  return state;
}

/* The state with `count` passes: the lists follow it, and a peak that no longer fits is cleared. */
function withCount(state, count) {
  const next = { ...state, count, dynamics: Array.from({ length: count }, (_, index) => text(state.dynamics[index])), rows: state.rows.map((row) => fitRow(row, count)) };
  if (count === 0) {
    return emptyState();
  }
  return next;
}

/* A row left at its defaults says nothing. */
function isDefault(row) {
  return row.plays.every(Boolean) && row.intro && row.ending && row.octave.every((by) => by === 0);
}

/* The row of line `id` in the state, else a default one for it. */
function rowFor(state, id) {
  return state.rows.find((row) => row.line === id) || emptyRow(id, state.count);
}

/* The state with the row of `id` replaced (a row at its defaults is dropped). */
function withRow(state, row) {
  const rows = state.rows.filter((known) => known.line !== row.line);
  return { ...state, rows: isDefault(row) ? rows : rows.concat([row]) };
}

/* What is wrong with the panel, as a sentence, or "": a peak of the peak energy, and a dynamic for every pass or none. `known` is {dynamics, energies}, lists of words. */
function problem(state, known) {
  if (state.count === 0) {
    return "";
  }
  if (!known.energies.includes(state.energy)) {
    return "Choose an energy.";
  }
  if (state.energy === "peak" && !/^[1-9]\d*$/.test(text(state.peak))) {
    return "The peak energy needs the pass it peaks in.";
  }
  const given = state.dynamics.filter((word) => word !== "");
  if (given.length > 0 && given.length < state.count) {
    return "Give every pass a dynamic, or none.";
  }
  if (given.some((word) => !known.dynamics.includes(word))) {
    return "A dynamic is not one the Composer knows.";
  }
  return "";
}

/* The `passes` member for the panel, or null for no passes (the lines.passes params are then empty). Only what differs from the defaults is written: the
 * dynamics when every pass has one, the peak for the peak energy, and the rows that are not at their defaults (plays as the passes it plays in). */
function passesRequest(state) {
  if (!state || state.count === 0) {
    return null;
  }
  const passes = { count: state.count, energy: state.energy };
  if (state.energy === "peak") {
    passes.peak = Number(state.peak);
  }
  if (state.dynamics.length === state.count && state.dynamics.every((word) => word !== "")) {
    passes.dynamics = state.dynamics.slice();
  }
  const lines = [];
  for (const row of state.rows) {
    if (isDefault(row)) {
      continue;
    }
    const entry = { line: row.line };
    if (!row.plays.every(Boolean)) {
      entry.plays = row.plays.map((on, index) => (on ? index + 1 : 0)).filter((pass) => pass > 0);
    }
    if (!row.intro) {
      entry.intro = false;
    }
    if (!row.ending) {
      entry.ending = false;
    }
    if (!row.octave.every((by) => by === 0)) {
      entry.octave = row.octave.slice();
    }
    lines.push(entry);
  }
  if (lines.length > 0) {
    passes.lines = lines;
  }
  return passes;
}

/* The params of lines.passes: {passes}, or {} for no passes. */
function passesParams(state) {
  const passes = passesRequest(state);
  return passes ? { passes } : {};
}

/* The lines of a realization.json's first movement the rows can name: [{id, name, role}], in the order the file has them. */
function lineChoices(realization) {
  const work = realization && typeof realization === "object" ? realization.work : null;
  const movement = work && Array.isArray(work.movements) ? work.movements[0] : null;
  const lines = movement && Array.isArray(movement.lines) ? movement.lines : [];
  return lines
    .filter((line) => line && typeof line.id === "string")
    .map((line) => ({ id: line.id, name: text(line.name) || line.id, role: text(line.role) }));
}

/* An intensity {numerator, denominator} as a number, or null. */
function intensityNumber(value) {
  if (!value || typeof value !== "object" || !(Number(value.denominator) > 0)) {
    return null;
  }
  return Number(value.numerator) / Number(value.denominator);
}

/* An intensity as the table shows it: two decimals, and a bar of up to 20 "#" (the share of 1); "-" and no bar for none. */
function intensityCell(value) {
  const number = intensityNumber(value);
  if (number === null) {
    return { text: "-", bar: "" };
  }
  const width = Math.max(0, Math.min(BAR_WIDTH, Math.round(number * BAR_WIDTH)));
  return { text: number.toFixed(2), bar: "#".repeat(width) };
}

/* The rows of the result's `passes` report for the table: [{pass, dynamic, plays, intensity, bar}]. */
function reportRows(passes) {
  const rows = passes && Array.isArray(passes.rows) ? passes.rows : [];
  return rows.map((row) => {
    const cell = intensityCell(row.intensity);
    return {
      pass: Number.isInteger(row.pass) ? row.pass : 0,
      dynamic: text(row.dynamic) || "-",
      plays: Array.isArray(row.plays) ? row.plays.map(String).join(", ") : "",
      intensity: cell.text,
      bar: cell.bar,
    };
  });
}

/* What the report says of the energy: "The energy holds" or "The energy does not hold", "" when the report has no passes. */
function holdsText(passes) {
  if (!passes || typeof passes !== "object" || typeof passes.holds !== "boolean") {
    return "";
  }
  return passes.holds ? "The energy holds" : "The energy does not hold";
}

export default {
  COUNTS,
  OCTAVES,
  emptyState,
  emptyRow,
  passesState,
  withCount,
  rowFor,
  withRow,
  isDefault,
  problem,
  passesRequest,
  passesParams,
  lineChoices,
  intensityNumber,
  intensityCell,
  reportRows,
  holdsText,
};
