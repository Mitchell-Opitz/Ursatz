/* The model of the Project page (models/project-model.js, R-850): the project.motifs query's params and the rows of an answer of two families and
 * two tracks, with the places of each cell and its title. Plain Node script, run through ctest. */
import ProjectModel from "../public/models/project-model.js";
import { check, finish } from "./support/check.js";

check(ProjectModel.projectRequest("all") === null && ProjectModel.projectRequest("") === null && ProjectModel.projectRequest(undefined) === null, "all projects, nothing and no word ask for no project");
check(ProjectModel.projectRequest("prj-1").project_id === "prj-1", "a project is asked for by its id");

const member = (id, name, type, parent, how) => ({ id, name, type, project_id: "prj-1", version: 1, parent, depth: parent ? 1 : 0, variant: false, promoted: false, how });
const answer = {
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
        member("mat-v", "Knight inverted", "motif", "mat-k", { kind: "derived", operations: [{ op: "invert" }], derivation_kind: "variant", kept: [], changed: [], flag: "unflagged" }),
        member("thm-1", "Chase", "theme", "mat-k", { kind: "uses", version: 1, behind: false, where: ["basic", "idea 2"], developments: [{ idea: "answer", development: "sequence", fidelity: "close" }] }),
        member("pce-1", "Suite", "piece", "mat-v", { kind: "uses", version: 1, behind: false, where: ["a", "c"] }),
      ],
    },
    {
      root: { item_id: "mat-h", name: "Hornet", project_id: "prj-1" },
      members: [member("mat-h", "Hornet", "motif", null, { kind: "root" }), member("thm-1", "Chase", "theme", "mat-h", { kind: "uses", version: 2, behind: false, where: ["slot b"] })],
    },
  ],
};

check(JSON.stringify(ProjectModel.trackRows(answer)) === JSON.stringify([{ id: "thm-1", name: "Chase", type: "theme", version: 2 }, { id: "pce-1", name: "Suite", type: "piece", version: 1 }]), "the tracks are the answer's, with their ids");
const rows = ProjectModel.motifRows(answer);
check(rows.length === 2 && rows[0].id === "mat-k" && rows[0].name === "Knight" && rows[1].name === "Hornet", "a row for each family, named by its root");
check(rows[0].cells.length === 2 && rows[0].cells[0].text === "basic, idea 2" && rows[0].cells[1].text === "a, c (Knight inverted)", "a cell holds the places, and the member's name when it is not the root");
check(rows[0].cells[0].title === "uses v1 in basic, idea 2\nanswer: sequence (close)", "a theme's title has how it uses the motif and each development");
check(rows[0].cells[1].title === "uses v1 in a, c", "a piece's title has how it uses it");
check(rows[1].cells[0].text === "slot b" && rows[1].cells[1].text === "" && rows[1].cells[1].title === "", "an empty cell is blank");
check(ProjectModel.motifRows(null).length === 0 && ProjectModel.trackRows({}).length === 0, "no answer has no rows");

finish();
