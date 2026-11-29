/* The Patterns page (views/patterns-view.js) on the fake page: the list comes from knowledge.patterns (a layer filter narrows it), Hear posts the
 * progression request with the selected pattern and mounts the score, Extract posts knowledge.extract and shows the figure, Keep sends knowledge.add and
 * reloads the list, and the refusals are said. Plain Node script, run through ctest. */
import { renderPatternsView, setPatternsScore } from "../public/views/patterns-view.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

let patterns = [
  { id: "michelle.pattern.octave-pulse", name: "octave pulse", layer: "bass", character: [], user: false },
  { id: "michelle.pattern.arpeggio-eight", name: "eight-note arpeggio", layer: "chords", character: [], user: false },
];
const extracted = {
  id: "user.pattern.field-left-hand",
  kind: "pattern",
  subtype: "accompaniment",
  name: "field-left-hand",
  content: { grid: "eighth", compound: true, layer: "arpeggio", steps: [{ role: "root", octave: 0 }, { role: "third", octave: 1 }, "rest"], by_meter: {} },
};
const heard = { ok: true, key: "C major", musicxml: "<score-partwise/>", playback: { notes: [] } };
const page = await openPage({
  "POST /api/workshop/query/knowledge.patterns": () => ({ ok: true, patterns }),
  "POST /api/workshop/query/library.list": { ok: true, pieces: [{ id: "pce-1", filename: "nocturne.musicxml" }] },
  "POST /api/workshop/query/composer.progression": heard,
  "POST /api/workshop/query/knowledge.extract": (call) => (call.body.name === "taken" ? { status: 400, body: { ok: false, error: "bars out of order", code: "request" } } : { ok: true, entry: extracted }),
  "POST /api/workshop/command": byCommand({
    "knowledge.add": () => {
      patterns = [...patterns, { id: extracted.id, name: extracted.name, layer: "arpeggio", character: [], user: true }];
      return { ok: true, entry: extracted };
    },
  }),
});
page.setShell({});
globalThis.URL.createObjectURL = globalThis.URL.createObjectURL || (() => "blob:test");
globalThis.URL.revokeObjectURL = globalThis.URL.revokeObjectURL || (() => {});
const mounted = [];
setPatternsScore((host, options) => {
  mounted.push(options);
  return { destroy() {} };
});

await renderPatternsView();
await page.settle();
check(page.content.textContent.includes("Patterns") && page.content.querySelectorAll(".patterns-table tr").length === 3, "the page lists the two patterns under a header row");
check(page.content.textContent.includes("octave pulse") && page.content.textContent.includes("built in"), "built-in patterns are marked");

const filter = page.content.querySelectorAll(".patterns-list select")[0];
filter.value = "bass";
filter.dispatchEvent({ type: "change" });
await page.settle();
check(page.content.querySelectorAll(".patterns-table tr").length === 2 && !page.content.textContent.includes("eight-note arpeggio"), "the layer filter narrows the list to bass");
const bass = page.content.querySelectorAll(".patterns-list select")[0];
bass.value = "";
bass.dispatchEvent({ type: "change" });
await page.settle();
check(page.content.querySelectorAll(".patterns-table tr").length === 3, "clearing the filter lists every pattern again");

byText(page.content, "button", "Hear")[0].click();
await page.settle();
check(page.callsTo("POST", "/api/workshop/query/composer.progression").length === 0 && page.content.textContent.includes("Choose a pattern"), "Hear with no pattern chosen sends nothing");

const radios = page.content.querySelectorAll(".patterns-table input");
radios[0].checked = true;
radios[0].dispatchEvent({ type: "change" });
await page.settle();
byText(page.content, "button", "Hear")[0].click();
await page.settle();
const hears = page.callsTo("POST", "/api/workshop/query/composer.progression");
check(hears.length === 1 && hears[0].body.accompaniment.pattern.startsWith("michelle.pattern.") && hears[0].body.palette.chords.length === 4, "Hear posts the progression with the chosen pattern");
check(mounted.length === 1 && mounted[0].subtitle === "accompaniment pattern" && mounted[0].musicxmlUrl.length > 0 && mounted[0].playbackUrl.length > 0, "the score is mounted from the answer's MusicXML and playback");

const inputs = page.content.querySelectorAll(".patterns-extract input");
const piece = page.content.querySelectorAll(".patterns-extract select")[0];
check(piece.options.map((option) => option.value).join() === ",pce-1", "the Library's pieces are offered");
byText(page.content, "button", "Extract")[0].click();
await page.settle();
check(page.callsTo("POST", "/api/workshop/query/knowledge.extract").length === 0 && page.content.textContent.includes("Choose a library piece first."), "Extract with no piece sends nothing");
piece.value = "pce-1";
piece.dispatchEvent({ type: "change" });
inputs[0].value = "0";
inputs[1].value = "1";
inputs[2].value = "2-5";
inputs[3].value = "field-left-hand";
for (const input of [inputs[0], inputs[1], inputs[2], inputs[3]]) {
  input.dispatchEvent({ type: "change" });
}
byText(page.content, "button", "Extract")[0].click();
await page.settle();
const posted = page.callsTo("POST", "/api/workshop/query/knowledge.extract");
check(posted.length === 1 && posted[0].body.piece === "pce-1" && posted[0].body.bars === "2-5" && posted[0].body.staff === 1 && posted[0].body.part === 0 && posted[0].body.name === "field-left-hand", "Extract posts the form's params");
check(page.content.textContent.includes("user.pattern.field-left-hand: eighth grid, layer arpeggio") && page.content.textContent.includes("root@0 third@1 rest"), "the entry is shown with its steps");

byText(page.content, "button", "Keep")[0].click();
await page.settle();
const kept = page.commands("knowledge.add")[0];
check(kept !== undefined && kept.params.entry.id === "user.pattern.field-left-hand", "Keep sends knowledge.add with the entry");
check(page.content.textContent.includes("Kept as user.pattern.field-left-hand.") && page.content.textContent.includes("field-left-hand") && page.content.textContent.includes("mine"), "the list reloads and shows hers");

finish();
