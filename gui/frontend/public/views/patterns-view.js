import { el as element } from "../core/dom.js";
import { commandResult, queryResult } from "../core/api.js";
import HarmonyLabModel from "../models/harmony-lab-model.js";
import PatternsModel from "../models/patterns-model.js";
import ScoreWorkspace from "../score/score-workspace.js";
import { shell } from "./shell-context.js";

/* The Patterns page (R-793): the accompaniment patterns of the knowledge with their layer and character (a filter by layer), Hear one under a
 * progression through composer.progression (the score and playback go to the score workspace as in the Harmony Lab), Extract one from a library piece
 * (knowledge.extract) and Keep it as hers (knowledge.add). The requests and the checks are the model's (patterns-model.js); the music is the Composer's. */

/* What draws the score and plays it: the score workspace, or a test double (setPatternsScore). */
let mounter = (host, options) => ScoreWorkspace.mount(host, options);

export function setPatternsScore(fn) {
  mounter = fn;
}

const page = { state: null, patterns: [], pieces: [], blobUrls: [], workspace: null };

function say(text, isError) {
  const status = document.getElementById("patterns-status");
  if (status) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }
}

function rerender() {
  const host = document.getElementById("patterns-page");
  if (host) {
    paint(host);
  }
}

function change(changes) {
  page.state = { ...page.state, ...changes };
  rerender();
}

function changeForm(changes) {
  page.state = { ...page.state, extract: { ...page.state.extract, ...changes } };
}

function select(options, value, onChange, placeholder) {
  const node = element("select");
  if (placeholder !== undefined) {
    const blank = element("option", "", placeholder);
    blank.value = "";
    node.appendChild(blank);
  }
  for (const option of options) {
    const item = element("option", "", String(option.label));
    item.value = String(option.value);
    node.appendChild(item);
  }
  node.value = String(value === undefined || value === null ? "" : value);
  node.addEventListener("change", () => onChange(node.value));
  return node;
}

function field(label, control) {
  const row = element("label", "lab-field");
  row.appendChild(element("span", "lab-label", label));
  row.appendChild(control);
  return row;
}

function textInput(value, placeholder, onChange) {
  const node = element("input");
  node.type = "text";
  node.value = value;
  node.placeholder = placeholder;
  node.addEventListener("change", () => onChange(node.value));
  return node;
}

/* The patterns of the knowledge (knowledge.patterns): built-in and hers. */
async function loadPatterns() {
  const answer = await queryResult("knowledge.patterns", {});
  page.patterns = answer.ok && Array.isArray(answer.data.patterns) ? answer.data.patterns : [];
  if (!answer.ok) {
    say(PatternsModel.errorText(answer.data, "The patterns could not be read"), true);
  }
  rerender();
}

/* The pieces of the Library to extract from (library.list). */
async function loadPieces() {
  const answer = await queryResult("library.list", {});
  page.pieces = answer.ok && Array.isArray(answer.data.pieces) ? answer.data.pieces : [];
  rerender();
}

function revokeBlobs() {
  if (page.workspace) {
    page.workspace.destroy();
    page.workspace = null;
  }
  for (const url of page.blobUrls) {
    URL.revokeObjectURL(url);
  }
  page.blobUrls = [];
}

function mountScore(host, answer, title) {
  revokeBlobs();
  host.innerHTML = "";
  const xml = URL.createObjectURL(new Blob([answer.musicxml], { type: "application/xml" }));
  const playback = URL.createObjectURL(new Blob([JSON.stringify(answer.playback)], { type: "application/json" }));
  page.blobUrls = [xml, playback];
  page.workspace = mounter(host, { title, subtitle: "accompaniment pattern", musicxmlUrl: xml, playbackUrl: playback });
}

async function hear() {
  const request = PatternsModel.hearRequest(page.state);
  if (request === null) {
    say("Choose a pattern and type a progression (1 to 8 chords) first.", true);
    return;
  }
  say("Writing...");
  const answer = await queryResult("composer.progression", request);
  if (!answer.ok) {
    say(PatternsModel.errorText(answer.data, "The pattern could not be written"), true);
    return;
  }
  say("");
  mountScore(document.getElementById("patterns-score"), answer.data, page.state.selected);
}

async function extract() {
  const made = PatternsModel.extractParams(page.state.extract);
  if (made.error) {
    say(made.error, true);
    return;
  }
  say("Reading the piece...");
  const answer = await queryResult("knowledge.extract", made.params);
  if (!answer.ok) {
    say(PatternsModel.errorText(answer.data, "The pattern could not be extracted"), true);
    return;
  }
  say("");
  change({ entry: answer.data.entry });
}

async function keep() {
  if (!page.state.entry) {
    say("Extract a pattern first.", true);
    return;
  }
  const answer = await commandResult("knowledge.add", PatternsModel.keepOptions(page.state.entry));
  if (!answer.ok) {
    say(PatternsModel.errorText(answer.data, "The pattern could not be kept"), true);
    return;
  }
  say(`Kept as ${page.state.entry.id}.`);
  change({ entry: null });
  await loadPatterns();
}

function listBlock(state) {
  const box = element("div", "patterns-list");
  const filter = select(PatternsModel.LAYERS.map((layer) => ({ value: layer, label: layer })), state.layer, (value) => change({ layer: value }), "all layers");
  box.appendChild(field("Layer", filter));
  const table = element("table", "patterns-table");
  const head = element("tr");
  for (const label of ["", "Pattern", "Layer", "Character", ""]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of PatternsModel.rows({ patterns: page.patterns }, state.layer)) {
    const tr = element("tr", row.id === state.selected ? "patterns-selected" : "");
    const radio = element("input");
    radio.type = "radio";
    radio.name = "pattern";
    radio.checked = row.id === state.selected;
    radio.addEventListener("change", () => change({ selected: row.id }));
    const cell = element("td");
    cell.appendChild(radio);
    tr.appendChild(cell);
    tr.appendChild(element("td", "", row.name));
    tr.appendChild(element("td", "", row.layer));
    tr.appendChild(element("td", "", row.words));
    tr.appendChild(element("td", "patterns-owner", row.user ? "mine" : "built in"));
    table.appendChild(tr);
  }
  box.appendChild(table);
  return box;
}

function hearBlock(state) {
  const box = element("div", "lab-row");
  const material = HarmonyLabModel.tonicChoices(state.material);
  box.appendChild(field("Key", select(material, state.tonic, (value) => change({ tonic: Number(value) }))));
  box.appendChild(field("Progression", textInput(state.progression, PatternsModel.PROGRESSION, (value) => { page.state = { ...page.state, progression: value }; })));
  const button = element("button", "", "Hear");
  button.type = "button";
  button.addEventListener("click", hear);
  box.appendChild(button);
  return box;
}

function extractBlock(state) {
  const box = element("div", "patterns-extract");
  box.appendChild(element("h2", "", "Extract from a library piece"));
  const form = state.extract;
  const row = element("div", "lab-row");
  row.appendChild(field("Piece", select(page.pieces.map((piece) => ({ value: piece.id, label: piece.filename || piece.id })), form.piece, (value) => changeForm({ piece: value }), "choose a piece")));
  row.appendChild(field("Part", textInput(form.part, "0", (value) => changeForm({ part: value }))));
  row.appendChild(field("Staff", textInput(form.staff, "all", (value) => changeForm({ staff: value }))));
  row.appendChild(field("Bars", textInput(form.bars, "2-5", (value) => changeForm({ bars: value }))));
  row.appendChild(field("Name", textInput(form.name, "left-hand", (value) => changeForm({ name: value }))));
  row.appendChild(field("Layer", select(PatternsModel.LAYERS.map((layer) => ({ value: layer, label: layer })), form.layer, (value) => changeForm({ layer: value }), "guess")));
  const go = element("button", "", "Extract");
  go.type = "button";
  go.addEventListener("click", extract);
  row.appendChild(go);
  box.appendChild(row);
  if (state.entry) {
    const shown = element("div", "patterns-entry");
    shown.appendChild(element("div", "", `${state.entry.id}: ${state.entry.content.grid} grid, layer ${state.entry.content.layer}`));
    shown.appendChild(element("div", "patterns-steps", PatternsModel.stepsText(state.entry)));
    const save = element("button", "", "Keep");
    save.type = "button";
    save.addEventListener("click", keep);
    shown.appendChild(save);
    box.appendChild(shown);
  }
  return box;
}

function paint(host) {
  host.innerHTML = "";
  host.appendChild(listBlock(page.state));
  host.appendChild(hearBlock(page.state));
  host.appendChild(extractBlock(page.state));
}

export async function renderPatternsView() {
  const content = shell().contentEl();
  content.innerHTML = "";
  content.appendChild(element("h1", "view-title", "Patterns"));
  const status = element("div", "upload-status");
  status.id = "patterns-status";
  status.setAttribute("role", "status");
  content.appendChild(status);
  const host = element("div", "");
  host.id = "patterns-page";
  content.appendChild(host);
  const score = element("div", "");
  score.id = "patterns-score";
  content.appendChild(score);
  if (!page.state) {
    page.state = PatternsModel.initialState();
  }
  paint(host);
  await Promise.all([loadPatterns(), loadPieces()]);
}

/* The list follows the knowledge: the shell reloads it when an item changes. */
export async function refreshPatterns() {
  if (document.getElementById("patterns-page")) {
    await loadPatterns();
  }
}
