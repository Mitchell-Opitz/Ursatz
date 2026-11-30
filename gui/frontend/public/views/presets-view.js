import { el as element } from "../core/dom.js";
import { commandResult, queryResult } from "../core/api.js";
import PresetsModel from "../models/presets-model.js";
import VariantTree from "../models/variant-tree.js";
import { buildPicker } from "./variant-tree-view.js";
import { shell } from "./shell-context.js";

/* The Presets page (R-809, R-810, R-813): her transformation presets listed, made, tuned, kept and deleted. A preset is what a variant of a motif is made
 * for (a boss version, a sad version): operations, a mode, a tempo, a register, weights for the theme's rhythm jobs, sounds, chords and climax, and an
 * accompaniment pattern. The entry and its content are the model's (presets-model.js); the workshop and the Composer judge them, and a refusal at
 * /entry/content/<member> marks that field. */

const page = { state: null, presets: [], patterns: [], operations: [], errors: {} };

function say(text, isError) {
  const status = document.getElementById("presets-status");
  if (status) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }
}

function rerender() {
  const host = document.getElementById("presets-page");
  if (host) {
    paint(host);
  }
}

function errorText(data, fallback) {
  return data && typeof data.error === "string" && data.error !== "" ? data.error : fallback;
}

function field(name, label, control) {
  const row = element("label", `lab-field${page.errors[name] ? " field-error" : ""}`);
  row.appendChild(element("span", "lab-label", label));
  row.appendChild(control);
  if (page.errors[name]) {
    row.appendChild(element("span", "presets-field-error error", page.errors[name]));
  }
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

function button(label, onClick, variant) {
  const node = element("button", variant || "", label);
  node.type = "button";
  node.addEventListener("click", onClick);
  return node;
}

/* The presets of the knowledge (knowledge.presets): built-in and hers. */
async function loadPresets() {
  const answer = await queryResult("knowledge.presets", {});
  page.presets = answer.ok && Array.isArray(answer.data.presets) ? answer.data.presets : [];
  if (!answer.ok) {
    say(errorText(answer.data, "The presets could not be read"), true);
  }
  rerender();
}

/* The patterns of the accompaniment (knowledge.patterns) and the Composer's operations: what the editor offers. */
async function loadChoices() {
  const patterns = await queryResult("knowledge.patterns", {});
  page.patterns = patterns.ok && Array.isArray(patterns.data.patterns) ? patterns.data.patterns : [];
  const operations = await queryResult("composer.variant-operations", {});
  page.operations = operations.ok && Array.isArray(operations.data.operations) ? operations.data.operations : [];
  rerender();
}

function select_(id) {
  const listed = page.presets.find((preset) => preset.id === id);
  page.errors = {};
  page.state = { ...page.state, selected: id, draft: listed ? PresetsModel.draftOf(listed) : PresetsModel.emptyDraft() };
  say("");
  rerender();
}

function listBlock() {
  const box = element("div", "patterns-list");
  const table = element("table", "patterns-table");
  const head = element("tr");
  for (const label of ["", "Preset", "Sets", ""]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of PresetsModel.rows({ presets: page.presets })) {
    const tr = element("tr", row.id === page.state.selected ? "patterns-selected" : "");
    const radio = element("input");
    radio.type = "radio";
    radio.name = "preset";
    radio.checked = row.id === page.state.selected;
    radio.addEventListener("change", () => select_(row.id));
    const cell = element("td");
    cell.appendChild(radio);
    tr.appendChild(cell);
    tr.appendChild(element("td", "", row.name));
    tr.appendChild(element("td", "", row.summary));
    tr.appendChild(element("td", "patterns-owner", row.user ? "mine" : "built in"));
    table.appendChild(tr);
  }
  box.appendChild(table);
  box.appendChild(button("New preset", () => select_("")));
  return box;
}

function operationsBlock(draft) {
  const box = element("div", "presets-operations");
  box.appendChild(element("h3", "section-title", `Operations (up to ${PresetsModel.OPERATIONS_MAX})`));
  const note = element("div", "piece-list-status");
  const picker = buildPicker(
    VariantTree.operationGroups(page.operations),
    draft.operations,
    () => {
      if (draft.operations.length > PresetsModel.OPERATIONS_MAX) {
        draft.operations.length = PresetsModel.OPERATIONS_MAX;
        note.textContent = `A preset has at most ${PresetsModel.OPERATIONS_MAX} operations.`;
      }
    },
    [],
  );
  box.append(picker.el, note);
  if (page.errors.operations) {
    box.appendChild(element("div", "presets-field-error error", page.errors.operations));
  }
  return box;
}

function weightsBlock(draft) {
  const box = element("div", "presets-weights");
  box.appendChild(element("h3", "section-title", "Weights (0 to 20; blank leaves the default)"));
  for (const group of PresetsModel.weightGroups()) {
    const section = element("div", "presets-group");
    section.appendChild(element("h4", "", group.title));
    for (const entry of group.keys) {
      const input = textInput(draft.weights[entry.key] || "", String(entry.default), (value) => {
        draft.weights[entry.key] = value;
      });
      input.size = 4;
      input.title = `${entry.min} to ${entry.max}`;
      section.appendChild(field("", entry.label, input));
    }
    box.appendChild(section);
  }
  if (page.errors.weights) {
    box.appendChild(element("div", "presets-field-error error", page.errors.weights));
  }
  return box;
}

function editorBlock() {
  const draft = page.state.draft;
  const box = element("div", "presets-editor");
  box.appendChild(element("h2", "", draft.id ? `Tune ${draft.id}` : "A new preset"));
  box.appendChild(field("name", "Name", textInput(draft.name, "boss", (value) => { draft.name = value; })));
  box.appendChild(operationsBlock(draft));
  box.appendChild(field("mode", "Mode", select(PresetsModel.modeOptions(), draft.mode, (value) => { draft.mode = value; }, "the theme's own")));
  box.appendChild(field("tempo", "Tempo", textInput(draft.tempo, "20 to 400", (value) => { draft.tempo = value; })));
  box.appendChild(field("register", "Register", textInput(draft.register, "-2 to 2", (value) => { draft.register = value; })));
  box.appendChild(weightsBlock(draft));
  const patterns = page.patterns.map((pattern) => ({ value: pattern.id, label: pattern.name || pattern.id }));
  box.appendChild(field("pattern", "Accompaniment pattern", select(patterns, draft.pattern, (value) => { draft.pattern = value; }, "the theme's own")));
  const row = element("div", "lab-row");
  row.appendChild(button("Keep", keep));
  if (draft.id) {
    row.appendChild(button("Delete", remove, "button-danger"));
  }
  box.appendChild(row);
  return box;
}

/* Keeps the draft: knowledge.add for a new preset, knowledge.update for a kept one. */
async function keep() {
  const draft = page.state.draft;
  const request = PresetsModel.keepRequest(draft);
  if (request === null) {
    page.errors = { name: "Name the preset first." };
    say("Name the preset first.", true);
    rerender();
    return;
  }
  page.errors = {};
  const answer = await commandResult(request.name, request.options);
  if (!answer.ok) {
    const where = PresetsModel.fieldOfPath(answer.data && answer.data.path);
    if (where !== "") {
      page.errors[where] = errorText(answer.data, "Refused");
    }
    say(errorText(answer.data, "The preset could not be kept"), true);
    rerender();
    return;
  }
  const id = request.options.params.entry.id;
  page.state = { ...page.state, selected: id, draft: { ...draft, id } };
  say(`Kept as ${id}.`);
  await loadPresets();
}

async function remove() {
  const request = PresetsModel.deleteRequest(page.state.draft.id);
  if (request === null) {
    return;
  }
  const answer = await commandResult(request.name, request.options);
  if (!answer.ok) {
    say(errorText(answer.data, "The preset could not be deleted"), true);
    return;
  }
  page.errors = {};
  page.state = { ...page.state, selected: "", draft: PresetsModel.emptyDraft() };
  say("Deleted.");
  await loadPresets();
}

function paint(host) {
  host.innerHTML = "";
  host.appendChild(listBlock());
  host.appendChild(editorBlock());
}

export async function renderPresetsView() {
  const content = shell().contentEl();
  content.innerHTML = "";
  content.appendChild(element("h1", "view-title", "Presets"));
  const status = element("div", "upload-status");
  status.id = "presets-status";
  status.setAttribute("role", "status");
  content.appendChild(status);
  const host = element("div", "");
  host.id = "presets-page";
  content.appendChild(host);
  if (!page.state) {
    page.state = PresetsModel.initialState();
  }
  paint(host);
  await Promise.all([loadPresets(), loadChoices()]);
}

/* The list follows the knowledge: the shell reloads it when an item changes. */
export async function refreshPresets() {
  if (document.getElementById("presets-page")) {
    await loadPresets();
  }
}
