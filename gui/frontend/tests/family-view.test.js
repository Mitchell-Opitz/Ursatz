/* The Family tab of the motif detail (views/family-view.js) on the fake page: it asks item.family for the project, shows the members in a table indented by
 * depth with how each comes from its parent, says how many more are in other projects, reloads for all projects when the scope is switched, and a row opens
 * its item. Plain Node script, run through ctest (it reads the vocabulary the build generates). */
import FamilyView from "../public/views/family-view.js";
import { check, finish } from "./support/check.js";
import { byText } from "./support/dom.js";
import { openPage } from "./support/page.js";

const member = (id, name, type, parent, depth, how) => ({ id, name, type, project_id: "prj-1", version: 1, parent, depth, variant: false, promoted: false, how });
const projectAnswer = {
  ok: true,
  root: "mat-k",
  project_id: "prj-1",
  elsewhere: 1,
  members: [
    member("mat-k", "Knight", "motif", null, 0, { kind: "root" }),
    member("mat-v", "Knight inverted", "motif", "mat-k", 1, { kind: "derived", operations: [{ op: "invert" }], derivation_kind: "variant", kept: [], changed: [], flag: "unflagged" }),
    member("thm-1", "Knight theme", "theme", "mat-v", 2, { kind: "uses", version: 1, behind: false, where: ["basic"] }),
  ],
};
const allAnswer = { ...projectAnswer, elsewhere: 0, members: [...projectAnswer.members, member("thm-far", "Far theme", "theme", "mat-k", 1, { kind: "uses", version: 1, behind: true, where: ["basic"] })] };

const asked = [];
const page = await openPage({
  "POST /api/workshop/query/item.family": (call) => {
    asked.push(call.body);
    return call.body.scope === "all" ? allAnswer : projectAnswer;
  },
});
const opened = [];
page.setShell({ leaveWorkspace: () => {}, setActiveTool: () => {}, openItem: (type, id) => opened.push([type, id]) });

FamilyView.mount(page.content, { id: "mat-k" });
await page.settle();
check(asked.length === 1 && asked[0].item_id === "mat-k" && asked[0].scope === "project", "the tab asks for the family of the motif in its project");
const rows = page.content.querySelectorAll("tr");
check(rows.length === 4, "the table has a header and a row a member");
const cells = (row) => row.querySelectorAll("td").map((cell) => cell.textContent);
check(cells(rows[2]).join("|") === "Knight inverted|motif|invert (variant)|v1" && cells(rows[3])[2] === "uses v1 in basic", "a row shows the name, type, how and version");
const indents = rows.slice(1).map((row) => row.querySelectorAll("td")[0].style.paddingLeft);
check(indents.join() === "0rem,1.5rem,3rem", "the names are indented by depth");
check(page.content.textContent.includes("1 more in other projects"), "the table says how many more are in other projects");

/* The scope toggle reloads with scope all, and the note goes. */
byText(page.content, "button", "All projects")[0].click();
await page.settle();
check(asked.length === 2 && asked[1].scope === "all", "All projects asks again with scope all");
check(page.content.querySelectorAll("tr").length === 5 && !page.content.textContent.includes("more in other projects"), "the answer for all projects has its rows and no note");
check(page.content.textContent.includes("uses v1 in basic (older version)"), "an older version used is marked");
byText(page.content, "button", "This project")[0].click();
await page.settle();
check(asked.length === 3 && asked[2].scope === "project" && page.content.querySelectorAll("tr").length === 4, "This project goes back to the project's family");

/* A row opens its item in its tool. */
page.content.querySelectorAll("tr")[3].querySelector("a").click();
check(opened.length === 1 && opened[0][0] === "theme" && opened[0][1] === "thm-1", "a row opens its item");

/* A motif with no family says so; a refused query shows its message. */
page.routes["POST /api/workshop/query/item.family"] = { ok: true, root: "mat-x", project_id: "prj-1", elsewhere: 0, members: [member("mat-x", "Alone", "motif", null, 0, { kind: "root" })] };
page.content.innerHTML = "";
FamilyView.mount(page.content, { id: "mat-x" });
await page.settle();
check(page.content.textContent.includes("Nothing is derived from"), "a motif with no family says so");
page.routes["POST /api/workshop/query/item.family"] = { status: 400, body: { ok: false, error: "only a motif has a family", code: "request" } };
page.content.innerHTML = "";
FamilyView.mount(page.content, { id: "thm-1" });
await page.settle();
check(page.content.textContent.includes("only a motif has a family"), "a refusal shows its message");

finish();
