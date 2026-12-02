/* The Passes panel of a game loop piece (views/passes-view.js) on the fake page: its controls are filled from the request and the vocabulary, Apply sends
 * lines.passes (the passes the controls hold, or no params for no passes) and then item.compose at the seed of the version the panel started from, a problem
 * is said and sends nothing, and the table below reports the passes of the version's result with an intensity and a bar. Plain Node script, run through ctest. */
import ApiRequest from "../public/core/request.js";
import { mountPassesPanel } from "../public/views/passes-view.js";
import { check, finish, same } from "./support/check.js";
import { byText } from "./support/dom.js";
import { byCommand, openPage } from "./support/page.js";

const realization = {
  work: {
    movements: [
      {
        lines: [
          { id: "melody", name: "Melody", role: "melody" },
          { id: "bass", name: "Bass", role: "bass" },
          { id: "inner-41", name: "Drums", role: "drums" },
        ],
      },
    ],
  },
};
const summary = {
  seed: 7,
  passes: {
    count: 3,
    energy: "rise",
    holds: true,
    rows: [
      { pass: 1, dynamic: "mp", plays: ["melody", "bass"], intensity: { numerator: 2, denominator: 5 } },
      { pass: 2, dynamic: "mf", plays: ["melody", "bass", "inner-41"], intensity: { numerator: 3, denominator: 5 } },
      { pass: 3, dynamic: "f", plays: ["melody", "bass", "inner-41"], intensity: { numerator: 4, denominator: 5 } },
    ],
  },
};
const page = await openPage({
  "GET /api/materials/items/pce-1/versions/2/files/realization.json": () => realization,
  "POST /api/workshop/command": byCommand({
    "lines.passes": { ok: true, version: 3 },
    "item.compose": { ok: true, version: 4 },
  }),
});
ApiRequest.rememberVersions({ id: "pce-1", current_version: 2 });
const rerenders = [];
const mount = (request, result) => {
  const host = page.document.createElement("div");
  page.content.appendChild(host);
  const panel = mountPassesPanel(host, {
    id: "pce-1",
    item: { id: "pce-1", current_version: 2 },
    data: { body: { request, result: result === undefined ? { seed: 7, summary } : result } },
    rerender: () => rerenders.push(true),
  });
  return { host, panel };
};

/* A request with no passes: the count says so, and Apply sends no params. */
const none = mount({});
await page.settle();
const selects = (host) => host.querySelectorAll("select");
check(none.host.textContent.includes("Passes") && selects(none.host)[0].value === "" && Array.from(selects(none.host)[0].options).map((option) => option.textContent).join() === "No passes,2,3,4", "the count offers No passes, 2, 3 and 4");
check(selects(none.host).length === 1, "with no passes there is no other control");

/* The report of the result: a row a pass with the dynamic, the lines, the intensity as a number and a bar. */
const cells = none.host.querySelectorAll(".passes-table td");
check(cells.length === 12 && cells[1].textContent === "mp" && cells[2].textContent === "melody, bass" && cells[3].textContent === "0.40 ########" && cells[11].textContent === "0.80 ################", "the result's passes are a table of pass, dynamic, lines and intensity with a bar");
check(none.host.textContent.includes("The energy holds"), "the report says the energy holds");

/* Three passes at the rise energy with the drums in passes 2 and 3. */
const loop = mount({ passes: { count: 3, energy: "rise", lines: [{ line: "inner-41", plays: [2, 3] }] } });
await page.settle();
check(selects(loop.host)[0].value === "3" && selects(loop.host)[1].value === "rise" && Array.from(selects(loop.host)[1].options).map((option) => option.textContent).join() === "Rise,Hold,Fall,Peak", "the count and the energy of the request are chosen, the energies are the vocabulary's");
const dynamicSelects = selects(loop.host).filter((node) => node.options && node.options[0].textContent === "Default");
check(dynamicSelects.length === 3 && Array.from(dynamicSelects[0].options).slice(1).map((option) => option.value).join() === "pp,p,mp,mf,f,ff", "a dynamic select for each pass lists Default and the vocabulary's levels");
const rowTexts = loop.host.querySelectorAll(".passes-lines tr").map((row) => row.textContent);
check(rowTexts.length === 4 && rowTexts[3].startsWith("Drums (inner-41)"), "a row for each line of the version's realization");
const boxes = loop.host.querySelectorAll(".passes-lines input");
check(boxes.length === 15 && boxes[10].checked === false && boxes[11].checked === true && boxes[12].checked === true, "the drums row has pass 1 off and passes 2 and 3 on");
check(loop.host.querySelectorAll(".passes-lines tr")[3].querySelectorAll("select").length === 0 && loop.host.querySelectorAll(".passes-lines tr")[1].querySelectorAll("select").length === 3, "a line that is not drums has an octave for each pass, the drums have none");
page.calls.length = 0;
byText(loop.host, "button", "Apply")[0].click();
await page.settle();
const sent = page.commands();
check(sent.map((command) => command.command).join() === "lines.passes,item.compose", "Apply sends lines.passes, then item.compose");
check(same(sent[0].params, { passes: { count: 3, energy: "rise", lines: [{ line: "inner-41", plays: [2, 3] }] } }) && sent[0].target === "pce-1" && sent[0].base_version === 2, "lines.passes holds the passes of the controls, against the version the panel started from");
check(same(sent[1].params, { seed: 7 }) && sent[1].base_version === 3 && rerenders.length === 1 && loop.host.textContent.includes("Applied."), "the compose is at the seed of the result and the page is drawn again");

/* A change in the controls: a row's octave and the energy. */
ApiRequest.rememberVersions({ id: "pce-1", current_version: 2 });
const melodyRow = loop.host.querySelectorAll(".passes-lines tr")[1];
const octave = melodyRow.querySelectorAll("select")[2];
octave.value = "1";
octave.dispatchEvent({ type: "change" });
const energy = selects(loop.host)[1];
energy.value = "hold";
energy.dispatchEvent({ type: "change" });
page.calls.length = 0;
byText(loop.host, "button", "Apply")[0].click();
await page.settle();
check(same(page.commands()[0].params, { passes: { count: 3, energy: "hold", lines: [{ line: "inner-41", plays: [2, 3] }, { line: "melody", octave: [0, 0, 1] }] } }), "a changed octave and energy are sent with the rows that were already changed");

/* A problem is said and nothing is sent. */
const peak = mount({ passes: { count: 4, energy: "peak" } });
await page.settle();
page.calls.length = 0;
byText(peak.host, "button", "Apply")[0].click();
await page.settle();
check(page.commands().length === 0 && peak.host.textContent.includes("The peak energy needs the pass it peaks in."), "the peak energy with no peak is said and sends nothing");

/* No passes: lines.passes is sent with no params. */
ApiRequest.rememberVersions({ id: "pce-1", current_version: 2 });
const clear = mount({ passes: { count: 2, energy: "hold" } });
const count = selects(clear.host)[0];
count.value = "";
count.dispatchEvent({ type: "change" });
page.calls.length = 0;
await clear.panel.apply();
check(same(page.commands().map((command) => [command.command, command.params]), [["lines.passes", {}], ["item.compose", { seed: 7 }]]), "No passes sends lines.passes with no params");

/* A result with no passes report draws no table. */
const bare = mount({}, { seed: 7, summary: { seed: 7 } });
await page.settle();
check(bare.host.querySelectorAll(".passes-table").length === 0, "a result with no passes has no table");

finish();
