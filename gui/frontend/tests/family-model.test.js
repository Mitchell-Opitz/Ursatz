/* The model of the motif Family tab (models/family-model.js, R-812, R-813): the query's params and the rows of an answer with every kind of member, each
 * with its how as plain text. Plain Node script, run through ctest. */
import FamilyModel from "../public/models/family-model.js";
import { check, finish } from "./support/check.js";

check(JSON.stringify(FamilyModel.familyRequest("mat-1")) === JSON.stringify({ item_id: "mat-1", scope: "project" }), "the request is for the project by default");
check(FamilyModel.familyRequest("mat-1", "all").scope === "all" && FamilyModel.familyRequest("mat-1", "nope").scope === "project", "scope all is passed, any other word is the project");
check(FamilyModel.SCOPES.map((scope) => scope.label).join() === "This project,All projects", "the scopes are This project and All projects");

const answer = {
  root: "mat-k",
  project_id: "prj-1",
  elsewhere: 2,
  members: [
    { id: "mat-k", name: "Knight", type: "motif", project_id: "prj-1", version: 1, parent: null, depth: 0, variant: false, promoted: false, how: { kind: "root" } },
    {
      id: "mat-v", name: "Knight inverted", type: "motif", project_id: "prj-1", version: 2, parent: "mat-k", depth: 1, variant: true, promoted: false,
      how: { kind: "derived", operations: [{ op: "invert" }, { op: "augment" }], derivation_kind: "variant", kept: [], changed: ["intervals"], flag: "unflagged" },
    },
    {
      id: "mat-p", name: "Knight promoted", type: "motif", project_id: "prj-1", version: 1, parent: "mat-k", depth: 1, variant: false, promoted: true,
      how: { kind: "derived", operations: [{ op: "invert" }], derivation_kind: "variant", kept: [], changed: [], flag: "approved" },
    },
    {
      id: "mat-j", name: "Knight vs Hornet", type: "motif", project_id: "prj-1", version: 1, parent: "mat-k", depth: 1, variant: false, promoted: false,
      how: {
        kind: "combined",
        sources: [
          { item_id: "mat-k", name: "Knight", segment: null, transpose: 0 },
          { item_id: "mat-h", name: "Hornet", segment: { first: 5, last: 9 }, transpose: 0 },
          { item_id: "mat-h", name: "Hornet", segment: "b", transpose: 2 },
        ],
      },
    },
    { id: "thm-b", name: "Boss Knight", type: "theme", project_id: "prj-1", version: 3, parent: "mat-k", depth: 1, variant: false, promoted: false, how: { kind: "preset", preset: "user.preset.boss", preset_name: "boss" } },
    { id: "thm-u", name: "Plain", type: "theme", project_id: "prj-1", version: 1, parent: "mat-k", depth: 1, variant: false, promoted: false, how: { kind: "preset", preset: "user.preset.x", preset_name: null } },
    { id: "thm-t", name: "Knight theme", type: "theme", project_id: "prj-1", version: 1, parent: "mat-k", depth: 1, variant: false, promoted: false, how: { kind: "uses", version: 1, behind: false, where: ["basic", "contrasting"] } },
    { id: "prc-1", name: "Piece", type: "piece", project_id: "prj-1", version: 4, parent: "mat-j", depth: 2, variant: false, promoted: false, how: { kind: "uses", version: 1, behind: true, where: ["b"] } },
  ],
};

const rows = FamilyModel.familyRows(answer);
check(rows.length === 8 && rows.map((row) => row.id).join() === answer.members.map((member) => member.id).join(), "one row a member in the answer's order");
check(rows[0].isRoot === true && rows[0].how === "" && rows[0].depth === 0 && rows[1].isRoot === false && rows[7].depth === 2, "the root has no how and depth 0; a use under a motif is at depth 2");
check(rows[1].how === "invert then augment (variant)", "a derived motif reads its operations joined by then and variant");
check(rows[2].how === "invert (promoted)", "a promoted motif reads promoted");
check(rows[3].how === "joined: all of Knight + notes 5 to 9 of Hornet + b of Hornet", "a combined motif reads each segment of each source");
check(rows[4].how === "preset boss" && rows[5].how === "preset user.preset.x", "a preset theme reads the preset's name, else its id");
check(rows[6].how === "uses v1 in basic, contrasting", "a use reads its version and places");
check(rows[7].how === "uses v1 in b (older version)", "a use of an older version says so");
check(rows[4].type === "theme" && rows[4].version === 3 && rows[4].project_id === "prj-1" && rows[4].name === "Boss Knight", "a row carries the type, version, project and name");
check(FamilyModel.elsewhereCount(answer) === 2 && FamilyModel.elsewhereCount({ elsewhere: 0 }) === 0 && FamilyModel.elsewhereCount(null) === 0, "elsewhere is the count of items in other projects");
check(FamilyModel.familyRows(null).length === 0 && FamilyModel.familyRows({}).length === 0, "no answer gives no rows");

finish();
