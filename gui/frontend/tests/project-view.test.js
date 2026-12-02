/* The Project page (views/project-view.js): "all projects" asks to pick one and sends nothing, a picked project asks project.motifs and draws its
 * tracks and a table of two families and two tracks with the titles, and a name opens its item. Plain Node script, run through ctest. */
import { renderProjectView } from "../public/views/project-view.js";
import { materialsState } from "../public/views/materials-common.js";
import { check, finish } from "./support/check.js";
import { openPage } from "./support/page.js";

const member = (id, name, type, parent, how) => ({ id, name, type, project_id: "prj-1", version: 1, parent, depth: parent ? 1 : 0, variant: false, promoted: false, how });
const answer = {
  ok: true,
  project_id: "prj-1",
  tracks: [
    { item_id: "thm-1", name: "Chase", type: "theme", version: 2 },
    { item_id: "pce-1", name: "Suite", type: "piece", version: 1 },
  ],
  motifs: [
    {
      root: { item_id: "mat-k", name: "Knight", project_id: "prj-1" },
      members: [
        member("mat-k", "Knight", "motif", null, { kind: "root" }),
        member("thm-1", "Chase", "theme", "mat-k", { kind: "uses", version: 1, behind: false, where: ["basic"], developments: [{ idea: "answer", development: "sequence", fidelity: "close" }] }),
        member("pce-1", "Suite", "piece", "mat-k", { kind: "uses", version: 1, behind: false, where: ["a"] }),
      ],
    },
    {
      root: { item_id: "mat-h", name: "Hornet", project_id: "prj-1" },
      members: [member("mat-h", "Hornet", "motif", null, { kind: "root" }), member("pce-1", "Suite", "piece", "mat-h", { kind: "uses", version: 1, behind: false, where: ["b"] })],
    },
  ],
};

const page = await openPage({ "POST /api/workshop/query/project.motifs": (call) => ({ call: call.body, ...answer }) });
const opened = [];
const tools = [];
page.setShell({ contentEl: () => page.content, leaveWorkspace: () => {}, setActiveTool: (id) => tools.push(id), openItem: (type, id) => opened.push([type, id]) });

materialsState.filter = "all";
await renderProjectView();
await page.settle();
check(page.content.textContent.includes("Pick a project") && page.calls.length === 0, "all projects asks to pick a project and sends nothing");

materialsState.filter = "prj-1";
await renderProjectView();
await page.settle();
const asked = page.calls.filter((call) => call.url.includes("project.motifs"));
check(asked.length === 1 && asked[0].body.project_id === "prj-1", "a picked project asks project.motifs for it");
check(page.content.querySelectorAll(".project-tracks li").length === 2 && page.content.querySelectorAll(".project-tracks li")[0].textContent.includes("Chase theme v2"), "the tracks are listed with their type and version");
const rows = page.content.querySelectorAll(".project-table tr");
const cells = (row) => row.querySelectorAll("td").map((cell) => cell.textContent);
check(rows.length === 3 && rows[0].querySelectorAll("th").map((cell) => cell.textContent).join() === "Motif,Chase,Suite", "the table has a column for each track");
check(cells(rows[1]).join("|") === "Knight|basic|a" && cells(rows[2]).join("|") === "Hornet||b", "a row is a family and a cell its places in the track, blank when none");
check(rows[1].querySelectorAll("td")[1].title === "uses v1 in basic\nanswer: sequence (close)", "a cell's title has how the track uses the motif and its developments");
rows[1].querySelectorAll("a")[0].click();
check(opened.length === 1 && opened[0].join() === "motif,mat-k" && tools.join() === "motifs", "a family's name opens its motif page");
page.content.querySelectorAll(".project-tracks li")[1].querySelectorAll("a")[0].click();
check(opened[1].join() === "piece,pce-1", "a track's name opens its item");

finish();
