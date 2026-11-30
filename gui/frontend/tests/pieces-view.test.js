/* The piece editor (views/pieces-view.js) on the fake page: its header and structure strip come from the body and the Composer's forms, a section
 * is added from the strip, Save as new version sends the body as a new version and Compose of a form with no saved request saves first, then
 * composes. Plain Node script, run through ctest (it reads the vocabulary and forms the build generates). */
import Vocabulary from "../public/core/vocabulary.js";
import PiecesModel from "../public/models/pieces-model.js";
import { buildPieceEditor } from "../public/views/pieces-view.js";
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
    "knowledge.keep-form": { ok: true, entry: { id: "user.form.chase" } },
  }),
});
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

byText(editor.el, "button", "Save as new version")[0].click();
await page.settle();
const version = page.commands("item.save")[0];
check(version !== undefined && version.target === "mat-3" && version.params.body !== undefined && saved.length === 1, "Save as new version sends the body and tells the page it is done");

byText(editor.el, "button", "Compose")[0].click();
await page.settle();
check(page.commands("item.compose").length === 1 && saved.length === 2, "Compose composes the saved form and tells the page it is done");

finish();
