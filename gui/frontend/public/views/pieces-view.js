import MaterialsModel from "../models/materials-model.js";
import { el as element } from "../core/dom.js";
import PiecesModel from "../models/pieces-model.js";
import ThemesModel from "../models/themes-model.js";
import Vocabulary from "../core/vocabulary.js";
import { attachFormValidation, buildMaterialExport, materialsState, sendMaterialsRequest } from "./materials-common.js";
import { buildConstructionBlock, buildThemeAccompanimentSection, buildThemeBriefSection, buildThemeMotifPicker, buildThemePoolSection, themeButton, themeFacts, themeField, themeInput, themeMountScore, themeSelect } from "./themes-view.js";
import { shell } from "./shell-context.js";
import { buildSettingsSection } from "./settings-panel.js";
import { queryResult } from "../core/api.js";
import { mountLinesPanel } from "./lines-view.js";
import { mountPassesPanel } from "./passes-view.js";

/* The Pieces view's editor (P17, R-169, R-174): the header, the structure strip and the section editor of a piece,
 * mounted in the piece detail of materials-view.js. Pure parts are in pieces-model.js; the field builders
 * (themeField, themeSelect, themeInput, themeButton) come from themes-view.js, element,
 * sendMaterialsRequest and renderMaterialsDetail from materials-view.js. */

const PIECE_PICKUP_LIST = "piece-pickup-values";

/* One lane of the strip: its label, a spacer to the first section and a block for each section, wide by its beats. */
function pieceLane(part, entries, total, state, selected, onSelect, onAdd) {
  const lane = element("div", "piece-lane");
  lane.appendChild(element("div", "piece-lane-label", part.label));
  const track = element("div", "piece-lane-track");
  if (entries.length > 0) {
    const spacer = element("div", "piece-lane-spacer");
    spacer.style.flex = `0 0 ${(entries[0].start / total) * 100}%`;
    track.appendChild(spacer);
  }
  for (const entry of entries) {
    const label = `${entry.letter || entry.id} · ${PiecesModel.beatsLabel(entry.beats, state.meter)}`;
    const block = themeButton(label, () => onSelect(entry.id));
    block.classList.add("piece-block");
    block.classList.toggle("selected", entry.id === selected);
    block.classList.toggle("connecting", entry.connecting === true);
    block.title = label;
    block.style.flex = `0 0 ${(entry.beats / total) * 100}%`;
    track.appendChild(block);
  }
  const add = themeButton("Add section", () => onAdd(part.value));
  add.classList.add("piece-lane-add");
  lane.append(track, add);
  return lane;
}

/* The read-only strip of a sized form at its size: a block per section wide by its bars, then a table of what the Composer
 * plans for each section (role, length, beginning and ending, cadence, keys, what it returns to, the slots and their ideas). */
function pieceSizedStrip(form, bars, count) {
  const parts = PiecesModel.performedParts(form);
  if (parts.length === 0) {
    return pieceSectionStrip(PiecesModel.sectionsOf(form, bars, count));
  }
  /* A compound form (R-485): the sections of each part under a heading; a part that plays another again has none. */
  const box = element("div");
  for (const part of parts) {
    box.appendChild(element("h3", "section-title", `${part.name}: ${part.text}`));
    const partForm = part.form ? PiecesModel.formOf(part.form) : null;
    if (partForm) {
      box.appendChild(pieceSectionStrip(PiecesModel.sectionsOf(partForm, bars, count)));
    }
  }
  return box;
}

/* The blocks and the table of the Composer's planned sections of a sized form (or of one part of a compound form). */
function pieceSectionStrip(sections) {
  const box = element("div");
  if (sections.length === 0) {
    box.appendChild(element("div", "piece-list-status", "The Composer has no sections for this size."));
    return box;
  }
  const lengthOf = (section) => (Number.isFinite(section.bars) ? `${section.bars} bars` : Number.isFinite(section.beats) ? `${section.beats} beats` : "");
  const total = Math.max(1, sections.reduce((sum, section) => sum + (Number.isFinite(section.bars) ? section.bars : 0), 0));
  const track = element("div", "piece-lane-track");
  for (const section of sections) {
    const halves = PiecesModel.sectionConstruction(section).halves;
    const label = `${section.letter} · ${lengthOf(section)}${halves ? ` · ${halves}` : ""}`;
    const block = element("div", "piece-block", label);
    block.title = `${section.role ? section.role.label : ""} ${label}`.trim();
    block.style.flex = `0 0 ${((Number.isFinite(section.bars) ? section.bars : 0) / total) * 100}%`;
    track.appendChild(block);
  }
  const lane = element("div", "piece-lane");
  lane.appendChild(track);
  box.appendChild(lane);
  /* The Construction column is there only when a section has one. */
  const constructions = sections.map((section) => PiecesModel.sectionConstruction(section).text);
  const withConstruction = constructions.some((text) => text !== "");
  /* The Figure column (P50) is there only when a section has a figure. */
  const figures = sections.map((section) => (section.labels ? section.labels.figure : ""));
  const withFigure = figures.some((text) => text !== "");
  box.appendChild(
    pieceTable(
      ["Section", "Role", "Length", "Beginning", "Ending", "Cadence", "Keys", "Harmony", "Returns", "Slots", ...(withFigure ? ["Figure"] : []), ...(withConstruction ? ["Construction"] : [])],
      sections.map((section, at) => [
        section.letter,
        section.labels.role,
        lengthOf(section),
        section.beginning ? section.beginning.label : "",
        section.ending ? section.ending.label : "",
        section.cadence ? section.cadence.label : "",
        section.labels.keys,
        section.pedal ? section.pedal.label : "",
        section.labels.return,
        (Array.isArray(section.slots) ? section.slots : []).map((slot) => `${slot.slot}: ${slot.ideas.join(", ")}`).join("; "),
        ...(withFigure ? [figures[at]] : []),
        ...(withConstruction ? [constructions[at]] : []),
      ]),
    ),
  );
  return box;
}

/*
 * A picker of one composed theme version: a name search, the theme, its composed versions and a line with its form.
 * options: {items(), onChange({item_id, version, beats} | null) for a pick the user made, onInfo({item_id, version,
 * beats}) for every theme version now shown}. Returns {el, setValue({item_id, version})}.
 */
function buildPieceThemePicker(options) {
  const el = element("div", "theme-motif-picker");
  const controls = element("div", "upload-controls");
  const query = themeInput("Search themes by name");
  const choice = element("select", "materials-use-choice");
  const versionSelect = element("select");
  const infoEl = element("div", "piece-list-status");
  let bodies = {};
  let loading = 0;

  function fillChoices(keep) {
    const found = MaterialsModel.pickerItems(options.items(), materialsState.projects, { query: query.value, type: "theme" });
    choice.innerHTML = "";
    const blank = element("option", "", found.length === 0 ? "No themes" : "Choose a theme");
    blank.value = "";
    choice.appendChild(blank);
    for (const item of found) {
      const option = element("option", "", item.label);
      option.value = item.id;
      choice.appendChild(option);
    }
    choice.value = keep && found.some((item) => item.id === keep) ? keep : "";
  }

  function show(text, isError) {
    infoEl.textContent = text;
    infoEl.classList.toggle("error", Boolean(isError));
  }

  /* Shows the picked version: its form and length. announce: the pick came from the user. */
  function showVersion(itemId, number, announce) {
    const body = bodies[number];
    const beats = PiecesModel.themeLengthBeats(body);
    const value = { item_id: itemId, version: Number(number), beats };
    show(PiecesModel.themeFormText(body));
    options.onInfo(value);
    if (announce) {
      options.onChange(value);
    }
  }

  /* Loads the composed versions of a theme and picks `wanted` (else the newest). */
  async function loadVersions(itemId, wanted, announce) {
    const ticket = ++loading;
    versionSelect.innerHTML = "";
    bodies = {};
    const answer = await sendMaterialsRequest(MaterialsModel.buildItemGetRequest(itemId));
    if (ticket !== loading) {
      return;
    }
    if (!answer.ok) {
      show(MaterialsModel.errorText(answer.data, "Could not load the theme"), true);
      return;
    }
    for (const row of MaterialsModel.versionRows(answer.data.item)) {
      const got = await sendMaterialsRequest(MaterialsModel.buildVersionGetRequest(itemId, row.number));
      if (ticket !== loading) {
        return;
      }
      if (got.ok && PiecesModel.themeComposed(got.data.body)) {
        bodies[row.number] = got.data.body;
        const option = element("option", "", row.current ? `v${row.number} (current)` : `v${row.number}`);
        option.value = String(row.number);
        versionSelect.appendChild(option);
      }
    }
    if (versionSelect.options.length === 0) {
      show("This theme has no composed version. Compose it first.", true);
      if (announce) {
        options.onChange(null);
      }
      return;
    }
    versionSelect.value = bodies[wanted] ? String(wanted) : versionSelect.options[0].value;
    showVersion(itemId, versionSelect.value, announce);
  }

  query.addEventListener("input", () => fillChoices(choice.value));
  choice.addEventListener("change", () => {
    if (!choice.value) {
      versionSelect.innerHTML = "";
      show("");
      options.onChange(null);
      return;
    }
    loadVersions(choice.value, 0, true);
  });
  versionSelect.addEventListener("change", () => showVersion(choice.value, versionSelect.value, true));
  controls.append(query, choice, versionSelect);
  el.append(controls, infoEl);
  fillChoices("");

  /* Shows a stored value without announcing it. */
  async function setValue(value) {
    if (!value || !value.item_id) {
      return;
    }
    if (!options.items().some((item) => item.id === value.item_id)) {
      show(`Theme ${value.item_id} not found.`, true);
      return;
    }
    query.value = "";
    fillChoices(value.item_id);
    await loadVersions(value.item_id, value.version, false);
  }
  return { el, setValue };
}

/* The fill a new kind starts with. `current` is the section's fill: a blueprint fill starts from its blueprint (null when it has none, which the Composer
 * refuses at the section's field), and a motif or blueprint fill passes its motif on to the other (the workshop's section.set does the same, R-811). */
function pieceNewFill(kind, current) {
  const was = current && typeof current === "object" ? current : {};
  const motive = (fill) => (typeof was.item_id === "string" && was.item_id !== "" && (was.kind === "motif" || was.kind === "blueprint") ? { ...fill, item_id: was.item_id, version: was.version } : fill);
  switch (kind) {
    case "motif":
      return motive({ kind, item_id: "", version: 0, into: Vocabulary.defaults().theme.into, hybrid: "presentation+continuation" });
    case "theme":
      return { kind, item_id: "", version: 0 };
    case "blueprint":
      return motive({ kind, blueprint: was.kind === "blueprint" && was.blueprint !== undefined ? was.blueprint : null });
    default:
      return PiecesModel.emptyFill();
  }
}

/* A fill of a sized form's section (an overlay, R-610): empty, a motif with a motive of its own, or a theme. */
function pieceOverlayFill(kind) {
  /* A blueprint fills a section of a game loop; an overlay of a sized form takes none (the Composer refuses it), so it stays empty here. */
  if (kind === "blueprint") {
    return PiecesModel.emptyFill();
  }
  return kind === "motif" ? { kind, item_id: "", version: 0 } : pieceNewFill(kind);
}

/*
 * The region of a section (R-610): As the form has it, Home, a key (a tonic and a material) or a relation of the Composer's
 * vocabulary from an anchor (Home, the section before, or an earlier section of `anchors`: [{value, label}]). It edits
 * owner.region in place and calls onChange after each edit.
 */
function pieceRegionControl(owner, anchors, onChange) {
  const box = element("div", "upload-controls");
  if (!owner.region || typeof owner.region !== "object") {
    owner.region = PiecesModel.emptyRegion();
  }
  const region = owner.region;
  const kinds = [
    { value: "none", label: "As the form has it" },
    { value: "home", label: "Home" },
    { value: "key", label: "A key" },
    { value: "relation", label: "A relation" },
  ];
  const kind = themeField(box, "Key of the section", themeSelect(kinds, region.kind));
  const tonic = themeField(box, "Tonic", themeInput("Eb", region.tonic));
  const material = themeField(box, "Material", themeSelect(PiecesModel.REGION_MATERIALS, region.material || (PiecesModel.REGION_MATERIALS[0] || {}).value));
  const relation = themeField(
    box,
    "Relation",
    themeSelect(
      Vocabulary.list("relations").map((entry) => ({ value: entry.id, label: entry.name })),
      region.relation,
    ),
  );
  const anchor = themeField(
    box,
    "From",
    themeSelect([{ value: "home", label: "Home" }, { value: "previous", label: "The section before" }, ...anchors], region.anchor || "home"),
  );
  function sync() {
    region.kind = kind.value;
    region.tonic = tonic.value;
    region.material = material.value;
    region.relation = relation.value;
    region.anchor = anchor.value;
    tonic.parentElement.hidden = region.kind !== "key";
    material.parentElement.hidden = region.kind !== "key";
    relation.parentElement.hidden = region.kind !== "relation";
    anchor.parentElement.hidden = region.kind !== "relation";
    onChange();
  }
  for (const control of [kind, tonic, material, relation, anchor]) {
    control.addEventListener("input", sync);
  }
  region.kind = kind.value;
  region.material = material.value;
  region.relation = relation.value;
  tonic.parentElement.hidden = region.kind !== "key";
  material.parentElement.hidden = region.kind !== "key";
  relation.parentElement.hidden = region.kind !== "relation";
  anchor.parentElement.hidden = region.kind !== "relation";
  return box;
}

/*
 * The harmony of a section (R-610), given before it is composed: none, a progression (numerals and the cells each lasts), a
 * schema of the Composer's vocabulary, or chords at bars. It edits owner.harmony in place and calls onChange after each edit.
 */
function pieceHarmonyControl(owner, onChange) {
  const box = element("div");
  if (!owner.harmony || typeof owner.harmony !== "object") {
    owner.harmony = PiecesModel.emptyHarmony();
  }
  const harmony = owner.harmony;
  if (harmony.kind === "item") {
    /* a harmony applied from the Harmony Lab (R-610): shown, not edited here */
    box.appendChild(element("div", "piece-list-status", "Harmony: from the Harmony Lab (applied there; change it there)."));
    return box;
  }
  const row = element("div", "upload-controls");
  const kinds = [
    { value: "none", label: "The Composer writes it" },
    { value: "progression", label: "A progression" },
    { value: "schema", label: "A schema" },
    { value: "chords", label: "Chords at bars" },
  ];
  const kind = themeField(row, "Harmony", themeSelect(kinds, harmony.kind));
  const body = element("div", "upload-controls");
  box.append(row, body);
  function draw() {
    body.innerHTML = "";
    if (harmony.kind === "progression") {
      const numerals = themeField(body, "Numerals", themeInput("I vi IV V", harmony.numerals));
      const cells = themeField(body, "Cells per chord", themeInput("a bar", harmony.cells));
      for (const control of [numerals, cells]) {
        control.addEventListener("input", () => {
          harmony.numerals = numerals.value;
          harmony.cells = cells.value;
          onChange();
        });
      }
      body.appendChild(element("div", "piece-list-status", "The harmony stage fills what the progression leaves of the section."));
    } else if (harmony.kind === "schema") {
      const schemas = Vocabulary.list("schemas");
      const schema = themeField(body, "Schema", themeSelect(schemas, harmony.schema || (schemas[0] || {}).value));
      harmony.schema = schema.value;
      schema.addEventListener("input", () => {
        harmony.schema = schema.value;
        onChange();
      });
    } else if (harmony.kind === "chords") {
      const list = element("div");
      const drawChords = () => {
        list.innerHTML = "";
        harmony.chords.forEach((chord, at) => {
          const line = element("div", "upload-controls");
          const bar = themeField(line, "Bar (from 1)", themeInput("1", chord.bar));
          const text = themeField(line, "Chord", themeInput("I V@3/2", chord.text));
          for (const control of [bar, text]) {
            control.addEventListener("input", () => {
              chord.bar = bar.value;
              chord.text = text.value;
              onChange();
            });
          }
          line.appendChild(
            themeButton("Remove chord", () => {
              harmony.chords.splice(at, 1);
              drawChords();
              onChange();
            }),
          );
          list.appendChild(line);
        });
      };
      drawChords();
      body.append(
        list,
        themeButton("Add chord", () => {
          harmony.chords.push({ bar: String(harmony.chords.length + 1), text: "" });
          drawChords();
          onChange();
        }),
      );
    }
  }
  kind.addEventListener("input", () => {
    harmony.kind = kind.value;
    draw();
    onChange();
  });
  draw();
  return box;
}

/* A table of header cells and rows of text. */
function pieceTable(headers, rows) {
  const table = element("table", "library-table");
  const head = element("tr");
  for (const label of headers) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of rows) {
    const tr = element("tr");
    for (const cell of row) {
      tr.appendChild(element("td", "", cell === null || cell === undefined ? "" : String(cell)));
    }
    table.appendChild(tr);
  }
  return table;
}

/*
 * The blueprint a composed section was written from (R-799, R-800) as a table, a row for each bar and a text cell for each member (chords, rhythm, job, anchors as
 * "<at> <pitch>" pairs, events as "<at> <type>" pairs). An empty cell leaves the bar open there. "Keep this blueprint" sends it as the section's own (section.set) and the page
 * reloads the new version; a refusal at /params/blueprint/bars/<n>/<member> marks that cell. context: {id, version, statusEl, saved(answer)}.
 */
function pieceBlueprintTable(row, context) {
  const box = element("div", "piece-blueprint");
  box.appendChild(element("h3", "section-title", `Blueprint of section ${row.letter || row.id}`));
  const rows = PiecesModel.blueprintRows(row);
  const table = element("table", "piece-table");
  const head = element("tr");
  for (const label of ["Bar", "Chords", "Rhythm", "Job", "Anchors", "Events"]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  const cells = new Map();
  rows.forEach((entry) => {
    const tr = element("tr");
    tr.appendChild(element("td", "", String(entry.bar)));
    for (const name of ["chords", "rhythm", "job", "anchors", "events"]) {
      const td = element("td");
      const input = themeInput(name, entry[name]);
      input.addEventListener("input", () => {
        entry[name] = input.value;
      });
      cells.set(`${entry.bar}:${name}`, input);
      td.appendChild(input);
      tr.appendChild(td);
    }
    table.appendChild(tr);
  });
  const keep = themeButton("Keep this blueprint", async () => {
    for (const input of cells.values()) {
      input.classList.remove("field-invalid");
    }
    const answer = await sendMaterialsRequest(PiecesModel.keepBlueprintCommand(context.id, context.version, row.id, PiecesModel.blueprintFromRows(rows)));
    if (answer.ok) {
      context.statusEl.classList.remove("error");
      context.saved(answer);
      return;
    }
    context.statusEl.classList.add("error");
    context.statusEl.textContent = MaterialsModel.errorText(answer.data, "Could not keep the blueprint");
    const at = PiecesModel.blueprintCellOfPath(answer.data && answer.data.path);
    const marked = at ? cells.get(`${at.bar}:${at.member}`) : null;
    if (marked) {
      marked.classList.add("field-invalid");
    }
  });
  box.append(table, keep);
  return box;
}

/* One version of a piece result: its section rows, seam rules, score, Analyzer check and style distance. */
function pieceVersionTables(view, heading, check, sized, performed, modulating, blueprints) {
  const box = element("div", "piece-version");
  box.appendChild(element("h3", "section-title", heading));
  /* The Construction column is there only when a section has one (P47). */
  const withConstruction = view.rows.some((row) => row.construction !== "");
  /* The Figure column (P50) is there only when a row has a figure: the Composer's sentence, which names the skeleton. */
  const withFigure = view.rows.some((row) => row.figure !== "");
  /* The Function column (P51) is there only when a row has a function: the Composer's sentence. A sized row shows it after the
   * Figure column, a loop row after its fill. */
  const withFunction = view.rows.some((row) => row.function !== "");
  /* The Region and Given harmony columns (R-610) are there only when a row has one: the key and the harmony the request gave. */
  const withRegion = view.rows.some((row) => row.region !== "");
  const withGiven = view.rows.some((row) => row.harmony !== "");
  const extraHead = [
    ...(withFigure ? ["Figure"] : []),
    ...(withFunction && sized ? ["Function"] : []),
    ...(withConstruction ? ["Construction"] : []),
    ...(withRegion ? ["Region"] : []),
    ...(withGiven ? ["Given harmony"] : []),
  ];
  const extra = (row) => [
    ...(withFigure ? [row.figure] : []),
    ...(withFunction && sized ? [row.function] : []),
    ...(withConstruction ? [row.construction] : []),
    ...(withRegion ? [row.region] : []),
    ...(withGiven ? [row.harmony] : []),
  ];
  /* A performed form (R-485) adds its part, what a row plays again, the upbeat chord and the connective. */
  const withPart = performed && view.rows.some((row) => row.partName !== "");
  box.appendChild(
    sized
      ? pieceTable(
          [
            ...(withPart ? ["Part"] : []),
            "Section",
            "Role",
            "Letter",
            "Start",
            "Length",
            "Cadence",
            "Heard",
            ...(modulating ? ["Key"] : []),
            "Key heard",
            "Harmony",
            ...(performed ? ["Upbeat", "Connective"] : []),
            "Returns",
            ...(performed ? ["Repeat of"] : []),
            "How it differs",
            ...extraHead,
          ],
          view.rows.map((row) => [
            ...(withPart ? [row.partName] : []),
            row.id,
            row.partLabel,
            row.letter,
            row.start,
            row.length,
            row.cadence,
            row.heard,
            ...(modulating ? [row.plannedKey] : []),
            row.keyHeard,
            row.pedal,
            ...(performed ? [row.upbeat, row.connective] : []),
            row.returns,
            ...(performed ? [row.repeatOf] : []),
            row.changes,
            ...extra(row),
          ]),
        )
      : pieceTable(
          ["Section", "Part", "Letter", "Start", "Length", "Cadence", "Heard", "Fill", ...(withFunction ? ["Function"] : []), "Source", ...extraHead],
          view.rows.map((row) => [row.id, row.partLabel, row.letter, row.start, row.length, row.cadence, row.heard, row.fill, ...(withFunction ? [row.function] : []), row.source, ...extra(row)]),
        ),
  );
  for (const row of blueprints ? view.rows : []) {
    if (row.blueprint) {
      box.appendChild(pieceBlueprintTable(row, blueprints));
    }
  }
  box.appendChild(
    themeFacts([
      ["Score", view.score ? view.score.label : ""],
      ["Seam", view.seam ? view.seam.label : ""],
      ...(view.seam ? view.seam.rules.map((rule) => [rule.label, rule.held ? "held" : "not held"]) : []),
      ["Analyzer check", view.check ? view.check.label : check ? "" : "not run"],
      ...view.distance.map((entry) => [`Style distance, ${entry.label}`, entry.value]),
    ]),
  );
  return box;
}

/*
 * Regenerate and variations of the sections of a composed version. ctx: {id, version, statusEl, saved(answer)}; state
 * is the form state of the version's body. A regenerate or a chosen variation becomes the next version (ctx.saved).
 */
function buildPieceActions(ctx, state, rows) {
  const box = element("div", "piece-actions");
  box.appendChild(element("h3", "section-title", "Regenerate and variations"));
  /* A performed form is composed once and performed in order: the Composer refuses regenerate and variations (R-485). */
  if (PiecesModel.isPerformed(PiecesModel.formOf(state.form))) {
    box.appendChild(element("div", "piece-list-status", "Regenerate and variations of a written-out form are Later."));
    return box;
  }
  const results = element("div", "composer-variation-grid");
  const buttons = [];

  function setBusy(busy, text) {
    for (const button of buttons) {
      button.disabled = busy;
    }
    ctx.statusEl.style.whiteSpace = "pre-wrap";
    ctx.statusEl.classList.remove("error");
    ctx.statusEl.textContent = busy ? text : "";
  }

  function fail(answer, fallback) {
    ctx.statusEl.classList.add("error");
    ctx.statusEl.textContent = MaterialsModel.errorText(answer.data, fallback);
  }

  async function run(built, busyText, fallback, onOk) {
    if (built.error) {
      ctx.statusEl.classList.add("error");
      ctx.statusEl.textContent = built.error;
      return;
    }
    setBusy(true, busyText);
    const answer = await sendMaterialsRequest(built.request);
    setBusy(false);
    if (!answer.ok) {
      fail(answer, fallback);
      return;
    }
    onOk(answer);
  }

  function showVariations(section, data) {
    results.innerHTML = "";
    const cards = PiecesModel.variationCards(data);
    if (cards.length === 0) {
      results.appendChild(element("div", "piece-list-status", "No different version was found."));
      return;
    }
    for (const card of cards) {
      const el = element("div", "composer-variation");
      el.appendChild(element("div", "", `Section ${section.letter || section.id} ${card.title}`));
      el.appendChild(element("div", "claim-row-where", [card.score && `score ${card.score}`, card.seam, card.heard && `heard ${card.heard}`].filter(Boolean).join(", ")));
      const scoreStatus = element("div", "piece-list-status");
      const score = element("div", "analysis-score-container");
      const choose = themeButton("Choose", () =>
        run({ request: PiecesModel.chooseRequest(ctx.id, ctx.version, data.set, card.index) }, "Choosing...", "Could not choose the variation", ctx.saved),
      );
      buttons.push(choose);
      el.append(scoreStatus, score, choose);
      results.appendChild(el);
      shell().drawScore(PiecesModel.variationFileUrl(ctx.id, ctx.version, data.set, `variation-${card.index}.musicxml`), score, scoreStatus, 0.5);
    }
  }

  for (const section of PiecesModel.actionSections(state, rows)) {
    const lanes = section.lanes;
    const whole = lanes.length === PiecesModel.lanes().length;
    const row = element("div", "upload-controls piece-action-row");
    row.appendChild(element("strong", "", `${section.letter} (${section.length})`));
    const regenLane = themeSelect([...(whole ? [{ value: "", label: "All lanes" }] : []), ...lanes], whole ? "" : lanes[0]);
    const regenSeed = themeInput("seed", "");
    const regenerate = themeButton("Regenerate", () =>
      run(
        PiecesModel.regenerateRequest(ctx.id, ctx.version, { section_id: section.id, lane: regenLane.value, seed: regenSeed.value }),
        "Regenerating, this can take a while...",
        "The section could not be regenerated",
        ctx.saved,
      ),
    );
    const varLane = themeSelect(whole ? [...lanes, "all"] : lanes, lanes[0]);
    const varCount = themeInput("count", "3");
    const varSeed = themeInput("seed", "");
    const variations = themeButton("Variations", () =>
      run(
        PiecesModel.variationsRequest(ctx.id, ctx.version, { section_id: section.id, lane: varLane.value, count: varCount.value, seed: varSeed.value }),
        "Making variations, this can take a while...",
        "The variations could not be made",
        (answer) => showVariations(section, answer.data),
      ),
    );
    buttons.push(regenerate, variations);
    row.append(regenLane, regenSeed, regenerate, varLane, varCount, varSeed, variations);
    box.appendChild(row);
  }
  box.appendChild(results);
  return box;
}

/*
 * The result of a piece version: the Composer's summary as a table for each version of its form, the scores
 * with playback and the MIDI downloads. ctx: {id, version, piece (the version body's piece), nameOf, title}, and
 * statusEl and saved(answer) on the current version, which adds regenerate and variations. Returns null when the
 * version has no result.
 */
export function buildPieceResult(ctx) {
  const result = ctx.piece && ctx.piece.result;
  if (!result || typeof result !== "object") {
    return null;
  }
  const state = PiecesModel.stateFromBody(ctx.piece, ctx.id);
  const sourceNames = {};
  for (const section of state.sections) {
    if (section.fill.kind === "theme") {
      sourceNames[section.id] = `${ctx.nameOf(section.fill.item_id)} v${section.fill.version}`;
    }
  }
  const view = PiecesModel.resultView(result, { sourceNames, form: state.form, bars: state.bars, count: state.count });
  const section = element("section", "panel materials-analysis piece-result");
  section.appendChild(element("h2", "section-title", "Result"));
  section.appendChild(
    themeFacts([
      ["Seed", view.seed === null ? "" : String(view.seed)],
      ["Key", view.key],
      ["Loop", view.loop ? `${view.loop} (${view.loopLength})` : ""],
      ["Tempo", view.brief.tempo],
      ["Mode", view.brief.mode],
      ["Note density", view.brief.density],
      ["Read without", view.brief.without],
      ["Brief", view.pieces],
    ]),
  );
  const editable = ctx.statusEl && ctx.saved && !PiecesModel.isSized(PiecesModel.formOf(state.form)) ? { id: ctx.id, version: ctx.version, statusEl: ctx.statusEl, saved: ctx.saved } : null;
  view.versions.forEach((version, at) => {
    section.appendChild(
      pieceVersionTables(version.view, version.label, ctx.piece.check === true, PiecesModel.isSized(PiecesModel.formOf(state.form)), PiecesModel.isPerformed(PiecesModel.formOf(state.form)), PiecesModel.isModulating(PiecesModel.formOf(state.form)), at === 0 ? editable : null),
    );
  });
  const downloads = element("div", "upload-controls");
  for (const version of view.versions) {
    for (const [label, name] of [
      [`Download ${version.name} MIDI`, `${version.name}.mid`],
      [`Download ${version.name} MusicXML`, `${version.name}.musicxml`],
    ]) {
      const link = element("a", "back-link clickable", label);
      link.href = PiecesModel.versionFileUrl(ctx.id, ctx.version, name);
      link.download = name;
      downloads.appendChild(link);
    }
  }
  section.appendChild(downloads);

  /* The scores: a tab for each version, the first shown. A version that loops repeats its loop and plays the version
   * that comes after it (its `after`) as its ending. */
  const tabs = element("div", "upload-controls");
  const scoreHost = element("div", "materials-score-mount");
  function showScore(version) {
    const looping = version.loop && view.playLoop;
    const ending = looping ? view.versions.find((other) => other.after === version.name) : null;
    themeMountScore(scoreHost, ctx.id, ctx.version, ctx.title, {
      playback: version.name,
      musicxml: `${version.name}.musicxml`,
      subtitle: `piece · v${ctx.version} · ${version.name} version`,
      loop: looping ? { start: view.playLoop.start, end: view.playLoop.end } : null,
      ending: ending ? { playback: ending.name, musicxml: `${ending.name}.musicxml`, bodyEnd: view.playLoop.bodyEnd, from: view.playLoop.endingFrom } : null,
    });
    for (const button of tabs.children) {
      button.classList.toggle("selected", button.dataset.which === version.name);
    }
  }
  for (const version of view.versions) {
    const button = themeButton(`${version.name.charAt(0).toUpperCase()}${version.name.slice(1)} score`, () => showScore(version));
    button.dataset.which = version.name;
    tabs.appendChild(button);
  }
  section.append(tabs, scoreHost);
  if (view.versions.length > 0) {
    showScore(view.versions[0]);
  }
  /* The current version takes the lines, the instruments and the piano choices (R-824, R-837, R-849), and the findings of its result. */
  if (ctx.statusEl && ctx.saved) {
    mountLinesPanel(section, { id: ctx.id, item: { id: ctx.id, current_version: ctx.version }, data: { body: ctx.piece }, rerender: ctx.saved });
  }
  /* A game loop's passes (R-845, R-849): how many times the body plays, the energy and the lines each pass plays. A sized form has none. */
  if (editable) {
    mountPassesPanel(section, { id: ctx.id, item: { id: ctx.id, current_version: ctx.version }, data: { body: ctx.piece }, rerender: ctx.saved });
  }
  if (ctx.statusEl && ctx.saved) {
    section.appendChild(buildPieceActions(ctx, state, view.versions.length > 0 ? view.versions[0].view.rows : []));
  }
  return section;
}

/* Shows an older version read only: its structure, then its result. */
export function pieceVersionView(viewEl, id, number, body, nameOf, title) {
  viewEl.innerHTML = "";
  viewEl.appendChild(element("h2", "section-title", `Version ${number} (read only)`));
  viewEl.appendChild(buildMaterialExport(id, number, title));
  const state = PiecesModel.stateFromBody(body, id);
  const form = PiecesModel.formOf(state.form);
  /* A sized form has no sections of its own: its size, whether it modulates and the sections the Composer plans. */
  const sizedFacts = () => {
    const size = PiecesModel.sizeOf(form, state.bars, state.count);
    return [
      ["Size", size ? size.label : "not found"],
      ...(PiecesModel.isModulating(form)
        ? [["Modulate", "always"]]
        : form.settings && form.settings.modulate === true
          ? [["Modulate", state.modulate ? "yes" : "no"]]
          : []),
      ...PiecesModel.sectionsOf(form, state.bars, state.count).map((section) => [
        `${section.role ? section.role.label : ""} ${section.letter}`,
        `${Number.isFinite(section.bars) ? `${section.bars} bars` : `${section.beats} beats`}${section.cadence ? `, cadence ${section.cadence.core}` : ""}`,
      ]),
    ];
  };
  /* The cadences a section leaves unchosen come from the Composer (the validate route); the facts are drawn again when
   * they arrive. */
  const facts = (served) =>
    themeFacts([
      ["Form", form ? form.label : state.form],
      ["Key", `${state.key} ${Vocabulary.materialWord(state.material)}, ${state.meter}`],
      ...(PiecesModel.isSized(form) ? sizedFacts() : []),
      ...state.sections.map((section, index) => {
        const cadence = PiecesModel.cadenceOf(state, index, served);
        return [
          `${PiecesModel.roleLabel(form, section.part)} ${section.letter || section.id}`,
          `${PiecesModel.beatsLabel(section.beats, state.meter)}, ${cadence ? `cadence ${cadence}, ` : ""}${section.fill.kind}${
            section.fill.item_id ? ` ${nameOf(section.fill.item_id)} v${section.fill.version}` : ""
          }`,
        ];
      }),
      ["Brief", ThemesModel.briefLabel(ThemesModel.briefFromPicks(state.picks))],
    ]);
  let factsEl = facts([]);
  viewEl.appendChild(factsEl);
  sendMaterialsRequest(PiecesModel.validateRequest(state)).then((answer) => {
    const served = answer.ok && answer.data ? PiecesModel.servedCadences(answer.data.request, state) : [];
    if (served.length > 0 && factsEl.isConnected) {
      const next = facts(served);
      factsEl.replaceWith(next);
      factsEl = next;
    }
  });
  const result = buildPieceResult({ id, version: number, piece: body, nameOf, title });
  viewEl.appendChild(result || element("div", "piece-list-status", "This version was not composed."));
}

/*
 * The piece editor. ctx: {id, body, usesStatus, items (all items), statusEl, saved(answer), version and title (the
 * current version number and the item name, for Export)}.
 * Returns {el, state, save(note)}.
 */
export function buildPieceEditor(ctx) {
  const state = PiecesModel.stateFromBody(ctx.body, ctx.id);
  if (state.sections.length === 0 && !PiecesModel.isSized(PiecesModel.formOf(state.form))) {
    state.sections = [PiecesModel.newSection(state, PiecesModel.defaultRole(PiecesModel.formOf(state.form)))];
  }
  const el = element("section", "panel materials-editor piece-editor");
  const nameOf = (itemId) => {
    const found = ctx.items.find((item) => item.id === itemId);
    return found ? found.name : itemId;
  };
  let selected = state.sections.length > 0 ? state.sections[0].id : "";
  let served = [];
  let showDefaultCadence = () => {};
  /* The controls of the selected section by field name ("section.connect"...), for the field a refusal marks (R-805). */
  let sectionFields = {};
  let poolRefresh = () => {};
  let savedJson = JSON.stringify(PiecesModel.bodyFromState(state));

  /* Sources (motifs and themes) with a newer version */
  const notices = element("div");
  for (const use of PiecesModel.updatedUses({ uses_status: ctx.usesStatus })) {
    const notice = element("div", "piece-list-status");
    notice.appendChild(element("span", "", `${use.label} `));
    notice.appendChild(themeButton("Update and compose", () => compose({ update_uses: true })));
    notice.appendChild(themeButton("Keep", () => notice.remove()));
    notices.appendChild(notice);
  }
  el.appendChild(notices);

  /* Header */
  el.appendChild(element("h2", "section-title", "Piece"));
  if (ctx.version) {
    el.appendChild(buildMaterialExport(ctx.id, ctx.version, ctx.title));
  }
  const header = element("div", "upload-controls");
  const formSelect = themeField(
    header,
    "Form",
    themeSelect(
      Vocabulary.forms().map((form) => ({ value: form.name, label: form.label })),
      state.form,
    ),
  );
  /* Her forms (K9, R-804), under "My forms" once the query answers: choosing one gives the piece the form's meter and sections, each empty. */
  const herForms = new Map();
  queryResult("knowledge.forms", {}).then((answer) => {
    const forms = answer && answer.ok && Array.isArray(answer.data && answer.data.forms) ? answer.data.forms : [];
    if (forms.length === 0) {
      return;
    }
    const heading = element("option", "", "My forms");
    heading.disabled = true;
    heading.value = "";
    formSelect.appendChild(heading);
    for (const form of forms) {
      herForms.set(`form:${form.id}`, form);
      const option = element("option", "", form.name);
      option.value = `form:${form.id}`;
      formSelect.appendChild(option);
    }
  }).catch(() => {});
  const key = themeField(header, "Key", themeInput("D or Bb", state.key));
  const mode = themeField(header, "Mode", themeSelect(PiecesModel.MATERIALS, state.material));
  const meter = themeField(header, "Meter", themeSelect(PiecesModel.meterChoices(PiecesModel.formOf(state.form)), state.meter));
  const tempo = themeField(header, "Tempo", themeInput("from the brief", state.tempo));
  /* The meter list and the tempo hint follow the form (R-485): a form that fixes its meters lists only those, and one that
   * gives a tempo says so. The chosen meter stays when the new list has it, else the first one is taken. */
  function drawMeterAndTempo() {
    const form = PiecesModel.formOf(state.form);
    const choices = PiecesModel.meterChoices(form);
    if (JSON.stringify(Array.from(meter.options, (option) => option.value)) !== JSON.stringify(choices)) {
      meter.innerHTML = "";
      for (const choice of choices) {
        const option = element("option", "", choice);
        option.value = choice;
        meter.appendChild(option);
      }
    }
    state.meter = choices.includes(state.meter) ? state.meter : choices[0];
    meter.value = state.meter;
    const formTempo = PiecesModel.formTempo(form);
    tempo.placeholder = formTempo !== null && String(state.tempo || "").trim() === "" ? `from the form (${formTempo})` : "from the brief";
  }
  function syncHeader() {
    state.key = key.value;
    state.material = mode.value;
    state.meter = meter.value;
    state.tempo = tempo.value;
    drawStrip();
    drawSectionEditor();
  }
  for (const control of [key, mode, meter, tempo]) {
    control.addEventListener("input", syncHeader);
  }
  el.appendChild(header);

  /* The strip: the lanes of a form whose request lists its sections, the Composer's sections of a sized form */
  el.appendChild(element("h2", "section-title", "Structure"));
  const sizeRow = element("div", "upload-controls");
  const sizeSelect = themeSelect([], "");
  themeField(sizeRow, "Size", sizeSelect);
  const modulateBox = element("input");
  modulateBox.type = "checkbox";
  themeField(sizeRow, "Modulate", modulateBox);
  const stripEl = element("div", "piece-strip");
  const editorEl = element("div", "piece-section-editor");
  el.append(sizeRow, stripEl, editorEl);

  /* The size and modulate controls of a sized form (hidden for any other); a size is its bars and count. */
  function drawSizeControls() {
    const form = PiecesModel.formOf(state.form);
    sizeRow.hidden = !PiecesModel.isSized(form);
    if (sizeRow.hidden) {
      return;
    }
    const options = PiecesModel.sizeOptions(form);
    sizeSelect.innerHTML = "";
    for (const option of options) {
      const el = element("option", "", option.label);
      el.value = option.value;
      sizeSelect.appendChild(el);
    }
    const chosen = PiecesModel.sizeOf(form, state.bars, state.count);
    sizeSelect.value = chosen ? `${chosen.bars}:${chosen.count}` : "";
    const canModulate = form.settings && form.settings.modulate === true;
    modulateBox.parentElement.hidden = !canModulate;
    modulateBox.checked = canModulate && state.modulate;
  }
  sizeSelect.addEventListener("input", () => {
    const [bars, count] = sizeSelect.value.split(":").map(Number);
    state.bars = bars;
    state.count = count;
    drawStrip();
  });
  modulateBox.addEventListener("input", () => {
    state.modulate = modulateBox.checked;
  });
  formSelect.addEventListener("input", () => {
    const hers = herForms.get(formSelect.value);
    Object.assign(state, hers ? PiecesModel.withHerForm(state, hers) : PiecesModel.withForm(state, formSelect.value));
    if (hers) {
      meter.value = state.meter;
    }
    selected = state.sections.length > 0 ? state.sections[0].id : "";
    poolRefresh();
    redraw();
  });

  function drawStrip() {
    stripEl.innerHTML = "";
    const form = PiecesModel.formOf(state.form);
    drawSizeControls();
    drawMeterAndTempo();
    if (PiecesModel.isSized(form)) {
      stripEl.appendChild(pieceSizedStrip(form, state.bars, state.count));
      return;
    }
    const timeline = PiecesModel.sectionTimeline(state);
    const total = Math.max(1, timeline.reduce((sum, entry) => sum + entry.beats, 0));
    for (const part of PiecesModel.rolesOf(form)) {
      stripEl.appendChild(
        pieceLane(
          part,
          timeline.filter((entry) => entry.part === part.value),
          total,
          state,
          selected,
          (id) => {
            selected = id;
            drawStrip();
            drawSectionEditor();
          },
          (partName) => {
            const next = PiecesModel.addSection(state, partName);
            state.sections = next.sections;
            selected = state.sections.find((section) => !timeline.some((entry) => entry.id === section.id)).id;
            redraw();
          },
        ),
      );
    }
    drawSectionActions();
  }

  /* Add before, Add after and Add connecting phrase after for the selected section (R-805): the new section is selected. */
  function drawSectionActions() {
    const section = state.sections.find((entry) => entry.id === selected);
    if (!section) {
      return;
    }
    const actions = element("div", "upload-controls piece-section-actions");
    const known = new Set(state.sections.map((entry) => entry.id));
    const take = (next) => {
      state.sections = next.sections;
      selected = state.sections.find((entry) => !known.has(entry.id)).id;
      redraw();
    };
    actions.append(
      themeButton("Add before", () => take(PiecesModel.addSection(state, section.part, { before: section.id }))),
      themeButton("Add after", () => take(PiecesModel.addSection(state, section.part, { after: section.id }))),
      themeButton("Add connecting phrase after", () => take(PiecesModel.connectAfter(state, section.id))),
    );
    stripEl.appendChild(actions);
  }

  function redraw() {
    drawStrip();
    drawSectionEditor();
  }

  /*
   * The connecting move and smoothness of an intro or body section (R-797) and its accents (R-798): one toggle for each eighth of the bar, written as the onset
   * in beats ("3/2"). It edits section.connect and section.accents in place and draws the strip again; null for a section of another part.
   */
  function drawStructureControls(section) {
    if (section.part !== "intro" && section.part !== "body") {
      return null;
    }
    const box = element("div", "piece-structure");
    box.appendChild(element("h3", "section-title", "Connection and accents"));
    const row = element("div", "upload-controls");
    const moves = [{ value: "", label: "No connecting move" }, ...Vocabulary.list("connect_moves").map((entry) => ({ value: entry.name, label: entry.label }))];
    const smoothness = [{ value: "", label: "Default" }, ...Vocabulary.list("connect_smoothness").map((entry) => ({ value: entry.name, label: entry.label }))];
    const move = themeField(row, "Connecting move", themeSelect(moves, (section.connect && section.connect.move) || ""));
    sectionFields["section.connect"] = move;
    const smooth = themeField(row, "Smoothness", themeSelect(smoothness, (section.connect && section.connect.smoothness) || ""));
    const syncConnect = () => {
      section.connect = move.value !== "" || smooth.value !== "" ? { move: move.value, smoothness: smooth.value } : null;
      drawStrip();
    };
    move.addEventListener("input", syncConnect);
    smooth.addEventListener("input", syncConnect);
    box.appendChild(row);
    const toggles = element("div", "accent-toggles");
    const eighths = (Vocabulary.meterBeats(state.meter) * 8) / Vocabulary.meterUnit(state.meter);
    const unit = Vocabulary.meterUnit(state.meter);
    const gcd = (a, b) => (b === 0 ? a : gcd(b, a % b));
    const accents = new Set(Array.isArray(section.accents) ? section.accents : []);
    for (let i = 0; i < eighths; i++) {
      const divisor = gcd(i * unit, 8) || 8;
      const onset = i === 0 ? "0" : i * unit % 8 === 0 ? String((i * unit) / 8) : `${(i * unit) / divisor}/${8 / divisor}`;
      const toggle = element("button", "accent-toggle", onset);
      toggle.type = "button";
      toggle.title = `Accent at beat ${onset}`;
      toggle.setAttribute("aria-pressed", accents.has(onset) ? "true" : "false");
      toggle.classList.toggle("on", accents.has(onset));
      toggle.addEventListener("click", () => {
        const on = !accents.has(onset);
        if (on) {
          accents.add(onset);
        } else {
          accents.delete(onset);
        }
        toggle.setAttribute("aria-pressed", on ? "true" : "false");
        toggle.classList.toggle("on", on);
        section.accents = PiecesModel.accentsOf(accents);
        drawStrip();
      });
      toggles.appendChild(toggle);
    }
    sectionFields["section.accents"] = toggles;
    box.append(element("div", "piece-list-status", "Accents: the beats of the bar that the section's notes strike louder."), toggles);
    return box;
  }

  function drawSectionEditor() {
    editorEl.innerHTML = "";
    sectionFields = {};
    const index = state.sections.findIndex((section) => section.id === selected);
    if (PiecesModel.isSized(PiecesModel.formOf(state.form))) {
      drawOverlayEditor();
      return;
    }
    if (index < 0) {
      editorEl.appendChild(element("div", "piece-list-status", "Select a section to edit it."));
      return;
    }
    const section = state.sections[index];
    editorEl.appendChild(
      element("h3", "section-title", `Section ${section.letter || section.id} (${PiecesModel.roleLabel(PiecesModel.formOf(state.form), section.part)})`),
    );
    const controls = element("div", "upload-controls");
    const letter = themeField(controls, "Letter", themeInput("A", section.letter));
    const per = PiecesModel.barBeats(state.meter);
    const bars = themeField(controls, "Bars", themeInput("0", String(Math.floor(section.beats / per))));
    const extra = themeField(controls, "Beats", themeInput("0", String(section.beats % per)));
    const lengthEl = element("span", "piece-list-status", PiecesModel.beatsLabel(section.beats, state.meter));
    const pickup = themeField(controls, "Pickup (beats)", themeInput("none", section.pickup));
    pickup.setAttribute("list", PIECE_PICKUP_LIST);
    const list = element("datalist");
    list.id = PIECE_PICKUP_LIST;
    for (const value of PiecesModel.pickups(state.meter)) {
      const option = element("option");
      option.value = value;
      list.appendChild(option);
    }
    const cadence = themeField(
      controls,
      "Cadence",
      themeSelect([{ value: "", label: "Default" }, ...PiecesModel.CADENCES], section.cadence || ""),
    );
    /* The default's label names the cadence the Composer served for this section, once it has. */
    showDefaultCadence = () => {
      const shown = section.cadence ? "" : PiecesModel.cadenceOf(state, index, served);
      cadence.options[0].textContent = shown ? `Default (${shown})` : "Default";
    };
    showDefaultCadence();
    /* The Function select (P51, R-510) is there only for a part with a function to offer: a body section may be a transition,
     * the ending a coda. */
    const functions = PiecesModel.functionsFor(section.part);
    const functionSelect =
      functions.length > 0
        ? themeField(
            controls,
            "Function",
            themeSelect([{ value: "", label: "None" }, ...functions.map((entry) => ({ value: entry.name, label: entry.label }))], section.function || ""),
          )
        : null;
    /* The section's own accompaniment (R-834): a pattern in place of the piece's. */
    const accompaniment = themeField(controls, "Accompaniment", themeSelect(PiecesModel.sectionAccompaniments(), section.accompaniment || ""));
    /* The level its notes are played at (R-844): none, or one of the vocabulary's. */
    const dynamic = themeField(controls, "Dynamic", themeSelect(PiecesModel.sectionDynamics(), section.dynamic || ""));
    sectionFields["section.letter"] = letter;
    sectionFields["section.beats"] = bars;
    sectionFields["section.pickup"] = pickup;
    sectionFields["section.cadence"] = cadence;
    if (functionSelect) {
      sectionFields["section.function"] = functionSelect;
    }
    let drawInto = () => {};
    function syncSection() {
      section.letter = letter.value;
      const barCount = Number(bars.value);
      const extraCount = Number(extra.value);
      section.beats = (Number.isInteger(barCount) && barCount >= 0 ? barCount : 0) * per + (Number.isInteger(extraCount) && extraCount >= 0 ? extraCount : 0);
      lengthEl.textContent = PiecesModel.beatsLabel(section.beats, state.meter);
      section.pickup = pickup.value.trim() === "" ? "0" : pickup.value;
      section.cadence = cadence.value || null;
      section.function = functionSelect ? functionSelect.value : "";
      section.accompaniment = accompaniment.value;
      section.dynamic = dynamic.value;
      showDefaultCadence();
      drawStrip();
      drawInto();
    }
    /* Sets the length from outside the length inputs (a theme fill takes its theme's). */
    function applyBeats(beats) {
      bars.value = String(Math.floor(beats / per));
      extra.value = String(beats % per);
      syncSection();
    }
    for (const control of [letter, bars, extra, pickup, cadence, accompaniment, dynamic, ...(functionSelect ? [functionSelect] : [])]) {
      control.addEventListener("input", syncSection);
    }
    controls.append(lengthEl, list);
    const structureBox = drawStructureControls(section);
    const actions = element("div", "upload-controls");
    const left = themeButton("Move left", () => {
      state.sections = PiecesModel.moveSection(state, section.id, -1).sections;
      redraw();
    });
    const right = themeButton("Move right", () => {
      state.sections = PiecesModel.moveSection(state, section.id, 1).sections;
      redraw();
    });
    const remove = themeButton("Remove section", () => {
      state.sections = PiecesModel.removeSection(state, section.id).sections;
      selected = state.sections.length > 0 ? state.sections[Math.min(index, state.sections.length - 1)].id : "";
      redraw();
    });
    left.disabled = index === 0 || state.sections[index - 1].part !== section.part;
    right.disabled = index === state.sections.length - 1 || state.sections[index + 1].part !== section.part;
    actions.append(left, right, remove);
    editorEl.append(controls, actions);
    if (structureBox) {
      editorEl.appendChild(structureBox);
    }

    /* The fill */
    const fillBox = element("div", "piece-fill");
    fillBox.appendChild(element("h3", "section-title", "Fill"));
    const kind = themeField(fillBox, "Fill with", themeSelect(PiecesModel.FILL_KINDS, section.fill.kind));
    sectionFields["section.fill"] = kind;
    const fillBody = element("div");
    fillBox.appendChild(fillBody);

    function drawFill() {
      fillBody.innerHTML = "";
      drawInto = () => {};
      const fill = section.fill;
      if (fill.kind === "blueprint") {
        /* A blueprint fill: the section is composed from its blueprint (kept as it is, shown in the section's table once composed), and may start from a motif. */
        const picker = buildThemeMotifPicker({
          role: "melodic",
          items: () => ctx.items,
          onChange: (value) => {
            fill.item_id = value ? value.item_id : "";
            fill.version = value ? value.version : 0;
          },
        });
        picker.setValue(fill);
        const note = fill.blueprint ? "This section is composed from its blueprint, kept as it is." : "This section has no blueprint yet: set one (section.set) or compose and keep the one the Composer wrote.";
        fillBody.append(picker.el, element("div", "piece-list-status", note));
      } else if (fill.kind === "motif") {
        const picker = buildThemeMotifPicker({
          role: "melodic",
          items: () => ctx.items,
          onChange: (value) => {
            fill.item_id = value ? value.item_id : "";
            fill.version = value ? value.version : 0;
            poolRefresh();
          },
        });
        picker.setValue(fill);
        const intoEl = element("div", "upload-controls");
        drawInto = () => {
          intoEl.innerHTML = "";
          const free = PiecesModel.motifIsFree(section, state.meter);
          if (free) {
            intoEl.appendChild(
              element(
                "span",
                "piece-list-status",
                "Free phrase: a theme needs 4 or 8 bars, or a construction, and no pickup.",
              ),
            );
          }
          if (!PiecesModel.constructionPossible(section, state.meter)) {
            return;
          }
          /* The choice of a section of 3 to 16 whole bars: a free phrase (a theme as today at 4 or 8 bars), a theme the
           * Composer builds a construction for, or a theme with the construction given (P47, R-468). */
          const regular = ThemesModel.REGULAR_BARS.includes(Number(section.beats) / PiecesModel.barBeats(state.meter));
          const choice = themeField(
            intoEl,
            "As",
            themeSelect(
              [
                { value: "default", label: regular ? "Theme" : "Free phrase" },
                { value: "auto", label: "Theme, chosen" },
                { value: "given", label: "Theme, given" },
              ],
              PiecesModel.constructionChoice(fill),
            ),
          );
          choice.addEventListener("input", () => {
            if (choice.value === "auto") {
              fill.construction = "auto";
            } else if (choice.value === "given") {
              fill.construction = ThemesModel.defaultConstruction(
                ThemesModel.pairingIdeaNames(ThemesModel.pairing(fill)),
                section.beats / PiecesModel.barBeats(state.meter),
              );
            } else {
              fill.construction = null;
            }
            drawInto();
          });
          if (free) {
            return;
          }
          const into = themeField(intoEl, "Into", themeSelect(PiecesModel.INTOS, fill.into || Vocabulary.defaults().theme.into));
          const [beginning, ending] = (fill.hybrid || "presentation+continuation").split("+");
          const beginningSelect = themeField(intoEl, "Beginning", themeSelect(ThemesModel.BEGINNINGS, beginning));
          const endingSelect = themeField(intoEl, "Ending", themeSelect(ThemesModel.ENDINGS, ending));
          let block = null;
          function syncInto() {
            fill.into = into.value;
            fill.hybrid = `${beginningSelect.value}+${endingSelect.value}`;
            beginningSelect.parentElement.hidden = fill.into !== "hybrid";
            endingSelect.parentElement.hidden = fill.into !== "hybrid";
            if (block) {
              block.refresh();
            }
          }
          for (const control of [into, beginningSelect, endingSelect]) {
            control.addEventListener("input", syncInto);
          }
          if (PiecesModel.constructionChoice(fill) === "given") {
            block = buildConstructionBlock({
              ideaNames: () => ThemesModel.pairingIdeaNames(ThemesModel.pairing(fill)),
              bars: () => section.beats / PiecesModel.barBeats(state.meter),
              get: () => fill.construction,
              set: (value) => {
                fill.construction = value;
              },
              changed: () => {},
              modeHidden: true,
            });
            block.element.open = true;
            intoEl.appendChild(block.element);
          }
          syncInto();
        };
        drawInto();
        fillBody.append(picker.el, intoEl);
      } else if (fill.kind === "theme") {
        const picker = buildPieceThemePicker({
          items: () => ctx.items,
          onInfo: () => {},
          onChange: (value) => {
            fill.item_id = value ? value.item_id : "";
            fill.version = value ? value.version : 0;
            if (value && Number.isFinite(value.beats)) {
              applyBeats(value.beats);
            }
          },
        });
        picker.setValue(fill);
        fillBody.appendChild(picker.el);
      } else {
        fillBody.appendChild(element("div", "piece-list-status", "Empty: the Composer invents this section."));
      }
    }
    kind.addEventListener("input", () => {
      section.fill = pieceNewFill(kind.value, section.fill);
      drawFill();
    });
    drawFill();
    editorEl.appendChild(fillBox);

    /* The key and the harmony of the section (R-610): the anchors of a relation are the sections before this one. */
    const placeBox = element("div", "piece-fill");
    placeBox.appendChild(element("h3", "section-title", "Key and harmony"));
    const earlier = state.sections
      .slice(0, index)
      .map((entry) => ({ value: entry.id, label: `Section ${entry.letter || entry.id}` }));
    const regionBox = pieceRegionControl(section, earlier, () => {});
    const harmonyBox = pieceHarmonyControl(section, () => {});
    sectionFields["section.region"] = regionBox;
    sectionFields["section.harmony"] = harmonyBox;
    placeBox.append(regionBox, harmonyBox);
    editorEl.appendChild(placeBox);
    /* The section's own melody and development settings (R-802, R-806), for a piece the workshop holds. */
    if (ctx.id) {
      editorEl.appendChild(buildSettingsSection({ id: ctx.id, sectionId: section.id, label: section.letter || section.id }));
    }
  }

  /* The overlays of a sized form (R-610): for each section of the size a region, a harmony and a fill of its own, kept only when
   * something is set. A section that returns another takes none of them; an operator's section is refused by the Composer, which the checks report. */
  function drawOverlayEditor() {
    const form = PiecesModel.formOf(state.form);
    const sections = PiecesModel.sectionsOf(form, state.bars, state.count);
    if (PiecesModel.performedParts(form).length > 0 || sections.length === 0) {
      return;
    }
    editorEl.appendChild(element("h3", "section-title", "Sections"));
    sections.forEach((planned, at) => {
      const name = String(planned.name || planned.letter || at);
      let overlay = state.overlays.find((entry) => entry.name === name);
      if (!overlay) {
        overlay = { name, region: PiecesModel.emptyRegion(), harmony: PiecesModel.emptyHarmony(), accompaniment: "", dynamic: "", fill: PiecesModel.emptyFill() };
        state.overlays.push(overlay);
      }
      const details = element("details", "piece-fill");
      details.appendChild(element("summary", "", `${planned.letter || name} · ${name}`));
      const fixed = Boolean(planned.returns);
      const earlier = sections.slice(0, at).map((entry) => ({ value: String(entry.name), label: String(entry.name) }));
      details.appendChild(pieceRegionControl(overlay, earlier, () => {}));
      if (fixed) {
        details.appendChild(
          element("div", "piece-list-status", "This section returns another: give its fill and harmony to the section it returns."),
        );
      } else {
        details.appendChild(pieceHarmonyControl(overlay, () => {}));
        const overlayAccompaniment = themeField(details, "Accompaniment", themeSelect(PiecesModel.sectionAccompaniments(), overlay.accompaniment || ""));
        overlayAccompaniment.addEventListener("input", () => {
          overlay.accompaniment = overlayAccompaniment.value;
        });
        const overlayDynamic = themeField(details, "Dynamic", themeSelect(PiecesModel.sectionDynamics(), overlay.dynamic || ""));
        overlayDynamic.addEventListener("input", () => {
          overlay.dynamic = overlayDynamic.value;
        });
        const fillBody = element("div");
        const kind = themeField(details, "Fill with", themeSelect(PiecesModel.FILL_KINDS, overlay.fill.kind));
        details.appendChild(fillBody);
        const drawOverlayFill = () => {
          fillBody.innerHTML = "";
          const fill = overlay.fill;
          const pick = (value) => {
            fill.item_id = value ? value.item_id : "";
            fill.version = value ? value.version : 0;
            poolRefresh();
          };
          if (fill.kind === "motif") {
            const picker = buildThemeMotifPicker({ role: "melodic", items: () => ctx.items, onChange: pick });
            picker.setValue(fill);
            fillBody.appendChild(picker.el);
          } else if (fill.kind === "theme") {
            const picker = buildPieceThemePicker({ items: () => ctx.items, onInfo: () => {}, onChange: pick });
            picker.setValue(fill);
            fillBody.appendChild(picker.el);
          } else {
            fillBody.appendChild(element("div", "piece-list-status", "As the form has it."));
          }
        };
        kind.addEventListener("input", () => {
          overlay.fill = pieceOverlayFill(kind.value);
          drawOverlayFill();
        });
        drawOverlayFill();
      }
      editorEl.appendChild(details);
    });
  }

  /* The basic motive */
  el.appendChild(element("h2", "section-title", "Basic motive (optional)"));
  const motivePicker = buildThemeMotifPicker({
    role: "melodic",
    items: () => ctx.items,
    onChange: (value) => {
      state.motive = value ? { item_id: value.item_id, version: value.version } : null;
    },
  });
  motivePicker.setValue(state.motive);
  el.appendChild(motivePicker.el);

  /* The pool: the saved forms each motif fill has */
  const pool = buildThemePoolSection(
    state,
    nameOf,
    (value) => {
      state.pool = value;
    },
    () =>
      state.sections
        .filter((section) => section.fill.kind === "motif" && section.fill.item_id)
        .map((section) => ({ label: `Section ${section.letter || section.id}`, item_id: section.fill.item_id })),
  );
  el.appendChild(pool.el);
  poolRefresh = pool.refresh;
  pool.refresh();

  el.appendChild(buildThemeAccompanimentSection(state, () => ctx.items, { motif: false }));

  el.appendChild(
    buildThemeBriefSection(state, {
      tempo: false,
      emptyText: "No brief: the piece is composed without a style.",
    }),
  );

  /* The Composer's checks of the values (key, meter, tempo, seed, pickups, numerals, sizes) come from the validate route. */
  const validation = attachFormValidation({
    roots: [el],
    build: () => PiecesModel.validateRequest(state),
    field: PiecesModel.fieldForPath,
    fields: () => ({ form: formSelect, key, material: mode, meter, tempo, sections: stripEl, size: sizeSelect, modulate: modulateBox, ...sectionFields }),
    onResult: (result) => {
      served = result.ok && result.complete ? PiecesModel.servedCadences(result.request, state) : [];
      showDefaultCadence();
      /* a refusal inside a section shows that section's editor, so the field it marks is on the page */
      const at = !result.ok && result.complete ? PiecesModel.sectionIndexOfPath(result.path) : -1;
      if (at >= 0 && at < state.sections.length && state.sections[at].id !== selected) {
        selected = state.sections[at].id;
        redraw();
      }
    },
  });
  el.appendChild(validation.element);

  /* Saves the form as a new version; the answer or null when the Composer refuses it. */
  async function save(note) {
    const answer = await sendMaterialsRequest(PiecesModel.saveRequest(state, note));
    if (!answer.ok) {
      ctx.statusEl.classList.add("error");
      ctx.statusEl.textContent = MaterialsModel.errorText(answer.data, "Could not save the piece");
    }
    return answer;
  }

  const saveRow = element("div", "upload-controls");
  const noteInput = themeInput("Version note (optional)", "");
  const saveButton = themeButton("Save as new version", async () => {
    const answer = await save(noteInput.value);
    if (answer && answer.ok) {
      ctx.saved(answer);
    }
  });
  const composeButton = themeButton("Compose", () => compose({}));
  const spinner = element("span", "theme-spinner");
  spinner.hidden = true;
  saveRow.append(noteInput, saveButton, composeButton, spinner);
  el.appendChild(saveRow);

  /* Save as my form (R-804): the shown version's meter and sections, without their fills, kept as user.form.<slug>. Only a game loop makes a form. */
  const formRow = element("div", "upload-controls");
  const formName = themeInput("Form name", "");
  const formSlug = themeInput("form-slug", "");
  const keepForm = themeButton("Save as my form", async () => {
    if (!ctx.version || PiecesModel.isSized(PiecesModel.formOf(state.form)) || formName.value.trim() === "" || !PiecesModel.slugOk(formSlug.value.trim())) {
      ctx.statusEl.classList.add("error");
      ctx.statusEl.textContent =
        !ctx.version || PiecesModel.isSized(PiecesModel.formOf(state.form))
          ? "Only a saved game loop makes a form."
          : "Give the form a name and a slug of lower-case words joined by hyphens, as chase-loop.";
      return;
    }
    const answer = await sendMaterialsRequest(PiecesModel.keepFormRequest(ctx.id, ctx.version, formName.value, formSlug.value.trim()));
    ctx.statusEl.classList.toggle("error", !answer.ok);
    ctx.statusEl.textContent = answer.ok
      ? `Kept as ${answer.data && answer.data.entry ? answer.data.entry.id : "your form"}.`
      : MaterialsModel.errorText(answer.data, "Could not keep the form");
  });
  formRow.append(formName, formSlug, keepForm);
  el.appendChild(formRow);

  function setBusy(busy) {
    saveButton.disabled = busy;
    composeButton.disabled = busy;
    spinner.hidden = !busy;
    if (busy) {
      ctx.statusEl.textContent = "Composing...";
      ctx.statusEl.classList.remove("error");
    }
  }

  /* Saves the form first when it changed, then composes it into a new version. options: {update_uses}. */
  async function compose(options) {
    setBusy(true);
    const structure = ctx.body && ctx.body.request && Object.keys(ctx.body.request).length > 0 ? ctx.body.request : null;
    const changed =
      JSON.stringify(PiecesModel.bodyFromState(state)) !== savedJson ||
      !structure ||
      typeof structure !== "object" ||
      (typeof structure.form !== "string" && !Array.isArray(structure.sections));
    if (changed) {
      const saved = await save("Edited before composing");
      if (!saved || !saved.ok) {
        setBusy(false);
        return;
      }
      savedJson = JSON.stringify(PiecesModel.bodyFromState(state));
    }
    const answer = await sendMaterialsRequest(PiecesModel.composeRequest(state, options));
    setBusy(false);
    if (!answer.ok) {
      validation.refuse(answer.data);
      ctx.statusEl.style.whiteSpace = "pre-wrap";
      ctx.statusEl.classList.add("error");
      ctx.statusEl.textContent = MaterialsModel.errorText(answer.data, "The piece could not be composed");
      return;
    }
    ctx.saved(answer);
  }

  redraw();
  return { el, state, save, compose };
}
