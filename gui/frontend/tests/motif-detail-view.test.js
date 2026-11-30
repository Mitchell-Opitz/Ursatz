/* The motif editor of the motif detail page (views/motif-detail-view.js) on the fake page: its fields come from the body of a motif, its values are what
 * the fields hold, and Save as new version sends the body as a new version of the motif with the note typed; the motif page shows the tabs of a motif.
 * Plain Node script, run through ctest (it reads the vocabulary the build generates). */
import MaterialsModel from "../public/models/materials-model.js";
import MotifDetailView, { buildMotifEditor, buildMotifSaveControls } from "../public/views/motif-detail-view.js";
import { sendMaterialsRequest } from "../public/views/materials-common.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const page = await openPage({
  "POST /api/workshop/command": byCommand({ "item.save": { ok: true, item: { id: "mat-1", current_version: 2 }, version: 2 } }),
});
const store = {};
globalThis.localStorage = { getItem: (key) => (key in store ? store[key] : null), setItem: (key, value) => { store[key] = value; } };

const body = {
  uses: [],
  motif: { role: "melodic", form: "full", notes: "C4:e Eb4:e G4:e Eb4:e C4:e Eb4:e G4:e C5:e", meter: "4/4", key: "C minor", pickup: "0", features: [], analysis: null, derived: null },
};

/* The editor shows the body: the role, the form and the notes of the motif, and gives them back as the values it holds. */
const statusEl = page.document.createElement("div");
const editor = buildMotifEditor(body, MaterialsModel.motifTabStatus(statusEl));
page.content.appendChild(editor.el);
const values = editor.values();
check(values.role === "melodic" && values.form === "full" && values.meter === "4/4", "the editor's values are the body's role, form and meter");
check(values.notes === body.motif.notes, "and its notes");
const notes = editor.el.querySelector("textarea");
check(notes.value === body.motif.notes, "the notes field shows the notes");

/* Save as new version sends the body (with the notes typed) as a new version of the motif, and the note with it. */
let answered = null;
const controls = buildMotifSaveControls(editor, statusEl, "Save as new version", true, async (typed, note) => {
  answered = await sendMaterialsRequest(MaterialsModel.buildSaveMotifRequest({ id: "mat-1", note, body: MaterialsModel.buildMotifBody(typed, body) }));
  return answered;
});
page.content.appendChild(controls);
notes.value = "C4:q Eb4:e G4:e C5:h";
controls.querySelector("input").value = "shorter";
byText(controls, "button", "Save as new version")[0].click();
await page.settle();
const saved = page.commands("item.save")[0];
check(saved !== undefined && saved.target === "mat-1", "Save as new version sends item.save for the motif");
check(saved.params.body.motif.notes === "C4:q Eb4:e G4:e C5:h" && saved.params.body.motif.role === "melodic", "the body carries the notes typed");
check(saved.params.note === "shorter", "and the version note");
check(answered && answered.ok === true, "the answer comes back to the page");

/* The page of a motif: the four tabs, the Motif tab open, built from the item. */
const item = { id: "mat-1", type: "motif", name: "Source", project_id: "prj-1", current_version: 1, versions: [{ number: 1, created_at: "2026-11-01T10:00:00Z", note: "" }] };
const detail = page.document.createElement("div");
const nameInput = page.document.createElement("input");
nameInput.value = "Source";
MotifDetailView.render(detail, {
  id: "mat-1",
  item,
  data: { item, body, used_by: [], subjects: [], variants: [] },
  nameInput,
  projectSelect: page.document.createElement("select"),
  analysisError: null,
  rerender: () => {},
});
const labels = detail.querySelectorAll(".analysis-tabs button").map((b) => b.textContent);
check(labels.join() === MaterialsModel.MOTIF_TABS.map((t) => t.label).join(), "the page has the motif tabs");
check(labels.join() === "Motif,Variants,Family,Used by,Other", "the tabs are Motif, Variants, Family, Used by and Other");

/* The Other tab holds Combine and Use in a piece section; the section picker sends section.set with the motif as the section's motive. */
page.routes["POST /api/workshop/query/item.list"] = { ok: true, items: [{ id: "pce-1", name: "Knight piece", type: "piece", project_id: "prj-1", current_version: 3 }] };
page.routes["POST /api/workshop/query/item.get"] = {
  ok: true,
  item: { id: "pce-1", name: "Knight piece", type: "piece", project_id: "prj-1", current_version: 3 },
  body: { uses: [], request: { schema_version: 2, form: "game-loop", sections: [{ id: "a", fill: { kind: "motif" } }, { id: "b", fill: { kind: "motif" } }] } },
};
page.routes["POST /api/workshop/command"] = byCommand({ "section.set": { ok: true, version: 4, sections: ["a", "b"] } });
const otherDetail = page.document.createElement("div");
page.content.appendChild(otherDetail);
MotifDetailView.render(otherDetail, {
  id: "mat-1",
  item,
  data: { item, body, used_by: [], subjects: [], variants: [], uses_status: [] },
  nameInput,
  projectSelect: page.document.createElement("select"),
  analysisError: null,
  allItems: [item],
  statusEl: page.document.createElement("div"),
  rerender: () => {},
});
byText(otherDetail, "button", "Other")[0].click();
await page.settle(8);
check(otherDetail.textContent.includes("Combine") && otherDetail.textContent.includes("Use in a piece section"), "the Other tab holds Combine and Use in a piece section");
const pickers = otherDetail.querySelectorAll(".materials-use-in-piece select");
check(pickers.length === 2 && Array.from(pickers[0].options).map((o) => o.value).includes("pce-1"), "the section picker lists the pieces");
byText(otherDetail, "button", "Use in section")[0].click();
await page.settle();
check(page.commands("section.set").length === 0 && otherDetail.textContent.includes("Choose a piece and one of its sections first."), "Use in section with nothing chosen sends nothing");
pickers[0].value = "pce-1";
pickers[0].dispatchEvent({ type: "change" });
await page.settle(8);
check(Array.from(pickers[1].options).map((o) => o.value).join() === ",a,b", "choosing a piece lists its sections");
pickers[1].value = "b";
byText(otherDetail, "button", "Use in section")[0].click();
await page.settle(8);
const setCommand = page.commands("section.set")[0];
check(setCommand !== undefined && setCommand.target === "pce-1" && setCommand.params.id === "b" && setCommand.params.motive.item_id === "mat-1" && setCommand.params.motive.version === 1, "the picker sends section.set with the motif and its version as the section's motive");
check(otherDetail.textContent.includes("Section b takes this motif (v1)."), "and says the section takes it");

finish();
