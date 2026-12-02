import { el as element } from "../core/dom.js";
import { commandJobResult, commandResult, fetchJsonResult, queryResult } from "../core/api.js";
import ApiRequest from "../core/request.js";
import LinesModel from "../models/lines-model.js";
import ThemesModel from "../models/themes-model.js";

/* The Lines and instruments panel of the theme page (R-825), below the score: the harmony line, the counter-melody, the drums, the accompaniment
 * layers and the arrangement (an ensemble, or parts and the lines each plays), with Apply and a table of the version's parts and lines. Apply sends
 * lines.set and lines.arrange, then composes the theme again at the seed of the version it started from, so the melody stays. The requests are the model's
 * (lines-model.js); the grooves, ensembles, instruments and layer patterns are the knowledge's. */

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

const SIDE_OPTIONS = [{ value: "below", label: "Below the melody" }, { value: "above", label: "Above the melody" }];
const PREFER_OPTIONS = [{ value: "thirds", label: "Thirds" }, { value: "sixths", label: "Sixths" }];
const LAYER_OPTIONS = LinesModel.LAYERS.map((layer) => ({ value: layer, label: layer }));
const MODE_OPTIONS = [{ value: "none", label: "One piano" }, { value: "ensemble", label: "An ensemble" }, { value: "parts", label: "Parts of my own" }];

/* The knowledge the controls are filled from: grooves and ensembles and instruments (knowledge.find) and the layer patterns (knowledge.patterns). */
async function loadKnowledge() {
  const [patterns, instruments] = await Promise.all([
    queryResult("knowledge.patterns", {}),
    queryResult("knowledge.find", { words: "instrument", kind: "instrument" }),
  ]);
  const grooves = await queryResult("knowledge.find", { words: "pattern", kind: "pattern" });
  const entries = (answer) => (answer && answer.ok && answer.data && Array.isArray(answer.data.entries) ? answer.data.entries : []);
  const layerPatterns = patterns && patterns.ok && patterns.data && Array.isArray(patterns.data.patterns) ? patterns.data.patterns : [];
  return {
    grooves: LinesModel.grooveOptions(entries(grooves)),
    ensembles: LinesModel.ensembleOptions(entries(instruments)),
    instruments: entries(instruments)
      .filter((entry) => entry.subtype !== "ensemble")
      .map((entry) => ({ value: entry.id, label: entry.name || entry.id })),
    patterns: layerPatterns.map((pattern) => ({ value: pattern.id, label: pattern.name || pattern.id })),
  };
}

/* The piano group (R-837): a checkbox "Playable piano" and, when it is on, the hands and the pedal. `keyboard` is the model's state ({use, hands, pedal}); it is
 * changed in place and onChange() runs after each change. */
function buildPianoGroup(keyboard, onChange) {
  const group = element("div", "lab-row lines-piano");
  const label = element("label", "lab-field");
  const box = element("input");
  box.type = "checkbox";
  box.checked = Boolean(keyboard.use);
  box.addEventListener("change", () => {
    keyboard.use = box.checked;
    if (keyboard.use) {
      keyboard.hands = keyboard.hands || "fit";
      keyboard.pedal = keyboard.pedal || "pattern";
    }
    onChange();
  });
  label.append(box, element("span", "lab-label", "Playable piano"));
  group.appendChild(label);
  if (keyboard.use) {
    group.appendChild(field("Hands", select(LinesModel.HANDS, keyboard.hands, (value) => { keyboard.hands = value; })));
    group.appendChild(field("Pedal", select(LinesModel.PEDALS, keyboard.pedal, (value) => { keyboard.pedal = value; })));
  }
  return group;
}

/* The findings of a version's result (R-833): each message in a list, "No playability problems" when there are none; nothing for a result with no
 * `playability` member (its request has no keyboard). */
function buildPlayability(result) {
  const messages = LinesModel.playabilityMessages(result);
  if (messages === null) {
    return null;
  }
  const box = element("div", "lines-playability");
  if (messages.length === 0) {
    box.appendChild(element("div", "piece-list-status", "No playability problems"));
    return box;
  }
  const list = element("ul", "lines-findings");
  for (const message of messages) {
    list.appendChild(element("li", "", message));
  }
  box.appendChild(list);
  return box;
}

/* A version file read as JSON: the document, or null when the version has none. */
async function readVersionFile(id, version, name) {
  const answer = await fetchJsonResult(ThemesModel.versionFileUrl(id, version, name));
  return answer.ok && answer.data && typeof answer.data === "object" ? answer.data : null;
}

/* The table of a version's parts: each with its instrument and the lines it plays. */
function buildPartsTable(rows) {
  const table = element("table", "theme-table lines-parts");
  const head = element("tr");
  for (const label of ["Part", "Instrument", "Program", "Lines"]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of rows) {
    const tr = element("tr");
    const lines = row.lines.map((line) => (line.name && line.name !== line.id ? `${line.name} (${line.role})` : line.role)).join(", ");
    for (const cell of [row.name || row.id, row.instrument, String(row.program), lines]) {
      tr.appendChild(element("td", "", cell));
    }
    table.appendChild(tr);
  }
  return table;
}

/* Mounts the panel into host. ctx: {id, item (current_version), data (the item answer: body), rerender()}. Returns {section, apply(), state()}. */
export function mountLinesPanel(host, ctx) {
  const body = (ctx.data && ctx.data.body) || {};
  const request = body.request && typeof body.request === "object" ? body.request : body;
  const page = { lines: LinesModel.linesState(request), choice: LinesModel.arrangeChoice(request), keyboard: LinesModel.keyboardState(request), knowledge: null, busy: false };
  /* The version's result: its body's (the piece page holds it), else its result.json. */
  const resultOf = async () =>
    body.result && typeof body.result === "object" ? body.result : readVersionFile(ctx.id, ctx.item.current_version, "result.json");
  const section = element("div", "lines-panel");
  section.appendChild(element("h2", "section-title", "Lines and instruments"));
  const controls = element("div", "lines-controls");
  const status = element("div", "piece-list-status lines-status");
  status.setAttribute("role", "status");
  const partsHost = element("div", "lines-parts-host");
  const playHost = element("div", "lines-playability-host");
  const applyButton = element("button", "", "Apply");
  applyButton.type = "button";
  const actions = element("div", "upload-controls");
  actions.appendChild(applyButton);
  section.append(controls, actions, status, partsHost, playHost);

  function say(text, isError) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }

  function paint() {
    const known = page.knowledge || { grooves: [], ensembles: [], instruments: [], patterns: [] };
    controls.innerHTML = "";
    const lines = page.lines;
    const harmony = element("div", "lab-row");
    harmony.appendChild(field("Harmony line", select(SIDE_OPTIONS, lines.harmony.side, (value) => { lines.harmony.side = value; paint(); }, "Off")));
    if (lines.harmony.side !== "") {
      harmony.appendChild(field("Prefers", select(PREFER_OPTIONS, lines.harmony.prefer, (value) => { lines.harmony.prefer = value; })));
      harmony.appendChild(field("Break in", textInput(lines.harmony.breaks, "cadence 3 7", (value) => { lines.harmony.breaks = value; })));
    }
    controls.appendChild(harmony);
    controls.appendChild(field("Counter-melody", select(SIDE_OPTIONS, lines.counter, (value) => { lines.counter = value; }, "Off")));
    controls.appendChild(field("Drums", select(known.grooves, lines.drums, (value) => { lines.drums = value; }, "None")));
    const layers = element("div", "lines-layers");
    layers.appendChild(element("span", "lab-label", "Accompaniment layers"));
    lines.layers.forEach((layer, index) => {
      const row = element("div", "lab-row");
      row.appendChild(select(known.patterns, layer.pattern, (value) => { layer.pattern = value; }, "Pattern"));
      row.appendChild(select(LAYER_OPTIONS, layer.layer, (value) => { layer.layer = value; }, "Its own layer"));
      const remove = element("button", "", "Remove");
      remove.type = "button";
      remove.addEventListener("click", () => { lines.layers.splice(index, 1); paint(); });
      row.appendChild(remove);
      layers.appendChild(row);
    });
    if (lines.layers.length < LinesModel.MAX_LAYERS) {
      const add = element("button", "", "Add layer");
      add.type = "button";
      add.addEventListener("click", () => { lines.layers.push({ pattern: "", layer: "" }); paint(); });
      layers.appendChild(add);
    }
    controls.appendChild(layers);

    const choice = page.choice;
    controls.appendChild(field("Played by", select(MODE_OPTIONS, choice.mode, (value) => { choice.mode = value; paint(); })));
    if (choice.mode === "ensemble") {
      controls.appendChild(field("Ensemble", select(known.ensembles, choice.ensemble, (value) => { choice.ensemble = value; }, "Choose")));
    }
    if (choice.mode === "parts") {
      choice.parts.forEach((part, index) => {
        const row = element("div", "lab-row");
        row.appendChild(textInput(part.id, "id (trumpets)", (value) => { part.id = value; }));
        row.appendChild(select(known.instruments, part.instrument, (value) => { part.instrument = value; }, "Instrument"));
        row.appendChild(textInput(part.lines, "melody harmony-line", (value) => { part.lines = value; }));
        const remove = element("button", "", "Remove");
        remove.type = "button";
        remove.addEventListener("click", () => { choice.parts.splice(index, 1); paint(); });
        row.appendChild(remove);
        controls.appendChild(row);
      });
      const add = element("button", "", "Add part");
      add.type = "button";
      add.addEventListener("click", () => { choice.parts.push({ id: "", instrument: "", lines: "" }); paint(); });
      controls.appendChild(add);
    }
    controls.appendChild(buildPianoGroup(page.keyboard, paint));
  }

  /* Sets the version the page holds of the item to the one a command made, so the next command is made against it. */
  function rememberVersion(answer) {
    if (answer && answer.data && Number.isInteger(answer.data.version)) {
      ApiRequest.rememberVersions({ id: ctx.id, current_version: answer.data.version });
    }
  }

  /* lines.set, lines.arrange, then item.compose at the seed of the version the panel started from; the page is drawn again with the new version. */
  async function apply() {
    if (page.busy) {
      return;
    }
    page.busy = true;
    applyButton.disabled = true;
    say("Applying...");
    const result = await resultOf();
    const seed = result && Number.isInteger(result.seed) ? result.seed : null;
    const lines = LinesModel.linesRequest(page.lines);
    const steps = [
      ["lines.set", lines ? { lines } : {}],
      ["lines.arrange", LinesModel.arrangeParams(page.choice)],
      ["lines.keyboard", LinesModel.keyboardParams(page.keyboard)],
    ];
    let failure = null;
    for (const [name, params] of steps) {
      const answer = await commandResult(name, { target: ctx.id, params });
      if (!answer.ok) {
        failure = answer;
        break;
      }
      rememberVersion(answer);
    }
    if (!failure) {
      const composed = await commandJobResult("item.compose", { target: ctx.id, params: seed === null ? {} : { seed } });
      failure = composed.ok ? null : composed;
    }
    page.busy = false;
    applyButton.disabled = false;
    if (failure) {
      const data = failure.data || {};
      say(`${data.error || "The change could not be made"}${data.path ? ` at ${data.path}` : ""}`, true);
      return;
    }
    say("Applied.");
    ctx.rerender();
  }
  applyButton.addEventListener("click", () => apply());

  async function showParts() {
    const realization = await readVersionFile(ctx.id, ctx.item.current_version, "realization.json");
    partsHost.innerHTML = "";
    const rows = LinesModel.partRows(realization);
    partsHost.appendChild(rows.length > 0 ? buildPartsTable(rows) : element("div", "piece-list-status", "This version has no parts yet: compose it."));
  }

  async function showPlayability() {
    const result = await resultOf();
    playHost.innerHTML = "";
    const list = buildPlayability(result);
    if (list) {
      playHost.appendChild(list);
    }
  }

  paint();
  loadKnowledge().then((knowledge) => {
    page.knowledge = knowledge;
    paint();
  });
  showParts();
  showPlayability();
  host.appendChild(section);
  return { section, apply, state: () => page };
}

/* The piano panel of the piece page (R-837): the piano group, Apply (lines.keyboard, then item.compose at the seed of the version the panel started from) and
 * the findings of the version's result. ctx: {id, item (current_version), data (the item answer: body), rerender()}. Returns {section, apply(), state()}. */
export function mountPianoPanel(host, ctx) {
  const body = (ctx.data && ctx.data.body) || {};
  const request = body.request && typeof body.request === "object" ? body.request : body;
  const page = { keyboard: LinesModel.keyboardState(request), busy: false };
  /* The version's result: its body's (the piece page holds it), else its result.json. */
  const resultOf = async () =>
    body.result && typeof body.result === "object" ? body.result : readVersionFile(ctx.id, ctx.item.current_version, "result.json");
  const section = element("div", "lines-panel piano-panel");
  section.appendChild(element("h2", "section-title", "Piano"));
  const controls = element("div", "lines-controls");
  const status = element("div", "piece-list-status lines-status");
  status.setAttribute("role", "status");
  const playHost = element("div", "lines-playability-host");
  const applyButton = element("button", "", "Apply");
  applyButton.type = "button";
  const actions = element("div", "upload-controls");
  actions.appendChild(applyButton);
  section.append(controls, actions, status, playHost);

  function say(text, isError) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }

  function paint() {
    controls.innerHTML = "";
    controls.appendChild(buildPianoGroup(page.keyboard, paint));
  }

  async function apply() {
    if (page.busy) {
      return;
    }
    page.busy = true;
    applyButton.disabled = true;
    say("Applying...");
    const result = await resultOf();
    const seed = result && Number.isInteger(result.seed) ? result.seed : null;
    let failure = null;
    const answer = await commandResult("lines.keyboard", { target: ctx.id, params: LinesModel.keyboardParams(page.keyboard) });
    if (answer.ok) {
      if (answer.data && Number.isInteger(answer.data.version)) {
        ApiRequest.rememberVersions({ id: ctx.id, current_version: answer.data.version });
      }
      const composed = await commandJobResult("item.compose", { target: ctx.id, params: seed === null ? {} : { seed } });
      failure = composed.ok ? null : composed;
    } else {
      failure = answer;
    }
    page.busy = false;
    applyButton.disabled = false;
    if (failure) {
      const data = failure.data || {};
      say(`${data.error || "The change could not be made"}${data.path ? ` at ${data.path}` : ""}`, true);
      return;
    }
    say("Applied.");
    ctx.rerender();
  }
  applyButton.addEventListener("click", () => apply());

  paint();
  resultOf().then((result) => {
    const list = buildPlayability(result);
    if (list) {
      playHost.appendChild(list);
    }
  });
  host.appendChild(section);
  return { section, apply, state: () => page };
}

export default { mountLinesPanel, mountPianoPanel };
