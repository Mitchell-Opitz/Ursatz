/* The state of the Presets page (R-809, R-810, R-813) and what it sends: her transformation presets (K14 entries of kind preset, subtype transformation)
 * made, tuned and kept as the content the Composer reads (operations, mode, tempo, register, preferences, accompaniment), and applied to a motif or a
 * theme (item.apply-preset). The page holds no theory (R-218, R-270): the operations come from the Composer's registry, the modes from the vocabulary's
 * materials, the patterns from knowledge.patterns, and the blueprint weights' keys and limits from the vocabulary's preference_keys (R-672). No DOM. */

import Vocabulary from "../core/vocabulary.js";
import { commandRequest } from "../core/commands.js";
import { text } from "../core/values.js";

/* The members of the blueprint preference group the page edits, in the order it shows them. */
const GROUPS = ["jobs", "sounds", "chords", "climax"];
const GROUP_TITLES = { jobs: "Rhythm jobs", sounds: "Sounds", chords: "Chords", climax: "Climax" };
const OPERATIONS_MAX = 4;
const BARS_MIN = 4;
const BARS_MAX = 16;
const BLUEPRINT = "blueprint";

/* A new draft: nothing set. `id` is the kept entry's id once it is kept; `rest` holds what a kept preset has that the page does not edit. */
function emptyDraft() {
  return { id: "", name: "", operations: [], mode: "", tempo: "", register: "", weights: {}, pattern: "", rest: { preferences: null, voicing: "" } };
}

function initialState() {
  return { selected: "", draft: emptyDraft(), apply: { target: "", into: "sentence", bars: "8", name: "" }, status: "" };
}

/* The id of a preset made on the page: user.preset.<the name as lower-case words joined by hyphens>; "" when the name has none. */
function idOf(name) {
  const slug = text(name).toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "");
  return slug === "" ? "" : `user.preset.${slug}`;
}

function labelOfKey(key) {
  return key.slice(key.lastIndexOf(".") + 1).replace(/_/g, " ");
}

/* The weight groups of the blueprint preferences the page edits, from the vocabulary's preference keys ({key, min, max, default}): a group for the rhythm
 * jobs of each phrase function, then Sounds, Chords and Climax; each {id, title, keys: [{key, label, min, max, default}]}. */
function weightGroups(preferenceKeys) {
  const keys = Array.isArray(preferenceKeys) ? preferenceKeys : Vocabulary.list("preference_keys");
  const groups = new Map();
  for (const entry of keys) {
    const parts = typeof entry.key === "string" ? entry.key.split(".") : [];
    if (parts[0] !== BLUEPRINT || !GROUPS.includes(parts[1]) || (parts[1] === "jobs" ? parts.length !== 4 : parts.length !== 3)) {
      continue;
    }
    const id = parts[1] === "jobs" ? `jobs.${parts[2]}` : parts[1];
    if (!groups.has(id)) {
      groups.set(id, { id, title: parts[1] === "jobs" ? `${GROUP_TITLES.jobs}: ${parts[2]}` : GROUP_TITLES[parts[1]], keys: [] });
    }
    groups.get(id).keys.push({ key: entry.key, label: labelOfKey(entry.key), min: entry.min, max: entry.max, default: entry.default });
  }
  const rank = (group) => GROUPS.indexOf(group.id.split(".")[0]);
  return [...groups.values()].sort((a, b) => rank(a) - rank(b));
}

/* The modes the page offers: the materials a key takes, as {value, label}. */
function modeOptions() {
  return Vocabulary.list("materials").map((row) => ({ value: row.value, label: row.label }));
}

/* A number typed in a field: the whole number when it is one, else the text itself, so that the workshop refuses it where the field is. */
function typed(value) {
  const word = text(String(value === undefined || value === null ? "" : value));
  return /^-?\d+$/.test(word) ? Number(word) : word;
}

/* `value` set at the dotted `key` below object. */
function setAt(object, key, value) {
  const parts = key.split(".");
  let at = object;
  for (const part of parts.slice(0, -1)) {
    if (typeof at[part] !== "object" || at[part] === null) {
      at[part] = {};
    }
    at = at[part];
  }
  at[parts[parts.length - 1]] = value;
}

/* The content of a draft: only the members she set. */
function contentOf(draft) {
  const d = draft || emptyDraft();
  const content = {};
  if (Array.isArray(d.operations) && d.operations.length > 0) {
    content.operations = d.operations.map((step) => ({ ...step }));
  }
  if (text(d.mode) !== "") {
    content.mode = text(d.mode);
  }
  if (text(d.tempo) !== "") {
    content.tempo = typed(d.tempo);
  }
  if (text(d.register) !== "") {
    content.register = typed(d.register);
  }
  const preferences = d.rest && d.rest.preferences ? JSON.parse(JSON.stringify(d.rest.preferences)) : {};
  for (const key of Object.keys(d.weights || {})) {
    if (text(String(d.weights[key])) !== "") {
      setAt(preferences, key, typed(d.weights[key]));
    }
  }
  if (Object.keys(preferences).length > 0) {
    content.preferences = preferences;
  }
  const accompaniment = {};
  if (text(d.pattern) !== "") {
    accompaniment.pattern = text(d.pattern);
  }
  if (d.rest && text(d.rest.voicing) !== "") {
    accompaniment.voicing = d.rest.voicing;
  }
  if (Object.keys(accompaniment).length > 0) {
    content.accompaniment = accompaniment;
  }
  return content;
}

/* The K14 entry a draft keeps: its id is the kept one, else made from the name. */
function entryOf(draft) {
  const d = draft || emptyDraft();
  return {
    id: text(d.id) !== "" ? d.id : idOf(d.name),
    kind: "preset",
    subtype: "transformation",
    name: text(d.name),
    status: "active",
    version: 1,
    citations: [{ source: "michelle", chapter: "presets", note: "made on the Presets page" }],
    examples: [],
    content: contentOf(d),
  };
}

/* The weights of the four blueprint groups in preferences, as {key: text}, and the rest of the preferences. */
function splitPreferences(preferences) {
  const weights = {};
  const rest = preferences && typeof preferences === "object" ? JSON.parse(JSON.stringify(preferences)) : {};
  const blueprint = rest[BLUEPRINT];
  if (blueprint && typeof blueprint === "object") {
    const walk = (node, prefix) => {
      for (const name of Object.keys(node)) {
        if (node[name] !== null && typeof node[name] === "object") {
          walk(node[name], `${prefix}.${name}`);
        } else {
          weights[`${prefix}.${name}`] = String(node[name]);
        }
      }
    };
    for (const group of GROUPS) {
      if (blueprint[group] && typeof blueprint[group] === "object") {
        walk(blueprint[group], `${BLUEPRINT}.${group}`);
        delete blueprint[group];
      }
    }
    if (Object.keys(blueprint).length === 0) {
      delete rest[BLUEPRINT];
    }
  }
  return { weights, rest: Object.keys(rest).length > 0 ? rest : null };
}

/* The draft that edits a listed preset ({id, name, content, user}): a kept one of hers keeps its id, a built-in one is a copy to keep under a new name. */
function draftOf(preset) {
  const content = preset && preset.content && typeof preset.content === "object" ? preset.content : {};
  const split = splitPreferences(content.preferences);
  const accompaniment = content.accompaniment && typeof content.accompaniment === "object" ? content.accompaniment : {};
  return {
    id: preset && preset.user === true ? text(preset.id) : "",
    name: preset && preset.user === true ? text(preset.name) : "",
    operations: Array.isArray(content.operations) ? content.operations.map((step) => ({ ...step })) : [],
    mode: text(content.mode),
    tempo: content.tempo === undefined ? "" : String(content.tempo),
    register: content.register === undefined ? "" : String(content.register),
    weights: split.weights,
    pattern: text(accompaniment.pattern),
    rest: { preferences: split.rest, voicing: text(accompaniment.voicing) },
  };
}

/* The rows of the list: the answer's presets, built-in first and hers after, each {id, name, user, summary}. */
function rows(answer) {
  const presets = answer && Array.isArray(answer.presets) ? answer.presets : [];
  return presets
    .map((preset) => ({ id: preset.id, name: preset.name, user: Boolean(preset.user), summary: summaryOf(preset.content) }))
    .sort((a, b) => Number(a.user) - Number(b.user) || a.id.localeCompare(b.id));
}

/* A short line of what a preset sets: "phrygian, 168 qpm, register -1, 2 operations". */
function summaryOf(content) {
  const c = content && typeof content === "object" ? content : {};
  const parts = [];
  if (text(c.mode) !== "") {
    parts.push(Vocabulary.materialWord(c.mode) || c.mode);
  }
  if (c.tempo !== undefined) {
    parts.push(`${c.tempo} qpm`);
  }
  if (c.register !== undefined && c.register !== 0) {
    parts.push(`register ${c.register}`);
  }
  if (Array.isArray(c.operations) && c.operations.length > 0) {
    parts.push(`${c.operations.length} operation${c.operations.length === 1 ? "" : "s"}`);
  }
  return parts.join(", ");
}

/* The field of the page a refusal's path points at ("/entry/content/tempo" is "tempo"), or "" when it names none. */
function fieldOfPath(path) {
  const parts = text(path).split("/").filter((part) => part !== "");
  if (parts[0] !== "entry") {
    return "";
  }
  if (parts[1] === "content") {
    const member = parts[2] || "";
    return member === "preferences" ? "weights" : member === "accompaniment" ? "pattern" : member;
  }
  return parts[1] === "name" || parts[1] === "id" ? "name" : "";
}

/* The command that keeps a draft: knowledge.add for a new one, knowledge.update (id, entry) for one already kept. */
function keepRequest(draft) {
  const entry = entryOf(draft);
  if (entry.id === "") {
    return null;
  }
  return text(draft.id) !== "" ? { name: "knowledge.update", options: { params: { id: entry.id, entry } } } : { name: "knowledge.add", options: { params: { entry } } };
}

function deleteRequest(id) {
  return text(id) === "" ? null : { name: "knowledge.delete", options: { params: { id } } };
}

/* The rows of a target picker from the answers of item.list for the motifs and for the themes: {id, name, type, project_id}, motifs first. */
function targetRows(motifs, themes) {
  const list = (answer, type) => (answer && Array.isArray(answer.items) ? answer.items : []).map((item) => ({ id: item.id, name: item.name || item.id, type, project_id: item.project_id }));
  return [...list(motifs, "motif"), ...list(themes, "theme")];
}

/* The item.apply-preset command for the page's apply form over the kept preset id: {target, type, command} or {error}. A motif takes the construction
 * (sentence or period) and the bars; a theme takes neither. */
function applyRequest(apply, presetId, targets) {
  if (text(presetId) === "") {
    return { error: "Keep the preset first, then apply it." };
  }
  const row = (targets || []).find((target) => target.id === apply.target);
  if (!row) {
    return { error: "Choose a motif or a theme to apply it to." };
  }
  const params = { preset: presetId };
  if (text(apply.name) !== "") {
    params.name = text(apply.name);
  }
  if (row.type === "motif") {
    const bars = typed(apply.bars);
    if (!Number.isInteger(bars) || bars < BARS_MIN || bars > BARS_MAX) {
      return { error: `The bars are a whole number from ${BARS_MIN} to ${BARS_MAX}.` };
    }
    params.into = apply.into === "period" ? "period" : "sentence";
    params.bars = bars;
  }
  return { target: row.id, type: row.type, command: commandRequest("item.apply-preset", { target: row.id, params }) };
}

/* The item.compose command of the theme the apply made: a job. */
function composeOptions(themeId) {
  return { target: themeId, params: {} };
}

export default {
  OPERATIONS_MAX,
  BARS_MIN,
  BARS_MAX,
  emptyDraft,
  initialState,
  idOf,
  weightGroups,
  modeOptions,
  contentOf,
  entryOf,
  draftOf,
  rows,
  summaryOf,
  fieldOfPath,
  keepRequest,
  deleteRequest,
  targetRows,
  applyRequest,
  composeOptions,
};
