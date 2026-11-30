/* The Presets page (views/presets-view.js) on the fake page: the list of the presets with hers marked, the editor's fields, Keep sending knowledge.add and
 * then knowledge.update, a refusal at /entry/content/tempo marking the tempo field, Delete, and Apply sending item.apply-preset and then item.compose and
 * opening the new theme. Plain Node script, run through ctest (it reads the vocabulary the build generates). */
import { renderPresetsView } from "../public/views/presets-view.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const presets = [
  { id: "michelle.preset.built", name: "built", user: false, content: { tempo: 90 } },
  { id: "user.preset.mine", name: "mine", user: true, content: { mode: "omt.material.phrygian", tempo: 168 } },
];
let tempoRefused = false;
const page = await openPage({
  "POST /api/workshop/query/knowledge.presets": { ok: true, presets },
  "POST /api/workshop/query/knowledge.patterns": { ok: true, patterns: [{ id: "michelle.pattern.octave-pulse", name: "octave pulse", layer: "bass" }] },
  "POST /api/workshop/query/composer.variant-operations": { ok: true, operations: [{ name: "augment", label: "Augment", category: "rhythm", citation: "x", params: [], forms: ["full"] }] },
  "POST /api/workshop/query/item.list": (call) =>
    call.body.type === "motif"
      ? { ok: true, items: [{ id: "mot-1", name: "Knight", project_id: "prj-1", current_version: 1 }] }
      : { ok: true, items: [{ id: "thm-1", name: "Theme", project_id: "prj-1", current_version: 2 }] },
  "POST /api/workshop/command": byCommand({
    "knowledge.add": (command) => ({ ok: true, entry: command.params.entry }),
    "knowledge.update": (command) =>
      tempoRefused
        ? { status: 400, body: { ok: false, error: "tempo must be a whole number", path: "/entry/content/tempo", code: "request" } }
        : { ok: true, entry: command.params.entry },
    "knowledge.delete": { ok: true, id: "user.preset.boss" },
    "item.apply-preset": { ok: true, item: { id: "thm-new", type: "theme", name: "Boss Knight", current_version: 1 } },
    "item.compose": { ok: true, version: 2 },
  }),
});
const opened = [];
page.setShell({ leaveWorkspace: () => {}, setActiveTool: () => {}, openItem: (type, id) => opened.push([type, id]) });

const fieldOf = (label) => page.content.querySelectorAll("label").find((node) => node.querySelector("span").textContent === label);
const control = (label) => fieldOf(label).querySelector("input") || fieldOf(label).querySelector("select");
const typeInto = (label, value) => {
  const node = control(label);
  node.value = value;
  node.dispatchEvent({ type: "change" });
};

await renderPresetsView();
await page.settle();

/* The list: built-in first, hers marked. */
const rows = page.content.querySelectorAll("tr");
check(rows.length === 3 && rows[1].textContent.includes("built") && rows[1].textContent.includes("built in") && rows[2].textContent.includes("mine") && rows[2].textContent.includes("phrygian, 168 qpm"), "the list shows the built-in preset then hers, with what each sets");
check(rows[2].querySelectorAll("td")[3].textContent === "mine", "hers is marked mine");
for (const label of ["Name", "Mode", "Tempo", "Register", "Accompaniment pattern"]) {
  check(fieldOf(label) !== undefined, `the editor has the ${label} field`);
}
check(page.content.textContent.includes("Operations (up to 4)") && page.content.textContent.includes("Rhythm jobs: contrasting") && page.content.textContent.includes("Climax"), "the editor has the operations, the rhythm jobs per function, Sounds, Chords and Climax");
check(control("Accompaniment pattern").options.map((option) => option.value).includes("michelle.pattern.octave-pulse"), "the pattern select lists the patterns");

/* Keep: a new preset is added. */
byText(page.content, "button", "Keep")[0].click();
await page.settle();
check(page.commands("knowledge.add").length === 0 && page.content.textContent.includes("Name the preset first."), "Keep with no name sends nothing");
typeInto("Name", "Boss");
typeInto("Tempo", "168");
typeInto("Mode", "omt.material.phrygian");
byText(page.content, "button", "Keep")[0].click();
await page.settle();
const added = page.commands("knowledge.add");
check(added.length === 1 && added[0].params.entry.id === "user.preset.boss" && added[0].params.entry.kind === "preset" && added[0].params.entry.subtype === "transformation", "Keep sends knowledge.add with the entry");
check(added[0].params.entry.content.tempo === 168 && added[0].params.entry.content.mode === "omt.material.phrygian" && added[0].params.entry.content.register === undefined, "the entry's content has only what was set");
check(page.content.textContent.includes("Kept as user.preset.boss."), "the page says it is kept");

/* A second Keep updates the kept preset; a refusal at the tempo marks that field. */
typeInto("Tempo", "170");
byText(page.content, "button", "Keep")[0].click();
await page.settle();
const updated = page.commands("knowledge.update");
check(updated.length === 1 && updated[0].params.id === "user.preset.boss" && updated[0].params.entry.content.tempo === 170 && page.commands("knowledge.add").length === 1, "a second Keep sends knowledge.update with the id");
tempoRefused = true;
typeInto("Tempo", "fast");
byText(page.content, "button", "Keep")[0].click();
await page.settle();
check(fieldOf("Tempo").classList.contains("field-error") && fieldOf("Tempo").textContent.includes("tempo must be a whole number") && !fieldOf("Mode").classList.contains("field-error"), "a refusal at /entry/content/tempo marks the tempo field");
tempoRefused = false;

/* Apply: the preset is made into a theme, composed and opened. */
byText(page.content, "button", "Apply")[0].click();
await page.settle();
check(page.commands("item.apply-preset").length === 0 && page.content.textContent.includes("Choose a motif or a theme"), "Apply with no target sends nothing");
const target = control("Motif or theme");
target.value = "mot-1";
target.dispatchEvent({ type: "change" });
await page.settle();
typeInto("Form", "period");
typeInto("Bars", "8");
byText(page.content, "button", "Apply")[0].click();
await page.settle(8);
const applied = page.commands("item.apply-preset");
check(applied.length === 1 && applied[0].target === "mot-1" && applied[0].params.preset === "user.preset.boss" && applied[0].params.into === "period" && applied[0].params.bars === 8, "Apply sends item.apply-preset with the motif, the preset, the form and the bars");
const composed = page.commands("item.compose");
check(composed.length === 1 && composed[0].target === "thm-new", "then item.compose of the new theme");
check(opened.length === 1 && opened[0][0] === "theme" && opened[0][1] === "thm-new", "and the new theme opens on the Themes page");

/* Apply to a theme sends neither the form nor the bars; Delete removes the kept preset. */
const again = control("Motif or theme");
again.value = "thm-1";
again.dispatchEvent({ type: "change" });
await page.settle();
check(fieldOf("Form") === undefined && fieldOf("Bars") === undefined, "the form and the bars are for a motif only");
byText(page.content, "button", "Apply")[0].click();
await page.settle(8);
check(page.commands("item.apply-preset")[1].params.into === undefined && page.commands("item.apply-preset")[1].params.bars === undefined, "Apply to a theme sends the preset alone");
byText(page.content, "button", "Delete")[0].click();
await page.settle();
check(page.commands("knowledge.delete").length === 1 && page.commands("knowledge.delete")[0].params.id === "user.preset.boss", "Delete sends knowledge.delete with the id");
check(byText(page.content, "button", "Delete").length === 0, "a draft that is not kept has no Delete");

finish();
