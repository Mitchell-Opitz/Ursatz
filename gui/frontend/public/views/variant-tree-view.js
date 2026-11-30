/* The Variants section of the motif detail (P13 B9), top to bottom: the Generate control with its operation
 * picker, the unsaved candidates and the saved tree. Each candidate and each saved variant (on request) shows its
 * notation in a compact score workspace of its own (P18 B4). Renders from
 * VariantTree; ctx is {id, name, body, projectId, projects, open(id), send(request)}, send being the page's
 * JSON request helper that answers {ok, status, data}, open going to a motif's Motif tab. */

import ApiRequest from "../core/request.js";
import MaterialsModel from "../models/materials-model.js";
import ScoreWorkspace from "../score/score-workspace.js";
import VariantTree from "../models/variant-tree.js";
import { el as element } from "../core/dom.js";

function setStatus(el, text, isError) {
  el.textContent = text;
  el.classList.toggle("error", Boolean(isError));
}

const errorText = ApiRequest.errorText;

function chipRow(chips) {
  const row = element("span", "variant-chips");
  for (const chip of chips) {
    row.appendChild(element("span", `variant-chip variant-chip-${chip.state}`, chip.text));
  }
  return row;
}

/* Harmony line, read only tone chips (B8's labels) and warnings of a variant; view is a candidateView or a tree row.
 * Appends nothing for what the variant does not have. */
function harmonyAndTones(parent, view) {
  if (view.harmony) {
    parent.appendChild(element("div", "variant-harmony", view.harmony));
  }
  const chips = view.toneBody ? MaterialsModel.toneChips(view.toneBody) : [];
  if (chips.length > 0) {
    const row = element("div", "materials-chips motif-tone-chips");
    for (const chip of chips) {
      const el = element("span", "materials-chip motif-tone-chip", chip.text);
      el.classList.toggle("motif-tone-unresolved", chip.unresolved);
      el.classList.toggle("motif-tone-overridden", chip.overridden);
      row.appendChild(el);
    }
    parent.appendChild(row);
  }
  for (const warning of view.warnings || []) {
    parent.appendChild(element("div", "variant-warning", warning));
  }
}

/* One control per parameter of the chosen operation; an empty text leaves it open. */
function paramControls(operation, values, features) {
  const box = element("div", "variant-params");
  for (const param of operation.params) {
    const label = element("label", "filter-field", `${param.name === "feature" ? "segment" : param.name} `);
    let control;
    if (param.kind === "bool") {
      control = element("input");
      control.type = "checkbox";
      control.addEventListener("change", () => {
        values[param.name] = control.checked;
      });
    } else if (param.name === "feature" && param.kind === "int") {
      control = element("select");
      for (const option of VariantTree.featureOptions(features)) {
        const o = element("option", "", option.text);
        o.value = option.value;
        control.appendChild(o);
      }
      control.addEventListener("change", () => {
        values[param.name] = control.value;
      });
    } else if (param.kind === "position") {
      control = element("select");
      for (const name of ["", "leading", "trailing", "middle"]) {
        const o = element("option", "", name === "" ? "drawn" : name);
        o.value = name;
        control.appendChild(o);
      }
      control.addEventListener("change", () => {
        values[param.name] = control.value;
      });
    } else {
      control = element("input");
      control.type = "text";
      control.size = 8;
      control.placeholder = param.kind === "ratio" ? "drawn, or 2:1" : "drawn";
      control.addEventListener("input", () => {
        values[param.name] = control.value;
      });
    }
    control.title = param.description || "";
    label.appendChild(control);
    box.appendChild(label);
  }
  return box;
}

/* The operation picker of a chain: the select with its parameters, Add step and the steps so far (steps is the array it fills; the Presets page uses it too). */
export function buildPicker(groups, steps, onChange, features) {
  const box = element("div", "variant-picker");
  const list = element("ol", "variant-steps");
  const select = element("select");
  const byName = new Map();
  for (const group of groups) {
    const optgroup = element("optgroup");
    optgroup.label = group.title;
    for (const operation of group.operations) {
      byName.set(operation.name, operation);
      const o = element("option", "", `${operation.label} (${operation.citation})`);
      o.value = operation.name;
      optgroup.appendChild(o);
    }
    select.appendChild(optgroup);
  }
  const values = {};
  const paramBox = element("div");
  const error = element("div", "upload-status");
  function showParams() {
    const operation = byName.get(select.value);
    for (const key of Object.keys(values)) {
      delete values[key];
    }
    paramBox.innerHTML = "";
    if (operation) {
      paramBox.appendChild(paramControls(operation, values, features));
    }
  }
  function drawSteps() {
    list.innerHTML = "";
    steps.forEach((step, index) => {
      const item = element("li", "variant-step");
      const params = step.params
        ? ` (${Object.keys(step.params)
            .map((name) => `${name} ${step.params[name]}`)
            .join(", ")})`
        : "";
      item.appendChild(element("span", "", `${byName.has(step.op) ? byName.get(step.op).label : step.op}${params} `));
      const remove = element("button", "button-secondary", "Remove");
      remove.type = "button";
      remove.addEventListener("click", () => {
        steps.splice(index, 1);
        drawSteps();
        onChange();
      });
      item.appendChild(remove);
      list.appendChild(item);
    });
    onChange();
  }
  const add = element("button", "button-secondary", "Add step");
  add.type = "button";
  add.addEventListener("click", () => {
    const operation = byName.get(select.value);
    if (!operation) {
      return;
    }
    const made = VariantTree.stepFromValues(operation, values);
    if (made.error) {
      setStatus(error, made.error, true);
      return;
    }
    setStatus(error, "", false);
    steps.push(made.step);
    drawSteps();
  });
  select.addEventListener("change", showParams);
  box.append(select, paramBox, add, error, list);
  showParams();
  if (steps.length > 0) {
    drawSteps();
  }
  return { el: box, clear: () => { steps.length = 0; drawSteps(); } };
}

function actionButton(text, onClick, variant) {
  const button = element("button", variant || "button-secondary", text);
  button.type = "button";
  button.addEventListener("click", onClick);
  return button;
}

/* actions: {play, approve, reject, reroll}, each called with no arguments. sourceHarmony is the source motif's base
 * harmony text. */
function candidateCard(candidate, actions, sourceHarmony) {
  const view = VariantTree.candidateView(candidate, sourceHarmony);
  const card = element("li", "variant-candidate");
  card.appendChild(element("div", "variant-derivation", view.derivation));
  card.scoreHost = element("div", "variant-score");
  card.appendChild(card.scoreHost);
  const meta = element("div", "variant-meta");
  meta.appendChild(element("span", `variant-badge variant-kind-${view.kind.value}`, view.kind.text));
  meta.appendChild(chipRow(view.chips));
  if (view.recognizability) {
    meta.appendChild(element("span", "variant-recognizability", view.recognizability));
  }
  if (view.remoteness) {
    meta.appendChild(element("span", "variant-remoteness", view.remoteness));
  }
  card.appendChild(meta);
  card.appendChild(element("div", "variant-suits-line", view.suits));
  harmonyAndTones(card, view);
  const buttons = element("div", "variant-actions");
  buttons.append(
    actionButton("Play", actions.play),
    actionButton("Approve", actions.approve),
    actionButton("Reject", actions.reject, "button-danger"),
    actionButton("Reroll", actions.reroll),
  );
  card.appendChild(buttons);
  return card;
}

/* The inline Save as new motif form of a saved variant: its name, the project (the parent's to start with) and
 * Save, which calls actions.promote(row, name, projectId). Returns the elements to append. */
function promoteFields(row, actions) {
  const name = element("input");
  name.type = "text";
  name.value = row.name;
  const nameLabel = element("label", "filter-field", "Name ");
  nameLabel.appendChild(name);
  const project = element("select");
  for (const entry of actions.projects()) {
    const option = element("option", "", entry.name);
    option.value = entry.id;
    project.appendChild(option);
  }
  project.value = actions.projectId();
  const projectLabel = element("label", "filter-field", "Project ");
  projectLabel.appendChild(project);
  const save = actionButton("Save", () => actions.promote(row, name.value, project.value), "button-primary");
  return [nameLabel, projectLabel, save];
}

/* The Promoted list under the saved variants: each promoted motif as "<name> (opens it)" with its derivation.
 * open(id) opens that motif. */
function promotedList(promoted, open) {
  const box = element("div", "variant-promoted");
  if (promoted.length === 0) {
    return box;
  }
  box.appendChild(element("h3", "section-title", "Promoted"));
  const list = element("ul", "variant-promoted-list");
  for (const entry of promoted) {
    const item = element("li", "variant-promoted-item");
    const link = element("a", "clickable", VariantTree.promotedText(entry));
    link.addEventListener("click", () => open(entry.id));
    item.appendChild(link);
    if (entry.derivation) {
      item.appendChild(element("div", "variant-derivation", entry.derivation));
    }
    list.appendChild(item);
  }
  box.appendChild(list);
  return box;
}

/* One saved node: indented by depth, with its derivation, flag, kind and actions.
 * actions: {flag(id, flag), kind(id, kind), reroll(id), play(row), toggle(row)}; isOpen is whether
 * its notation is shown. The row's scoreHost is where the compact score mounts. */
function treeRow(row, actions, isOpen) {
  const item = element("li", `variant-node variant-flag-${row.flag.value}`);
  item.style.marginLeft = `${row.depth * 1.5}rem`;
  const title = element("div", "variant-node-title");
  title.appendChild(element("strong", "", row.name));
  title.appendChild(element("span", "variant-badge", `v${row.version}`));
  if (!row.isRoot) {
    title.appendChild(element("span", `variant-badge variant-flag-badge-${row.flag.value}`, row.flag.text));
  }
  item.appendChild(title);
  if (row.isRoot) {
    return item;
  }
  if (row.derivation) {
    item.appendChild(element("div", "variant-derivation", row.derivation));
  }
  item.appendChild(chipRow(row.chips));
  const meta = element("div", "variant-meta");
  if (row.remoteness) {
    meta.appendChild(element("span", "variant-remoteness", row.remoteness));
  }
  item.appendChild(meta);
  item.appendChild(element("div", "variant-suits-line", row.suits));
  harmonyAndTones(item, row);
  const buttons = element("div", "variant-actions");
  const kind = element("select");
  for (const value of VariantTree.KINDS) {
    const o = element("option", "", VariantTree.KIND_LABELS[value]);
    o.value = value;
    kind.appendChild(o);
  }
  kind.value = row.kindValue;
  kind.addEventListener("change", () => actions.kind(row.id, kind.value));
  buttons.append(
    kind,
    actionButton("Play", () => actions.play(row)),
    actionButton("Approve", () => actions.flag(row.id, "approved")),
    actionButton("Reject", () => actions.flag(row.id, "rejected"), "button-danger"),
    actionButton("Unflag", () => actions.flag(row.id, "unflagged")),
    ...(row.seed === null ? [] : [actionButton("Reroll", () => actions.reroll(row.id))]),
  );
  buttons.appendChild(actionButton(isOpen ? "Hide notation" : "Show notation", () => actions.toggle(row)));
  const promoteForm = element("div", "variant-promote-form");
  promoteForm.hidden = true;
  buttons.appendChild(
    actionButton("Save as new motif", () => {
      promoteForm.hidden = !promoteForm.hidden;
    }),
  );
  item.appendChild(buttons);
  item.appendChild(promoteForm);
  promoteForm.append(...promoteFields(row, actions));
  item.scoreHost = element("div", "variant-score");
  item.appendChild(item.scoreHost);
  return item;
}

const REJECTED_KEY = "ursatz.variants.showRejected";

function loadShowRejected() {
  try {
    return window.localStorage.getItem(REJECTED_KEY) === "1";
  } catch (error) {
    return false;
  }
}

function storeShowRejected(value) {
  try {
    window.localStorage.setItem(REJECTED_KEY, value ? "1" : "0");
  } catch (error) {
    /* The toggle still works for this page view. */
  }
}

function mount(parent, ctx) {
  const workspaces = ctx.scoreWorkspace || ScoreWorkspace;
  const section = element("section", "panel materials-variants");
  section.appendChild(element("h2", "section-title", "Variants"));
  /* The tab's one status area, above the panel (R-191). */
  const status = element("div", "motif-tab-status");
  status.setAttribute("role", "status");
  const steps = [];
  const controls = element("div", "upload-controls");
  const count = element("input");
  count.type = "number";
  count.min = "1";
  count.max = String(VariantTree.MAX_COUNT);
  count.value = String(VariantTree.DEFAULT_COUNT);
  const seed = element("input");
  seed.type = "text";
  seed.size = 10;
  seed.placeholder = "seed (random)";
  const summary = element("span", "variant-chain-summary", "Random operations");
  const generate = element("button", "button-primary", "Generate");
  generate.type = "button";
  const countLabel = element("label", "filter-field", "Count ");
  countLabel.appendChild(count);
  const rejectedLabel = element("label", "filter-field", "Show rejected ");
  const rejectedBox = element("input");
  rejectedBox.type = "checkbox";
  rejectedBox.checked = loadShowRejected();
  rejectedLabel.appendChild(rejectedBox);
  const distance = element("select");
  for (const option of VariantTree.distances()) {
    const o = element("option", "", option.text);
    o.value = option.value;
    distance.appendChild(o);
  }
  const distanceLabel = element("label", "filter-field", "Distance ");
  distanceLabel.appendChild(distance);
  const functionBoxes = new Map();
  const functionFilter = element("span", "variant-function-filter", "Only variants that suit ");
  for (const name of VariantTree.functions()) {
    const label = element("label", "filter-field", `${name} `);
    const box = element("input");
    box.type = "checkbox";
    label.appendChild(box);
    functionFilter.appendChild(label);
    functionBoxes.set(name, box);
  }
  controls.append(countLabel, distanceLabel, seed, generate, summary, rejectedLabel);
  controls.appendChild(functionFilter);

  const pickerHost = element("details", "variant-picker-host");
  pickerHost.appendChild(element("summary", "", "Choose the operations (empty: random chains)"));
  /* The Suits filter narrows the candidates and the saved variants shown, not what is generated or stored. */
  const suitsRow = element("div", "variant-suits");
  const suits = element("select");
  for (const option of VariantTree.suitsFilters()) {
    const o = element("option", "", option.text);
    o.value = option.value;
    suits.appendChild(o);
  }
  const suitsLabel = element("label", "filter-field", "Suits ");
  suitsLabel.appendChild(suits);
  suitsRow.append(suitsLabel, element("div", "piece-list-status", VariantTree.SUITS_EXPLANATION));
  const candidates = element("ol", "variant-candidates");
  const tree = element("ul", "variant-tree");
  const treeNote = element("div", "piece-list-status");
  const promotedHost = element("div");
  section.append(controls, pickerHost, suitsRow, candidates, element("h3", "section-title", "Saved variants"), treeNote, tree, promotedHost);
  parent.appendChild(status);
  parent.appendChild(section);

  let picker = null;
  let operationList = [];
  function updateSummary() {
    /* A distance is drawn from random chains, so chosen operations switch it off. */
    distance.disabled = steps.length > 0;
    if (distance.disabled) {
      distance.value = "";
    }
    summary.textContent = steps.length > 0 ? steps.map((step) => step.op).join(" then ") : "Random operations";
  }
  ctx.send(VariantTree.operationsRequest()).then((answer) => {
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not load the operations"), true);
      return;
    }
    operationList = answer.data.operations;
    if (eachOpResults) {
      drawEachOp();
    }
    picker = buildPicker(
      VariantTree.operationGroups(answer.data.operations),
      steps,
      updateSummary,
      ctx.body && ctx.body.motif ? ctx.body.motif.features : [],
    );
    pickerHost.appendChild(picker.el);
  });

  let shown = [];
  const rejectedListeners = [];
  rejectedBox.addEventListener("change", () => {
    storeShowRejected(rejectedBox.checked);
    for (const listener of rejectedListeners) {
      listener(rejectedBox.checked);
    }
  });

  /* Saves a candidate with a flag and takes it off the list. */
  async function saveCandidate(candidate, flag) {
    const answer = await ctx.send(VariantTree.saveRequest(ctx.id, candidate, flag));
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not save the variant"), true);
      return;
    }
    shown = shown.filter((other) => other !== candidate);
    drawCandidates();
    setStatus(status, `Saved ${answer.data.item.name} as ${flag}`, false);
    refreshTree();
  }

  /* Regenerates only this candidate, with the next seed. */
  async function rerollCandidate(candidate) {
    setStatus(status, "Rerolling...", false);
    const answer = await ctx.send(VariantTree.candidateRerollRequest(ctx.id, candidate));
    const next = answer.ok && Array.isArray(answer.data.variants) ? answer.data.variants[0] : null;
    if (!next) {
      setStatus(status, errorText(answer.data, "No different variant came out"), true);
      return;
    }
    shown = shown.map((other) => (other === candidate ? next : other));
    drawCandidates();
    setStatus(status, `Rerolled with seed ${next.seed}`, false);
  }

  /* Each candidate card carries a compact score. They render through a queue of VariantTree.RENDER_LIMIT, and the
   * Composer's answer is kept per candidate so a redraw does not ask again. The blob URLs live as long as the cards
   * (revoked on redraw and when the tab is left). */
  const renderQueue = VariantTree.createQueue(VariantTree.RENDER_LIMIT);
  let rendered = new Map();
  let candidateScores = [];
  let drawGeneration = 0;

  function clearCandidateScores() {
    drawGeneration++;
    for (const entry of candidateScores) {
      if (entry.workspace) {
        entry.workspace.destroy();
      }
      for (const url of entry.urls) {
        URL.revokeObjectURL(url);
      }
    }
    candidateScores = [];
  }

  async function showCandidateScore(candidate, host, entry, generation) {
    host.textContent = "Rendering...";
    let data = rendered.get(candidate);
    if (!data) {
      const answer = await ctx.send(MaterialsModel.renderRequest(VariantTree.candidateBody(ctx.body, candidate)));
      if (generation !== drawGeneration) {
        return;
      }
      if (!answer.ok) {
        host.textContent = errorText(answer.data, "Could not render the variant");
        host.classList.add("error");
        return;
      }
      data = answer.data;
      rendered.set(candidate, data);
    }
    if (generation !== drawGeneration) {
      return;
    }
    host.textContent = "";
    const xml = URL.createObjectURL(new Blob([data.musicxml], { type: "application/xml" }));
    const playback = URL.createObjectURL(new Blob([JSON.stringify(data.playback)], { type: "application/json" }));
    entry.urls = [xml, playback];
    entry.workspace = workspaces.mount(host, {
      compact: true,
      title: VariantTree.candidateName(ctx.name, candidate),
      subtitle: `candidate · seed ${candidate.seed}`,
      musicxmlUrl: xml,
      playbackUrl: playback,
    });
  }

  function drawCandidates() {
    clearCandidateScores();
    const generation = drawGeneration;
    candidates.innerHTML = "";
    for (const candidate of shown.filter((c) => VariantTree.suitsMatch(c.functions, suits.value))) {
      const entry = { workspace: null, urls: [] };
      candidateScores.push(entry);
      const card = candidateCard(candidate, {
        play: () => (entry.workspace ? entry.workspace.play() : setStatus(status, "The notation is still rendering", false)),
        approve: () => saveCandidate(candidate, "approved"),
        reject: () => saveCandidate(candidate, "rejected"),
        reroll: () => rerollCandidate(candidate),
      }, VariantTree.sourceHarmonyText(ctx.body));
      candidates.appendChild(card);
      renderQueue.add(() => (generation === drawGeneration ? showCandidateScore(candidate, card.scoreHost, entry, generation) : null));
    }
  }

  /* The saved rows whose notation is open, by item id. The set outlives refreshTree; the scores are mounted again
   * each time the tree is drawn. */
  const openRows = new Set();
  let rowScores = [];

  function clearRowScores() {
    for (const workspace of rowScores) {
      workspace.destroy();
    }
    rowScores = [];
  }

  function mountRowScore(row, host, autoplay) {
    const urls = MaterialsModel.versionScoreUrls(row.id, row.version);
    rowScores.push(
      workspaces.mount(host, {
        compact: true,
        autoplay,
        title: row.name,
        subtitle: `variant · v${row.version}`,
        musicxmlUrl: urls.musicxmlUrl,
        playbackUrl: urls.playbackUrl,
      }),
    );
  }

  function toggleNotation(row) {
    if (openRows.has(row.id)) {
      openRows.delete(row.id);
    } else {
      openRows.add(row.id);
    }
    drawTree();
  }

  /* Plays the row's score, opening its notation first when it is closed. */
  let autoplayId = null;
  function playSaved(row) {
    if (openRows.has(row.id)) {
      const index = rowScoreIds.indexOf(row.id);
      if (index >= 0) {
        rowScores[index].play();
      }
      return;
    }
    openRows.add(row.id);
    autoplayId = row.id;
    drawTree();
  }

  let savedTree = null;
  const treeActions = {
    async flag(id, flag) {
      const answer = await ctx.send(VariantTree.flagRequest(id, flag));
      setStatus(status, answer.ok ? "" : errorText(answer.data, "Could not change the flag"), !answer.ok);
      refreshTree();
    },
    async kind(id, kind) {
      const row = VariantTree.treeRows(savedTree, true, "", VariantTree.sourceHarmonyText(ctx.body)).rows.find((r) => r.id === id);
      const flag = row ? row.flag.value : "unflagged";
      const answer = await ctx.send(VariantTree.flagRequest(id, flag, kind));
      setStatus(status, answer.ok ? "" : errorText(answer.data, "Could not change the kind"), !answer.ok);
      refreshTree();
    },
    async reroll(id) {
      setStatus(status, "Rerolling...", false);
      const answer = await ctx.send(VariantTree.rerollRequest(id));
      setStatus(status, answer.ok ? "Rerolled" : errorText(answer.data, "Could not reroll"), !answer.ok);
      refreshTree();
    },
    async promote(row, name, projectId) {
      if (String(name).trim() === "") {
        setStatus(status, "Give the new motif a name", true);
        return;
      }
      const answer = await ctx.send(VariantTree.promoteRequest(row.id, name, projectId));
      if (!answer.ok) {
        setStatus(status, errorText(answer.data, "Could not save the variant as a new motif"), true);
        return;
      }
      ctx.open(row.id);
    },
    projects: () => ctx.projects,
    projectId: () => ctx.projectId,
    play: playSaved,
    toggle: toggleNotation,
  };

  let rowScoreIds = [];
  function drawTree() {
    clearRowScores();
    rowScoreIds = [];
    tree.innerHTML = "";
    const shownRows = VariantTree.treeRows(savedTree, rejectedBox.checked, suits.value, VariantTree.sourceHarmonyText(ctx.body));
    for (const row of shownRows.rows) {
      const open = !row.isRoot && openRows.has(row.id);
      const item = treeRow(row, treeActions, open);
      tree.appendChild(item);
      if (open) {
        rowScoreIds.push(row.id);
        mountRowScore(row, item.scoreHost, autoplayId === row.id);
      }
    }
    autoplayId = null;
    promotedHost.innerHTML = "";
    promotedHost.appendChild(promotedList(shownRows.promoted, ctx.open));
    const saved = shownRows.rows.length - 1;
    treeNote.textContent =
      saved <= 0 && shownRows.hidden === 0
        ? suits.value
          ? `No saved variant suits ${suits.value}.`
          : "No saved variants yet."
        : shownRows.hidden > 0
          ? `${shownRows.hidden} rejected hidden`
          : "";
  }

  async function refreshTree() {
    const answer = await ctx.send(VariantTree.treeRequest(ctx.id));
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not load the variant tree"), true);
      return;
    }
    savedTree = answer.data.tree;
    drawTree();
  }
  rejectedListeners.push(drawTree);
  suits.addEventListener("change", () => {
    drawCandidates();
    drawTree();
  });

  generate.addEventListener("click", async () => {
    const made = VariantTree.generateRequest(ctx.id, {
      count: count.value,
      seed: seed.value,
      steps,
      functions: VariantTree.functions().filter((name) => functionBoxes.get(name).checked),
      distance: distance.value,
    });
    if (made.error) {
      setStatus(status, made.error, true);
      return;
    }
    setStatus(status, "Generating...", false);
    const answer = await ctx.send(made.request);
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not generate variants"), true);
      return;
    }
    shown = Array.isArray(answer.data.variants) ? answer.data.variants : [];
    rendered = new Map();
    drawCandidates();
    setStatus(status, VariantTree.generatedNote(shown, Number(count.value), answer.data.seed, distance.value), false);
  });

  const blocked = VariantTree.noDegreesMessage(ctx.body && ctx.body.motif);
  if (blocked) {
    generate.disabled = true;
    setStatus(status, blocked, true);
  }

  /* Try every operation (R-190): each registry operation on this motif, marked Works or Wrong. The marks live in
   * the motif's op-checks file, not in a version. Scores render through the same queue as the candidates. */
  const eachOp = element("div", "variant-each-op");
  eachOp.appendChild(element("h3", "section-title", "Try every operation"));
  const eachOpControls = element("div", "upload-controls");
  const eachOpSeed = element("input");
  eachOpSeed.type = "text";
  eachOpSeed.size = 10;
  eachOpSeed.placeholder = "seed (random)";
  const eachOpRun = element("button", "button-primary", "Run");
  eachOpRun.type = "button";
  const eachOpCopy = element("button", "button-secondary", "Copy findings");
  eachOpCopy.type = "button";
  eachOpControls.append(eachOpSeed, eachOpRun, eachOpCopy);
  const eachOpList = element("div", "variant-each-op-results");
  eachOp.append(eachOpControls, eachOpList);
  section.appendChild(eachOp);

  let eachOpResults = null;
  let opChecks = {};
  let opScores = [];
  let opGeneration = 0;
  const opRendered = new Map();

  function clearOpScores() {
    opGeneration++;
    for (const entry of opScores) {
      if (entry.workspace) {
        entry.workspace.destroy();
      }
      for (const url of entry.urls) {
        URL.revokeObjectURL(url);
      }
    }
    opScores = [];
  }

  async function showOpScore(variant, op, host, entry, generation) {
    host.textContent = "Rendering...";
    let data = opRendered.get(variant);
    if (!data) {
      const answer = await ctx.send(MaterialsModel.renderRequest(VariantTree.candidateBody(ctx.body, variant)));
      if (generation !== opGeneration) {
        return;
      }
      if (!answer.ok) {
        host.textContent = errorText(answer.data, "Could not render the result");
        host.classList.add("error");
        return;
      }
      data = answer.data;
      opRendered.set(variant, data);
    }
    if (generation !== opGeneration) {
      return;
    }
    host.textContent = "";
    const xml = URL.createObjectURL(new Blob([data.musicxml], { type: "application/xml" }));
    const playback = URL.createObjectURL(new Blob([JSON.stringify(data.playback)], { type: "application/json" }));
    entry.urls = [xml, playback];
    entry.workspace = workspaces.mount(host, {
      compact: true,
      title: VariantTree.candidateName(ctx.name, variant),
      subtitle: `${op} · seed ${variant.seed}`,
      musicxmlUrl: xml,
      playbackUrl: playback,
    });
  }

  async function markOperation(op, verdict, comment, variant) {
    const next = { ...opChecks, [op]: VariantTree.makeMark(verdict, comment, variant, new Date().toISOString().slice(0, 10)) };
    const answer = await ctx.send(VariantTree.opChecksPutRequest(ctx.id, next));
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not save the mark"), true);
      return;
    }
    opChecks = answer.data.checks;
    setStatus(status, `${op} marked ${verdict}`, false);
    drawEachOp();
  }

  function eachOpEntry(entry, generation) {
    const item = element("div", "variant-each-op-entry");
    item.appendChild(element("strong", "", `${entry.label}${entry.citation ? ` (${entry.citation})` : ""}`));
    const view = VariantTree.candidateView(entry.variant, VariantTree.sourceHarmonyText(ctx.body));
    if (view.derivation) {
      item.appendChild(element("div", "variant-derivation", view.derivation));
    }
    harmonyAndTones(item, view);
    const score = { workspace: null, urls: [] };
    opScores.push(score);
    const host = element("div", "variant-score");
    item.appendChild(host);
    const mark = VariantTree.markView(opChecks[entry.op], entry.variant);
    if (mark) {
      const line = element("div", `variant-mark variant-mark-${mark.verdict}`);
      line.appendChild(element("span", "variant-badge", mark.text));
      line.appendChild(element("span", "", `${mark.comment ? `${mark.comment} ` : ""}(${mark.date})`));
      if (mark.changed) {
        line.appendChild(element("span", "variant-badge variant-mark-changed", "changed since"));
      }
      item.appendChild(line);
    }
    const comment = element("input");
    comment.type = "text";
    comment.size = 30;
    comment.maxLength = VariantTree.COMMENT_MAX;
    comment.placeholder = "comment";
    comment.value = opChecks[entry.op] ? String(opChecks[entry.op].comment || "") : "";
    const buttons = element("div", "variant-actions");
    buttons.append(
      actionButton("Play", () => (score.workspace ? score.workspace.play() : setStatus(status, "The notation is still rendering", false))),
      actionButton("Works", () => markOperation(entry.op, "works", comment.value, entry.variant)),
      actionButton("Wrong", () => markOperation(entry.op, "wrong", comment.value, entry.variant), "button-danger"),
      comment,
    );
    item.appendChild(buttons);
    renderQueue.add(() => (generation === opGeneration ? showOpScore(entry.variant, entry.op, host, score, generation) : null));
    return item;
  }

  function drawEachOp() {
    clearOpScores();
    const generation = opGeneration;
    eachOpList.innerHTML = "";
    if (!eachOpResults) {
      return;
    }
    for (const group of VariantTree.eachOpGroups(eachOpResults.variants, operationList)) {
      eachOpList.appendChild(element("h4", "section-title", group.title));
      for (const entry of group.entries) {
        eachOpList.appendChild(eachOpEntry(entry, generation));
      }
    }
    const skipped = Array.isArray(eachOpResults.skipped) ? eachOpResults.skipped : [];
    if (skipped.length > 0) {
      eachOpList.appendChild(element("h4", "section-title", "Skipped"));
      const list = element("ul", "variant-skipped");
      for (const entry of skipped) {
        list.appendChild(element("li", "", `${entry.op}: ${entry.reason}`));
      }
      eachOpList.appendChild(list);
    }
  }

  eachOpRun.addEventListener("click", async () => {
    const made = VariantTree.eachOpRequest(ctx.id, eachOpSeed.value);
    if (made.error) {
      setStatus(status, made.error, true);
      return;
    }
    setStatus(status, "Running every operation...", false);
    const answer = await ctx.send(made.request);
    if (!answer.ok) {
      setStatus(status, errorText(answer.data, "Could not run the operations"), true);
      return;
    }
    eachOpResults = { variants: answer.data.variants || [], skipped: answer.data.skipped || [], seed: answer.data.seed };
    opRendered.clear();
    drawEachOp();
    setStatus(status, `${eachOpResults.variants.length} operations ran with seed ${eachOpResults.seed}`, false);
  });
  /* The marked operations as text, for pasting into a chat. Registry order comes from the operations list. */
  eachOpCopy.addEventListener("click", async () => {
    const text = VariantTree.findingsText(
      ctx.name,
      ctx.body && ctx.body.motif,
      opChecks,
      operationList.map((operation) => operation.name),
      VariantTree.resultHarmonies(eachOpResults && eachOpResults.variants),
    );
    try {
      await navigator.clipboard.writeText(text);
      setStatus(status, "Copied the findings", false);
    } catch (error) {
      setStatus(status, "Could not copy the findings", true);
    }
  });
  ctx.send(VariantTree.opChecksRequest(ctx.id)).then((answer) => {
    if (answer.ok && answer.data.checks) {
      opChecks = answer.data.checks;
      if (eachOpResults) {
        drawEachOp();
      }
    }
  });
  if (blocked) {
    eachOpRun.disabled = true;
  }

  refreshTree();
  return {
    el: section,
    refresh: refreshTree,
    /* The tab was left: stop and free the scores. Back on the tab they are drawn again. */
    leave: () => {
      clearCandidateScores();
      clearRowScores();
      clearOpScores();
    },
    enter: () => {
      if (shown.length > 0 && candidateScores.length === 0) {
        drawCandidates();
      }
      if (savedTree) {
        drawTree();
      }
      if (eachOpResults && opScores.length === 0) {
        drawEachOp();
      }
    },
    showRejected: () => rejectedBox.checked,
    onShowRejected: (fn) => rejectedListeners.push(fn),
  };
}

export default { mount };
