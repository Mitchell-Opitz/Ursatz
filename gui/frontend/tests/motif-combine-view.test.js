/* The Combine section of the motif detail's Other tab (views/motif-combine-view.js, R-808, R-813) on the fake page: this motif is part 1, the picker
 * chooses the second motif, Preview sends composer.combine with the parts (a segment and a transpose each) and shows the joined motif, Keep as motif sends
 * item.combine with a name and opens the new motif, and the parts can be moved and added. Plain Node script, run through ctest (it reads the vocabulary the
 * build generates). */
import MotifCombineView from "../public/views/motif-combine-view.js";
import { materialsState } from "../public/views/materials-common.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const motifBody = (notes, labels) => ({
  uses: [],
  motif: {
    role: "melodic",
    form: "full",
    notes,
    degrees: "1:q 3:q 5:h",
    meter: "4/4",
    key: "C minor",
    pickup: "0",
    features: [],
    analysis: { segments: { given: true, items: labels.map((label, i) => ({ label, first: i * 2, last: i * 2 + 1 })) } },
    derived: null,
  },
});
const knight = motifBody("C4:q Eb4:q G4:h", ["a", "b"]);
const hornet = motifBody("G4:q Ab4:q F4:h", ["a", "b", "c"]);
const items = [
  { id: "mat-1", type: "motif", name: "Knight", project_id: "prj-1", current_version: 2 },
  { id: "mat-2", type: "motif", name: "Hornet", project_id: "prj-1", current_version: 1 },
];
materialsState.projects = [{ id: "prj-1", name: "Work" }];

const asked = [];
let refuse = false;
const page = await openPage({
  "POST /api/workshop/query/composer.combine": (call) => {
    asked.push(call.body);
    return refuse ? { status: 400, body: { ok: false, error: "every part needs a full melodic motif in 4/4", path: "/params/parts/1" } } : { ok: true, body: hornet, derivation: "all of part 1 then b of part 2" };
  },
  "GET /api/materials/items/mat-2": { ok: true, item: { id: "mat-2", type: "motif", name: "Hornet", project_id: "prj-1", current_version: 1, versions: [{ number: 1, note: "" }] }, body: hornet },
  "GET /api/materials/items/mat-2/versions/1": { ok: true, number: 1, body: hornet },
  "POST /api/materials/render": { ok: true, musicxml: "<score-partwise/>", playback: { notes: [] } },
  "POST /api/workshop/command": byCommand({ "item.combine": { ok: true, item: { id: "mat-9", name: "Joined", current_version: 1 } } }),
});
globalThis.URL.createObjectURL = () => "blob:x";
globalThis.URL.revokeObjectURL = () => {};
globalThis.Blob = globalThis.Blob || class {};
const mounted = [];
const opened = [];
const view = MotifCombineView.mount(page.content, {
  id: "mat-1",
  item: items[0],
  body: knight,
  projectId: "prj-1",
  items: () => items,
  send: async (request) => {
    const answer = await fetch(request.url, { method: request.method, body: request.body });
    return { ok: answer.status === 200, data: await answer.json() };
  },
  scoreWorkspace: { mount: (host, options) => { mounted.push(options); return { destroy() {} }; } },
  opened: (id) => opened.push(id),
});
const text = () => page.content.textContent;
check(text().includes("Combine") && text().includes("Part 1: Knight (this motif)") && text().includes("Part 2:") && text().includes("joined to"), "the section shows this motif as part 1 joined to a second part");
check(byText(page.content, "button", "Add part").length === 1 && byText(page.content, "button", "Preview").length === 1 && byText(page.content, "button", "Keep as motif").length === 1, "it has Add part, Preview and Keep as motif");
const segments = (n) => page.content.querySelectorAll("select").filter((node) => node.getAttribute("aria-label") === `segment of part ${n}`)[0];
check(Array.from(segments(1).options).map((o) => o.value).join() === ",a,b", "part 1 offers Whole and the segments of this motif");

/* Preview with no second motif sends nothing. */
byText(page.content, "button", "Preview")[0].click();
await page.settle();
check(asked.length === 0 && text().includes("Choose the motif of part 2."), "Preview with no second motif says so and sends nothing");

/* Choose the Hornet in the picker. */
const choice = page.content.querySelectorAll(".materials-use-choice")[0];
check(Array.from(choice.options).map((o) => o.value).includes("mat-2"), "the picker offers the other motifs");
choice.value = "mat-2";
choice.dispatchEvent({ type: "change" });
await page.settle(8);
check(Array.from(segments(2).options).map((o) => o.value).join() === ",a,b,c", "part 2 offers the segments of the chosen motif");
segments(2).value = "b";
segments(2).dispatchEvent({ type: "change" });
const transpose = page.content.querySelectorAll("select").filter((node) => node.getAttribute("aria-label") === "transpose of part 2")[0];
transpose.value = "2";
transpose.dispatchEvent({ type: "change" });

byText(page.content, "button", "Preview")[0].click();
await page.settle(8);
check(asked.length === 1 && JSON.stringify(asked[0]) === JSON.stringify({ parts: [{ item_id: "mat-1", version: 2, transpose: 0 }, { item_id: "mat-2", version: 1, transpose: 2, segment: "b" }] }), "Preview sends composer.combine with the parts, a segment and a transpose each");
check(mounted.length === 1 && mounted[0].subtitle === "all of part 1 then b of part 2" && page.callsTo("POST", "/api/materials/render").length === 1, "it renders the joined motif and shows its score with the derivation");

/* Keep needs a name, then sends item.combine and opens the new motif. */
byText(page.content, "button", "Keep as motif")[0].click();
await page.settle();
check(page.commands("item.combine").length === 0 && text().includes("Name the new motif"), "Keep with no name sends nothing");
const name = page.content.querySelectorAll("input").find((node) => node.placeholder === "Name of the new motif");
name.value = "Knight vs Hornet";
byText(page.content, "button", "Keep as motif")[0].click();
await page.settle(8);
const combine = page.commands("item.combine")[0];
check(combine !== undefined && combine.params.name === "Knight vs Hornet" && combine.params.project_id === "prj-1" && combine.params.parts.length === 2 && combine.params.parts[1].segment === "b", "Keep sends item.combine with the parts, the name and the project");
check(opened.length === 1 && opened[0] === "mat-9", "and opens the new motif");

/* Order, more parts and a refusal. */
byText(page.content, "button", "Up")[0].click();
check(view.parts[0].ref.item_id === "mat-2" && view.parts[1].self === true, "Up moves part 2 above this motif");
byText(page.content, "button", "Add part")[0].click();
check(view.parts.length === 3 && byText(page.content, "button", "Remove").length === 2, "Add part adds a third part; the parts other than this motif can be removed");
byText(page.content, "button", "Remove")[1].click();
check(view.parts.length === 2 && view.parts[0].ref.item_id === "mat-2", "Remove takes the third part away");
refuse = true;
byText(page.content, "button", "Preview")[0].click();
await page.settle(8);
check(text().includes("every part needs a full melodic motif in 4/4"), "a refusal of the join is shown");

finish();
