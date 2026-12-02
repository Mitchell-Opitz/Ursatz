/* The piece editor (views/pieces-view.js) on the fake page: its header and structure strip come from the body and the Composer's forms, a section
 * is added from the strip, Save as new version sends the body as a new version and Compose of a form with no saved request saves first, then
 * composes. A section's Accompaniment select lists the vocabulary's patterns after "The piece's" (value empty) and the Lines panel of a result (its piano group
 * included) sends lines.set, lines.arrange, lines.keyboard, then item.compose (R-837, R-849). Plain Node script, run through ctest (it reads the vocabulary and forms the build generates). */
import fs from "fs";
import path from "path";
import { fileURLToPath } from "url";
import Vocabulary from "../public/core/vocabulary.js";
import PiecesModel from "../public/models/pieces-model.js";
import { buildPieceEditor, buildPieceResult } from "../public/views/pieces-view.js";
import ApiRequest from "../public/core/request.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const page = await openPage({
  "POST /api/workshop/query/knowledge.forms": () => ({
    ok: true,
    forms: [{ id: "user.form.chase", name: "Chase loop", meter: "3/4", sections: [{ id: "x", role: "intro", letter: "I", bars: 2 }, { id: "y", role: "body", letter: "A", bars: 8 }] }],
  }),
  "POST /api/workshop/command": byCommand({
    "item.save": { ok: true, item: { id: "mat-3", current_version: 2 }, version: 2 },
    "item.compose": { ok: true, version: 3 },
    "lines.set": { ok: true, version: 4 },
    "lines.arrange": { ok: true, version: 4 },
    "lines.keyboard": { ok: true, version: 4 },
    "knowledge.keep-form": { ok: true, entry: { id: "user.form.chase" } },
    "section.set": (command) =>
      command.params.blueprint.bars[1] && command.params.blueprint.bars[1].chords === "BAD"
        ? { status: 422, body: { ok: false, error: "unknown chord 'BAD'", path: "/params/blueprint/bars/1/chords" } }
        : { ok: true, version: 4, sections: ["a", "t"] },
  }),
});
/* the score of a result draws on a canvas: the fake document gives it a context that measures text */
const makeElement = page.document.createElement;
page.document.createElement = (tag) => {
  const node = makeElement(tag);
  if (tag === "canvas") {
    node.getContext = () => ({ font: "", measureText: (text) => ({ width: String(text).length * 7 }) });
  }
  return node;
};
globalThis.ResizeObserver = class {
  observe() {}
  unobserve() {}
  disconnect() {}
};
const statusEl = page.document.createElement("div");
const saved = [];
const editor = buildPieceEditor({
  id: "mat-3",
  version: 1,
  title: "Suite",
  body: { uses: [], request: {} },
  usesStatus: [],
  items: [],
  statusEl,
  saved: (answer) => saved.push(answer),
});
page.content.appendChild(editor.el);

check(Vocabulary.forms().length > 0 && editor.el.querySelectorAll("select").length > 0, "the editor shows the Composer's forms and the structure selects");
/* The structure strip of a form whose request lists its sections (the game loop): one lane for each of its four parts (intro, body, turnaround and
   ending), the body with its first section; each lane has an Add section button, and the one of the body adds a section to the state. */
check(editor.state.form === "game-loop" && editor.state.sections.length === 1, "the piece starts on the game loop with one section");
check(editor.el.querySelectorAll(".piece-strip").length === 1 && editor.el.querySelectorAll(".piece-lane").length === 4, "the strip has one lane for each of the four parts");
const before = editor.state.sections.length;
const add = byText(editor.el, "button", "Add section");
check(add.length === 4, "each lane has an Add section button");
add[1].click();
check(editor.state.sections.length === before + 1, "Add section of the body adds a section to the form state");

/* R-805: the section editor's connecting move, smoothness and accents; the strip's Add before, Add after and Add connecting phrase after. */
const selectWith = (root, label) => Array.from(root.querySelectorAll("select")).find((el) => Array.from(el.options).some((option) => option.textContent === label));
const moveSelect = selectWith(editor.el, "No connecting move");
check(moveSelect !== undefined && Array.from(moveSelect.options).map((option) => option.value).join(",") === ",pivot,common-tone,chromatic,direct", "the move select lists the Composer's moves and none");
const smoothSelect = selectWith(editor.el, "Default") && Array.from(editor.el.querySelectorAll("select")).find((el) => Array.from(el.options).map((option) => option.value).join(",") === ",smooth,abrupt");
check(smoothSelect !== undefined, "and the smoothness select lists smooth and abrupt");
check(editor.el.querySelectorAll(".accent-toggle").length === 8, "a 4/4 bar has eight accent toggles, one for each eighth");
const toggles = editor.el.querySelectorAll(".accent-toggle");
toggles[0].click();
toggles[3].click();
const shown = editor.state.sections.find((entry) => entry.accents.length > 0);
check(shown !== undefined && JSON.stringify(shown.accents) === '["0","3/2"]', "the toggles write the accents as beats of the bar");
moveSelect.value = "chromatic";
moveSelect.dispatchEvent({ type: "input" });
check(shown.connect && shown.connect.move === "chromatic" && editor.el.querySelectorAll(".piece-block.connecting").length === 1, "the move makes the section a connecting phrase in the strip");
const count = editor.state.sections.length;
byText(editor.el, "button", "Add after")[0].click();
check(editor.state.sections.length === count + 1, "Add after adds a section next to the selected one");
byText(editor.el, "button", "Add before")[0].click();
check(editor.state.sections.length === count + 2, "Add before another");
byText(editor.el, "button", "Add connecting phrase after")[0].click();
check(editor.state.sections.length === count + 3 && editor.state.sections.some((entry) => entry.connect && entry.connect.smoothness === "smooth" && entry.beats === 16), "Add connecting phrase after adds a 4-bar smooth phrase");

/* R-837: a game loop section's Accompaniment select lists the vocabulary's patterns after the piece's own, and the choice is the section's state. */
const accompanimentSelect = selectWith(editor.el, "The piece's");
check(accompanimentSelect !== undefined && accompanimentSelect.options[0].value === "" && Array.from(accompanimentSelect.options).slice(1).map((option) => option.value).join() === Vocabulary.list("accompaniment_patterns").map((pattern) => pattern.value).join(), "the select lists the piece's own, then the vocabulary's patterns");
accompanimentSelect.value = "alberti";
accompanimentSelect.dispatchEvent({ type: "input" });
const accompanied = editor.state.sections.filter((entry) => entry.accompaniment === "alberti");
check(accompanied.length === 1, "choosing a pattern sets the selected section's accompaniment");
accompanied[0].accompaniment = "";

/* her forms: the select lists them under My forms, and choosing one gives the piece its sections */
await page.settle();
const formSelect = selectWith(editor.el, "Chase loop");
check(formSelect !== undefined, "the form select lists her forms from knowledge.forms");
formSelect.value = "form:user.form.chase";
formSelect.dispatchEvent({ type: "input" });
check(editor.state.meter === "3/4" && editor.state.sections.length === 2 && editor.state.sections[1].beats === 24, "choosing one gives the piece its meter and sections");
check(editor.el.querySelectorAll(".accent-toggle").length === 6, "a 3/4 bar has six accent toggles");

/* Save as my form sends knowledge.keep-form for the shown version */
const inputs = editor.el.querySelectorAll("input");
const nameBox = inputs.find((el) => el.placeholder === "Form name");
const slugBox = inputs.find((el) => el.placeholder === "form-slug");
nameBox.value = "Chase loop";
slugBox.value = "chase-loop";
byText(editor.el, "button", "Save as my form")[0].click();
await page.settle();
const kept = page.commands("knowledge.keep-form")[0];
check(kept !== undefined && kept.params.item === "mat-3" && kept.params.version === 1 && kept.params.slug === "chase-loop" && kept.params.name === "Chase loop", "Save as my form sends knowledge.keep-form for the shown version");
slugBox.value = "Not A Slug";
byText(editor.el, "button", "Save as my form")[0].click();
await page.settle();
check(page.commands("knowledge.keep-form").length === 1 && statusEl.textContent.includes("slug"), "a slug that is no slug is refused on the page");

/* A sized form (the ternary at 24 bars) has the Composer's sections of its size: one lane holding a block for each. */
const sized = buildPieceEditor({
  id: "mat-4",
  version: 1,
  title: "Ternary",
  body: { uses: [], request: { form: "ternary", bars: 24 } },
  usesStatus: [],
  items: [],
  statusEl,
  saved: () => {},
});
page.content.appendChild(sized.el);
const planned = PiecesModel.sectionsOf(PiecesModel.formOf(sized.state.form), sized.state.bars, sized.state.count);
check(planned.length === 3, "the ternary at 24 bars has three sections");
check(sized.el.querySelectorAll(".piece-lane").length === 1 && sized.el.querySelectorAll(".piece-block").length === planned.length, "the strip draws one block for each");
check(byText(sized.el, "button", "Add section").length === 0, "a sized form has no Add section button");
const overlaySelects = Array.from(sized.el.querySelectorAll("select")).filter((el) => Array.from(el.options).some((option) => option.textContent === "The piece's"));
check(overlaySelects.length === 2, "each section of the ternary that does not return another has an Accompaniment select");
overlaySelects[1].value = "michelle.pattern.arpeggio-wave";
overlaySelects[1].dispatchEvent({ type: "input" });
check(sized.state.overlays.some((entry) => entry.accompaniment === "michelle.pattern.arpeggio-wave" && entry.name === "B"), "choosing a pattern sets the overlay's accompaniment");

byText(editor.el, "button", "Save as new version")[0].click();
await page.settle();
const version = page.commands("item.save")[0];
check(version !== undefined && version.target === "mat-3" && version.params.body !== undefined && saved.length === 1, "Save as new version sends the body and tells the page it is done");

byText(editor.el, "button", "Compose")[0].click();
await page.settle();
check(page.commands("item.compose").length === 1 && saved.length === 2, "Compose composes the saved form and tells the page it is done");

/* R-806: a composed section with a blueprint shows its bars as a table, and Keep this blueprint sends section.set with it */
{
  const summary = JSON.parse(JSON.stringify(JSON.parse(fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), "fixtures", "piece-summary.json"), "utf8"))));
  summary.versions.loop.sections[1].blueprint = { bars: [{ chords: "I" }, { chords: "II", anchors: [{ at: "3", pitch: "G4" }] }, { chords: "IV", rhythm: "x:q. x:q. x:q" }, { chords: "V7" }] };
  const reloaded = [];
  const result = buildPieceResult({
    id: "mat-3",
    version: 3,
    piece: { uses: [], request: { schema: "ursatz-piece-request", schema_version: 2, form: "game-loop", key: "D", material: "omt.material.natural-minor", meter: "4/4", sections: [{ id: "a", part: "body", beats: 32, fill: { kind: "empty" } }] }, result: { seed: 7, summary, files: [] } },
    nameOf: () => "",
    title: "Suite",
    statusEl,
    saved: (answer) => reloaded.push(answer),
  });
  page.content.appendChild(result);
  const table = result.querySelectorAll(".piece-blueprint");
  check(table.length === 1 && table[0].querySelectorAll("tr").length === 5 && table[0].querySelectorAll("input").length === 20, "a section with a blueprint has a table: a row for each bar and a cell for each member");
  const cells = table[0].querySelectorAll("input");
  check(cells[0].value === "I" && cells[8].value === "3 G4" && cells[9].value === "", "its cells hold the chords and the anchors as written");
  cells[5].value = "II7";
  cells[5].dispatchEvent({ type: "input" });
  byText(table[0], "button", "Keep this blueprint")[0].click();
  await page.settle();
  const sent = page.commands("section.set");
  check(sent.length === 1 && sent[0].target === "mat-3" && sent[0].params.id === "a" && sent[0].params.blueprint.bars[1].chords === "II7" && sent[0].base_version === 3 && reloaded.length === 1,
    "Keep this blueprint sends section.set with the edited blueprint and the page reloads");
  cells[5].value = "BAD";
  cells[5].dispatchEvent({ type: "input" });
  byText(table[0], "button", "Keep this blueprint")[0].click();
  await page.settle();
  check(reloaded.length === 1 && cells[5].classList.contains("field-invalid") && statusEl.textContent.includes("unknown chord"), "a refusal at a bar's member marks that cell");
  check(buildPieceResult({ id: "mat-3", version: 3, piece: { uses: [], request: {}, result: { seed: 7, summary: JSON.parse(fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), "fixtures", "piece-summary.json"), "utf8")), files: [] } }, nameOf: () => "", title: "Suite" }).querySelectorAll(".piece-blueprint").length === 0,
    "a result with no blueprint and no way to save has no table");
}

/* R-837, R-849: the Lines panel of a result, with its piano group: its hands and pedal come from the request, the findings of the result are listed, and Apply
   sends lines.set, lines.arrange, lines.keyboard, then item.compose at the seed of the result. */
{
  const summary = JSON.parse(fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), "fixtures", "piece-summary.json"), "utf8"));
  const reloaded = [];
  const request = { schema: "ursatz-piece-request", schema_version: 2, form: "game-loop", key: "D", material: "omt.material.natural-minor", meter: "4/4", sections: [{ id: "a", part: "body", beats: 32, fill: { kind: "empty" } }], keyboard: { hands: "lines", pedal: "none" } };
  const result = buildPieceResult({
    id: "mat-3",
    version: 3,
    piece: { uses: [], request, result: { seed: 7, summary, files: [], playability: [{ message: "the left hand spans 15 semitones at bar 1, beat 1; its hand span is 12" }] } },
    nameOf: () => "",
    title: "Suite",
    statusEl,
    saved: (answer) => reloaded.push(answer),
  });
  page.content.appendChild(result);
  await page.settle();
  const panel = result.querySelectorAll(".lines-panel");
  check(panel.length === 1 && panel[0].textContent.includes("Playable piano") && panel[0].querySelectorAll("input").some((node) => node.type === "checkbox" && node.checked), "a current version's result has a Lines panel with the piano group on for a request with a keyboard");
  check(panel[0].querySelectorAll("select").some((node) => node.value === "lines") && panel[0].querySelectorAll("select").some((node) => node.value === "none"), "its hands and pedal are the request's");
  check(panel[0].querySelectorAll(".lines-findings li").length === 1 && panel[0].textContent.includes("the left hand spans 15 semitones at bar 1, beat 1"), "the findings of the result are listed");
  ApiRequest.rememberVersions({ id: "mat-3", current_version: 3 });
  page.calls.length = 0;
  byText(panel[0], "button", "Apply")[0].click();
  await page.settle();
  const sentKeyboard = page.commands();
  check(sentKeyboard.map((command) => command.command).join() === "lines.set,lines.arrange,lines.keyboard,item.compose" && sentKeyboard[2].target === "mat-3" && sentKeyboard[2].params.keyboard.hands === "lines" && sentKeyboard[2].params.keyboard.pedal === "none" && sentKeyboard[3].params.seed === 7 && reloaded.length === 1,
    "Apply sends lines.set, lines.arrange, lines.keyboard, then item.compose at the seed of the result, and the page reloads");
  check(buildPieceResult({ id: "mat-3", version: 3, piece: { uses: [], request, result: { seed: 7, summary, files: [] } }, nameOf: () => "", title: "Suite" }).querySelectorAll(".lines-panel").length === 0, "a result that cannot be changed (a read only version) has no Lines panel");
}

/* the score of the result keeps timers running: the script ends when the checks are done */
/* A blueprint fill keeps its blueprint and its motif through the editor (R-811, B9 of P72): it is not lost on save, choosing Blueprint starts from the
   section's current blueprint, and a motif picker is shown for it. */
const blueprint = { bars: [{ chords: "I" }, { chords: "V" }] };
const blueprintEditor = buildPieceEditor({
  id: "mat-5",
  version: 1,
  title: "Blueprint piece",
  body: {
    uses: [],
    request: {
      schema: "ursatz-piece-request",
      schema_version: 2,
      form: "game-loop",
      key: "D",
      material: "omt.material.natural-minor",
      meter: "4/4",
      sections: [{ id: "a", part: "body", beats: 32, fill: { kind: "blueprint", blueprint, motive: { $item: { item_id: "mot-1", version: 1 } } } }],
    },
  },
  usesStatus: [],
  items: [{ id: "mot-1", type: "motif", name: "Knight", project_id: "prj-1", current_version: 1 }],
  statusEl,
  saved: () => {},
});
page.content.appendChild(blueprintEditor.el);
const kept_fill = blueprintEditor.state.sections[0].fill;
check(kept_fill.kind === "blueprint" && JSON.stringify(kept_fill.blueprint) === JSON.stringify(blueprint) && kept_fill.item_id === "mot-1" && kept_fill.version === 1, "a blueprint fill keeps its blueprint and its motif in the editor's state");
check(blueprintEditor.el.querySelectorAll(".theme-motif-picker").length >= 1, "the motif picker is shown for a blueprint fill");
const fillSelect = selectWith(blueprintEditor.el, "Blueprint");
check(fillSelect !== undefined && fillSelect.value === "blueprint", "the fill select shows Blueprint");
fillSelect.value = "blueprint";
fillSelect.dispatchEvent({ type: "input" });
check(JSON.stringify(blueprintEditor.state.sections[0].fill.blueprint) === JSON.stringify(blueprint) && blueprintEditor.state.sections[0].fill.item_id === "mot-1", "choosing Blueprint again keeps the section's blueprint and motif");
byText(blueprintEditor.el, "button", "Save as new version")[0].click();
await page.settle();
const savedBlueprint = page.commands("item.save").pop();
const savedFill = savedBlueprint.params.body.request.sections[0].fill;
check(savedFill.kind === "blueprint" && JSON.stringify(savedFill.blueprint) === JSON.stringify(blueprint) && savedFill.motive.$item.item_id === "mot-1" && savedFill.motive.$item.version === 1, "the saved version keeps the blueprint and the motive of the fill");
fillSelect.value = "motif";
fillSelect.dispatchEvent({ type: "input" });
check(blueprintEditor.state.sections[0].fill.kind === "motif" && blueprintEditor.state.sections[0].fill.item_id === "mot-1", "a blueprint fill's motif goes to a motif fill");
const motifSelect = selectWith(blueprintEditor.el, "Blueprint");
motifSelect.value = "blueprint";
motifSelect.dispatchEvent({ type: "input" });
check(blueprintEditor.state.sections[0].fill.kind === "blueprint" && blueprintEditor.state.sections[0].fill.blueprint === null && blueprintEditor.state.sections[0].fill.item_id === "mot-1", "a motif fill changed to Blueprint has no blueprint yet and keeps its motif");


/* R-849: a section has a Dynamic select (None, then the six levels), and choosing one sets the section's dynamic. */
const dynamicSelect = selectWith(editor.el, "Fortissimo");
check(dynamicSelect !== undefined && Array.from(dynamicSelect.options).map((option) => option.value).join() === ",pp,p,mp,mf,f,ff", "a section has a Dynamic select that lists None and the six levels");
dynamicSelect.value = "ff";
dynamicSelect.dispatchEvent({ type: "input" });
check(editor.state.sections.some((entry) => entry.dynamic === "ff"), "choosing a level sets the section's dynamic");
dynamicSelect.value = "";
dynamicSelect.dispatchEvent({ type: "input" });
check(editor.state.sections.every((entry) => !entry.dynamic), "None clears it");


finish();
process.exit(process.exitCode || 0);
