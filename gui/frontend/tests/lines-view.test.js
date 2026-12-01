/* The Lines and instruments panel (views/lines-view.js) on the fake page: the controls are filled from the knowledge and from the theme's request, Apply
 * sends lines.set, lines.arrange and item.compose in that order, each against the version the one before made and the compose at the seed of the version
 * the panel started from, a refusal is said and composes nothing, and the table shows the parts and lines of the version's realization. The Piano group
 * (R-837) is a checkbox with the hands and the pedal; Apply sends lines.keyboard between lines.arrange and item.compose, with no params when the group is
 * off; the findings of the version's result are listed under the panel. Plain Node script, run through ctest. */
import ApiRequest from "../public/core/request.js";
import { mountLinesPanel } from "../public/views/lines-view.js";
import { check, finish, same } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const realization = {
  work: {
    movements: [
      {
        lines: [
          { id: "melody", role: "melody", name: "melody" },
          { id: "inner-31", role: "harmony-line", name: "harmony line" },
        ],
        parts: [
          { id: "trumpets", name: "Trumpets", instrument: "general-midi.instrument.trumpet", program: 56 },
          { id: "horns", name: "Horns", instrument: "general-midi.instrument.french-horn", program: 60 },
        ],
        assignments: [
          { id: "a-melody", line: "melody", part: "trumpets" },
          { id: "a-inner-31", line: "inner-31", part: "horns" },
        ],
      },
    ],
  },
};
let refuseSet = false;
let resultJson = { seed: 7, playability: [{ message: "the left hand spans 14 semitones at bar 2, beat 1; its hand span is 12" }, { message: "the hands cross at bar 5, beat 3" }] };
const page = await openPage({
  "POST /api/workshop/query/knowledge.patterns": {
    ok: true,
    patterns: [
      { id: "michelle.pattern.octave-pulse", name: "octave pulse", layer: "bass", character: [], user: false },
      { id: "michelle.pattern.compound-oom-pah", name: "compound oom pah", layer: "chords", character: [], user: false },
    ],
  },
  "POST /api/workshop/query/knowledge.find": (call) =>
    call.body.kind === "instrument"
      ? {
          ok: true,
          entries: [
            { id: "general-midi.instrument.horn-band", kind: "instrument", subtype: "ensemble", name: "Horn band" },
            { id: "general-midi.instrument.trumpet", kind: "instrument", name: "Trumpet" },
          ],
        }
      : { ok: true, entries: [{ id: "omt.pattern.rock-beat", kind: "pattern", subtype: "groove", name: "Rock beat" }] },
  "GET /api/materials/items/mat-1/versions/2/files/result.json": () => resultJson,
  "GET /api/materials/items/mat-1/versions/2/files/realization.json": realization,
  "POST /api/workshop/command": byCommand({
    "lines.set": () => (refuseSet ? { status: 400, body: { ok: false, error: "the groove is 4/4; the theme is 3/4", code: "request", path: "/params/lines/drums/groove" } } : { ok: true, version: 3 }),
    "lines.arrange": { ok: true, version: 4 },
    "lines.keyboard": { ok: true, version: 5 },
    "item.compose": { ok: true, version: 6 },
  }),
});
ApiRequest.rememberVersions({ id: "mat-1", current_version: 2 });
const rerenders = [];
const host = page.document.createElement("div");
page.content.appendChild(host);
const panel = mountLinesPanel(host, {
  id: "mat-1",
  item: { id: "mat-1", current_version: 2 },
  data: { body: { request: { lines: { harmony: { side: "below" }, drums: { groove: "omt.pattern.rock-beat" } }, arrangement: { ensemble: "general-midi.instrument.horn-band" }, keyboard: { hands: "lines", pedal: "chords" } } } },
  rerender: () => rerenders.push(true),
});
await page.settle();

/* The controls are filled from the request and the knowledge. */
const selects = () => host.querySelectorAll("select");
check(host.textContent.includes("Lines and instruments") && host.textContent.includes("Harmony line") && host.textContent.includes("Counter-melody"), "the panel names its controls");
check(selects()[0].value === "below" && selects().some((node) => node.value === "omt.pattern.rock-beat") && selects().some((node) => node.value === "general-midi.instrument.horn-band"), "the harmony side, the groove and the ensemble of the request are chosen");
check(page.callsTo("POST", "/api/workshop/query/knowledge.find").length === 2 && page.callsTo("POST", "/api/workshop/query/knowledge.patterns").length === 1, "the options come from knowledge.find and knowledge.patterns");

/* The Piano group is on, with the request's hands and pedal; the findings of the result are listed. */
const pianoBox = host.querySelectorAll("input").find((node) => node.type === "checkbox");
check(pianoBox !== undefined && pianoBox.checked === true && host.textContent.includes("Playable piano"), "the Piano group is a ticked checkbox for a request with a keyboard member");
check(selects().some((node) => node.value === "lines" && Array.from(node.options).map((option) => option.textContent).join() === "Playable,By line") && selects().some((node) => node.value === "chords" && Array.from(node.options).map((option) => option.textContent).join() === "As each pattern says,At every chord,None"), "the hands and the pedal selects hold the request's words with their labels");
check(host.querySelectorAll(".lines-findings li").length === 2 && host.textContent.includes("the left hand spans 14 semitones at bar 2, beat 1; its hand span is 12") && host.textContent.includes("the hands cross at bar 5, beat 3"), "the findings of the version's result are listed, one line each");

/* The parts table of the version's realization. */
const rows = host.querySelectorAll(".lines-parts tr");
check(rows.length === 3 && host.textContent.includes("Trumpets") && host.textContent.includes("general-midi.instrument.french-horn") && host.textContent.includes("harmony line"), "the table lists each part with its instrument and lines");

/* The counter-melody and a layer are added, then Apply. */
const counter = selects().find((node) => node.options && node.options.some((option) => option.textContent === "Off") && node !== selects()[0]);
counter.value = "above";
counter.dispatchEvent({ type: "change" });
byText(host, "button", "Add layer")[0].click();
const layerSelects = selects().filter((node) => node.options && node.options.some((option) => option.textContent === "Pattern"));
layerSelects[0].value = "michelle.pattern.octave-pulse";
layerSelects[0].dispatchEvent({ type: "change" });
byText(host, "button", "Apply")[0].click();
await page.settle();
const sent = page.commands();
check(sent.map((command) => command.command).join() === "lines.set,lines.arrange,lines.keyboard,item.compose", "Apply sends lines.set, lines.arrange, lines.keyboard and item.compose in that order");
check(same(sent[0].params, { lines: { harmony: { side: "below", prefer: "thirds" }, counter_melody: { side: "above" }, drums: { groove: "omt.pattern.rock-beat" }, layers: [{ pattern: "michelle.pattern.octave-pulse" }] } }), "lines.set holds the lines of the controls");
check(same(sent[1].params, { arrangement: { ensemble: "general-midi.instrument.horn-band" } }), "lines.arrange holds the ensemble");
check(same(sent[2].params, { keyboard: { hands: "lines", pedal: "chords" } }), "lines.keyboard holds the hands and the pedal of the group");
check(sent[0].base_version === 2 && sent[1].base_version === 3 && sent[2].base_version === 4 && sent[3].base_version === 5, "each command is made against the version the one before made");
check(same(sent[3].params, { seed: 7 }) && sent[3].target === "mat-1", "the compose is at the seed of the version the panel started from");
check(rerenders.length === 1 && host.textContent.includes("Applied."), "the page is drawn again with the new version");

/* A refusal is said and nothing is composed. */
ApiRequest.rememberVersions({ id: "mat-1", current_version: 5 });
refuseSet = true;
page.calls.length = 0;
byText(host, "button", "Apply")[0].click();
await page.settle();
check(page.commands().map((command) => command.command).join() === "lines.set", "a refused lines.set stops the run");
check(host.textContent.includes("the groove is 4/4; the theme is 3/4 at /params/lines/drums/groove") && rerenders.length === 1, "the refusal is said with its path and the page is not drawn again");

/* Clearing every line and the arrangement sends the clearing params. */
refuseSet = false;
resultJson = { seed: 7, playability: [] };
const clear = mountLinesPanel(page.document.createElement("div"), { id: "mat-1", item: { id: "mat-1", current_version: 2 }, data: { body: {} }, rerender() {} });
page.calls.length = 0;
ApiRequest.rememberVersions({ id: "mat-1", current_version: 2 });
await clear.apply();
check(same(page.commands().map((command) => [command.command, command.params]), [["lines.set", {}], ["lines.arrange", {}], ["lines.keyboard", {}], ["item.compose", { seed: 7 }]]), "a panel with every line off and one piano clears the lines, the arrangement and the keyboard");

/* The Piano group off writes no keyboard: ticking it shows the hands and the pedal with the defaults, and Apply sends them. */
const pianoPanel = mountLinesPanel(page.document.createElement("div"), { id: "mat-1", item: { id: "mat-1", current_version: 2 }, data: { body: { request: {} } }, rerender() {} });
await page.settle();
const pianoHost = pianoPanel.section;
const pianoCheckbox = () => pianoHost.querySelectorAll("input").find((node) => node.type === "checkbox");
check(pianoCheckbox().checked === false && pianoHost.querySelectorAll("select").every((node) => node.value !== "pattern"), "a request with no keyboard has the group off and no hands or pedal select");
check(pianoHost.textContent.includes("No playability problems"), "a result with no findings says so");
pianoCheckbox().click();
check(pianoCheckbox().checked === true && pianoHost.querySelectorAll("select").some((node) => node.value === "pattern") && pianoHost.querySelectorAll("select").some((node) => node.value === "fit"), "ticking the group shows the hands and the pedal at their defaults");
page.calls.length = 0;
ApiRequest.rememberVersions({ id: "mat-1", current_version: 2 });
await pianoPanel.apply();
check(same(page.commands().map((command) => [command.command, command.params]), [["lines.set", {}], ["lines.arrange", {}], ["lines.keyboard", { keyboard: { hands: "fit", pedal: "pattern" } }], ["item.compose", { seed: 7 }]]), "Apply with the group on sends the defaults between lines.arrange and item.compose");
resultJson = { seed: 7 };
const noKeyboard = mountLinesPanel(page.document.createElement("div"), { id: "mat-1", item: { id: "mat-1", current_version: 2 }, data: { body: {} }, rerender() {} });
await page.settle();
check(noKeyboard.section.querySelectorAll(".lines-playability").length === 0, "a result with no playability member lists nothing");

finish();
