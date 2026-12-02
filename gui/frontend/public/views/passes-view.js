import { el as element } from "../core/dom.js";
import { commandJobResult, commandResult, fetchJsonResult } from "../core/api.js";
import ApiRequest from "../core/request.js";
import PassesModel from "../models/passes-model.js";
import ThemesModel from "../models/themes-model.js";
import Vocabulary from "../core/vocabulary.js";

/* The Passes panel of a game loop piece (R-849), below the Lines panel: how many times the body plays (No passes, 2, 3 or 4), the energy, a dynamic for
 * each pass, a row for each line of the version with a box for each pass, the intro and the ending, and an octave for each pass. Apply sends lines.passes
 * and composes the piece again at the seed of the version the panel started from; the table below it reports the passes of the version's result: the
 * dynamic, the lines that play and the intensity. The choices are the model's (passes-model.js); the dynamics and the energies are the vocabulary's. */

const OCTAVE_LABELS = { "-1": "Lower", 0: "Same", 1: "Higher" };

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

function checkbox(checked, label, onChange) {
  const node = element("input");
  node.type = "checkbox";
  node.checked = checked;
  node.setAttribute("aria-label", label);
  node.addEventListener("change", () => onChange(node.checked));
  return node;
}

async function readVersionFile(id, version, name) {
  const answer = await fetchJsonResult(ThemesModel.versionFileUrl(id, version, name));
  return answer.ok && answer.data && typeof answer.data === "object" ? answer.data : null;
}

/* The table of the result's passes: pass, dynamic, the lines that play, the intensity as a number and a bar. */
function buildReport(passes) {
  const rows = PassesModel.reportRows(passes);
  if (rows.length === 0) {
    return null;
  }
  const box = element("div", "passes-report");
  const table = element("table", "theme-table passes-table");
  const head = element("tr");
  for (const label of ["Pass", "Dynamic", "Plays", "Intensity"]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of rows) {
    const tr = element("tr");
    for (const cell of [String(row.pass), row.dynamic, row.plays, row.bar === "" ? row.intensity : `${row.intensity} ${row.bar}`]) {
      tr.appendChild(element("td", "", cell));
    }
    table.appendChild(tr);
  }
  box.appendChild(table);
  const holds = PassesModel.holdsText(passes);
  if (holds !== "") {
    box.appendChild(element("div", "piece-list-status passes-holds", holds));
  }
  return box;
}

/* Mounts the panel into host. ctx: {id, item (current_version), data (the item answer: body), rerender()}. Returns {section, apply(), state()}. */
export function mountPassesPanel(host, ctx) {
  const body = (ctx.data && ctx.data.body) || {};
  const request = body.request && typeof body.request === "object" ? body.request : body;
  /* The vocabulary lists the dynamics and the energies by name. */
  const named = (list) => Vocabulary.list(list).map((entry) => ({ value: entry.name, label: entry.label }));
  const known = { dynamics: named("dynamics"), energies: named("passes_energies") };
  const words = { dynamics: known.dynamics.map((entry) => String(entry.value)), energies: known.energies.map((entry) => String(entry.value)) };
  const page = { passes: PassesModel.passesState(request), lines: [], busy: false };
  /* The version's result: its body's (the piece page holds it), else its result.json. */
  const resultOf = async () =>
    body.result && typeof body.result === "object" ? body.result : readVersionFile(ctx.id, ctx.item.current_version, "result.json");
  const section = element("div", "passes-panel");
  section.appendChild(element("h2", "section-title", "Passes"));
  const controls = element("div", "passes-controls");
  const status = element("div", "piece-list-status passes-status");
  status.setAttribute("role", "status");
  const reportHost = element("div", "passes-report-host");
  const applyButton = element("button", "", "Apply");
  applyButton.type = "button";
  const actions = element("div", "upload-controls");
  actions.appendChild(applyButton);
  section.append(controls, actions, status, reportHost);

  function say(text, isError) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }

  /* The rows the table shows: the version's lines, then any row the request names by another word (a role). */
  function rowLines() {
    const ids = new Set(page.lines.map((line) => line.id));
    const extra = page.passes.rows.filter((row) => !ids.has(row.line)).map((row) => ({ id: row.line, name: row.line, role: "" }));
    return page.lines.concat(extra);
  }

  function paintLines() {
    const passes = page.passes;
    const table = element("table", "theme-table passes-lines");
    const head = element("tr");
    head.appendChild(element("th", "", "Line"));
    for (let pass = 1; pass <= passes.count; pass++) {
      head.appendChild(element("th", "", `Pass ${pass}`));
    }
    head.appendChild(element("th", "", "Intro"));
    head.appendChild(element("th", "", "Ending"));
    for (let pass = 1; pass <= passes.count; pass++) {
      head.appendChild(element("th", "", `Octave ${pass}`));
    }
    table.appendChild(head);
    for (const line of rowLines()) {
      const row = PassesModel.rowFor(passes, line.id);
      /* Each change is made on the row the page holds then, so one made after another keeps the first. */
      const update = (make) => {
        page.passes = PassesModel.withRow(page.passes, make(PassesModel.rowFor(page.passes, line.id)));
      };
      const tr = element("tr");
      tr.appendChild(element("td", "", line.name === line.id ? line.id : `${line.name} (${line.id})`));
      row.plays.forEach((on, index) => {
        const cell = element("td");
        cell.appendChild(checkbox(on, `${line.id} plays in pass ${index + 1}`, (value) => update((now) => ({ ...now, plays: now.plays.map((was, at) => (at === index ? value : was)) }))));
        tr.appendChild(cell);
      });
      const intro = element("td");
      intro.appendChild(checkbox(row.intro, `${line.id} plays in the intro`, (value) => update((now) => ({ ...now, intro: value }))));
      const ending = element("td");
      ending.appendChild(checkbox(row.ending, `${line.id} plays in the ending`, (value) => update((now) => ({ ...now, ending: value }))));
      tr.append(intro, ending);
      row.octave.forEach((by, index) => {
        const cell = element("td");
        if (line.role !== "drums") {
          const options = PassesModel.OCTAVES.map((value) => ({ value, label: OCTAVE_LABELS[value] }));
          cell.appendChild(select(options, by, (value) => update((now) => ({ ...now, octave: now.octave.map((was, at) => (at === index ? Number(value) : was)) }))));
        }
        tr.appendChild(cell);
      });
      table.appendChild(tr);
    }
    return table;
  }

  function paint() {
    const passes = page.passes;
    controls.innerHTML = "";
    const countOptions = PassesModel.COUNTS.filter((count) => count > 0).map((count) => ({ value: count, label: String(count) }));
    controls.appendChild(
      field("Passes", select(countOptions, passes.count === 0 ? "" : passes.count, (value) => { page.passes = PassesModel.withCount(page.passes, Number(value) || 0); paint(); }, "No passes")),
    );
    if (passes.count === 0) {
      return;
    }
    controls.appendChild(field("Energy", select(known.energies, passes.energy, (value) => { page.passes.energy = value; paint(); })));
    if (passes.energy === "peak") {
      const peaks = Array.from({ length: passes.count }, (_, index) => ({ value: index + 1, label: `Pass ${index + 1}` }));
      controls.appendChild(field("Peak", select(peaks, passes.peak, (value) => { page.passes.peak = value; }, "Choose")));
    }
    const dynamics = element("div", "lab-row passes-dynamics");
    passes.dynamics.forEach((word, index) => {
      dynamics.appendChild(field(`Dynamic ${index + 1}`, select(known.dynamics, word, (value) => { page.passes.dynamics[index] = value; }, "Default")));
    });
    controls.appendChild(dynamics);
    controls.appendChild(paintLines());
  }

  /* Sets the version the page holds of the item to the one a command made, so the next command is made against it. */
  function rememberVersion(answer) {
    if (answer && answer.data && Number.isInteger(answer.data.version)) {
      ApiRequest.rememberVersions({ id: ctx.id, current_version: answer.data.version });
    }
  }

  /* lines.passes, then item.compose at the seed of the version the panel started from; the page is drawn again with the new version. */
  async function apply() {
    if (page.busy) {
      return;
    }
    const wrong = PassesModel.problem(page.passes, words);
    if (wrong !== "") {
      say(wrong, true);
      return;
    }
    page.busy = true;
    applyButton.disabled = true;
    say("Applying...");
    const result = await resultOf();
    const seed = result && Number.isInteger(result.seed) ? result.seed : null;
    let failure = null;
    const answer = await commandResult("lines.passes", { target: ctx.id, params: PassesModel.passesParams(page.passes) });
    if (answer.ok) {
      rememberVersion(answer);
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

  async function showReport() {
    const result = await resultOf();
    reportHost.innerHTML = "";
    const summary = result && typeof result.summary === "object" ? result.summary : null;
    const report = buildReport(summary ? summary.passes : null);
    if (report) {
      reportHost.appendChild(report);
    }
  }

  async function showLines() {
    const realization = await readVersionFile(ctx.id, ctx.item.current_version, "realization.json");
    page.lines = PassesModel.lineChoices(realization);
    paint();
  }

  paint();
  showLines();
  showReport();
  host.appendChild(section);
  return { section, apply, state: () => page };
}

export default { mountPassesPanel };
