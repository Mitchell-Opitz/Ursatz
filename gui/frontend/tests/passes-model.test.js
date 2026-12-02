/* The model of the Passes panel (public/models/passes-model.js): the panel's choices as the piece request's passes member and back, the rows left at their
 * defaults, the problems that stop Apply, the lines of a realization, and the rows and the bar of a result's passes report. The dynamics and the energies
 * are passed in as the vocabulary's words. Plain Node script, run through ctest. */
import PassesModel from "../public/models/passes-model.js";
import { check, same } from "./support/check.js";
import { finish } from "./support/check.js";

const known = { dynamics: ["pp", "p", "mp", "mf", "f", "ff"], energies: ["rise", "hold", "fall", "peak"] };

/* No passes: nothing is written and the params are empty. */
check(PassesModel.passesRequest(PassesModel.emptyState()) === null && same(PassesModel.passesParams(PassesModel.emptyState()), {}), "a panel with no passes writes none, and lines.passes gets no params");
check(same(PassesModel.passesState({}), PassesModel.emptyState()) && same(PassesModel.passesState(null), PassesModel.emptyState()), "a request with no passes is the empty panel");

/* Three passes, the default energy: the count and the energy, and no rows. */
let state = PassesModel.withCount(PassesModel.emptyState(), 3);
check(same(PassesModel.passesRequest(state), { count: 3, energy: "rise" }), "three passes at the default energy write the count and the energy only");
check(PassesModel.problem(state, known) === "", "that panel has no problem");

/* A drums row that plays in passes 2 and 3 only. */
const drums = { ...PassesModel.rowFor(state, "inner-41"), plays: [false, true, true] };
state = PassesModel.withRow(state, drums);
check(same(PassesModel.passesRequest(state), { count: 3, energy: "rise", lines: [{ line: "inner-41", plays: [2, 3] }] }), "a row that skips pass 1 writes its plays as the passes it plays in");
state = PassesModel.withRow(state, { ...PassesModel.rowFor(state, "inner-41"), plays: [true, true, true] });
check(same(PassesModel.passesRequest(state), { count: 3, energy: "rise" }) && state.rows.length === 0, "a row put back to its defaults is left out");

/* The intro, the ending and the octaves. */
state = PassesModel.withRow(state, { ...PassesModel.rowFor(state, "melody"), intro: false, ending: false, octave: [0, 0, 1] });
check(same(PassesModel.passesRequest(state).lines, [{ line: "melody", intro: false, ending: false, octave: [0, 0, 1] }]), "the intro, the ending and the octaves are written when they differ");

/* The dynamics: every pass or none. */
state = PassesModel.emptyState();
state = PassesModel.withCount(state, 3);
state.dynamics = ["mp", "", ""];
check(PassesModel.problem(state, known) === "Give every pass a dynamic, or none." && PassesModel.passesRequest(state).dynamics === undefined, "a dynamic for some passes only is a problem and is not written");
state.dynamics = ["mp", "mf", "f"];
check(PassesModel.problem(state, known) === "" && same(PassesModel.passesRequest(state).dynamics, ["mp", "mf", "f"]), "a dynamic for every pass is written");
state.dynamics = ["mp", "mf", "loud"];
check(PassesModel.problem(state, known) !== "", "a word the vocabulary lacks is a problem");

/* The peak energy needs its pass. */
state = { ...PassesModel.withCount(PassesModel.emptyState(), 4), energy: "peak" };
check(PassesModel.problem(state, known) === "The peak energy needs the pass it peaks in.", "the peak energy needs a peak");
state.peak = "3";
check(PassesModel.problem(state, known) === "" && same(PassesModel.passesRequest(state), { count: 4, energy: "peak", peak: 3 }), "with a peak it writes the number");
state.energy = "hold";
check(PassesModel.passesRequest(state).peak === undefined, "another energy writes no peak");
check(PassesModel.problem({ ...state, energy: "sideways" }, known) === "Choose an energy.", "an energy the vocabulary lacks is a problem");

/* A request gives a panel that writes the same passes. */
const request = { passes: { count: 3, energy: "rise", dynamics: ["mp", "mf", "f"], lines: [{ line: "drums", plays: [2, 3] }, { line: "melody", octave: [0, 0, 1], ending: false }] } };
const back = PassesModel.passesState(request);
check(same(PassesModel.passesRequest(back), request.passes), "the passes of a request give a panel that writes the same passes");
check(back.rows.length === 2 && same(back.rows[0].plays, [false, true, true]) && back.rows[1].ending === false && back.rows[1].intro === true, "the rows hold what the request says and the defaults for the rest");

/* The count follows: the lists are made that long, a pass added plays and is not moved, and no passes clears the panel. */
const more = PassesModel.withCount(back, 4);
check(more.dynamics.length === 4 && more.dynamics[3] === "" && same(more.rows[0].plays, [false, true, true, true]) && same(more.rows[1].octave, [0, 0, 1, 0]), "a fourth pass is added to every list");
check(same(PassesModel.withCount(back, 0), PassesModel.emptyState()), "no passes clears the panel");

/* The lines of a realization. */
const realization = { work: { movements: [{ lines: [{ id: "melody", name: "Melody", role: "melody" }, { id: "inner-41", name: "Drums", role: "drums" }, { id: "inner-31" }] }] } };
check(same(PassesModel.lineChoices(realization), [{ id: "melody", name: "Melody", role: "melody" }, { id: "inner-41", name: "Drums", role: "drums" }, { id: "inner-31", name: "inner-31", role: "" }]), "the rows name the lines of the realization");
check(PassesModel.lineChoices(null).length === 0 && PassesModel.lineChoices({}).length === 0, "no realization has no lines");

/* The report. */
check(PassesModel.intensityNumber({ numerator: 1, denominator: 4 }) === 0.25 && PassesModel.intensityNumber(null) === null && PassesModel.intensityNumber({ numerator: 1, denominator: 0 }) === null, "an intensity is a number, or null");
check(same(PassesModel.intensityCell({ numerator: 1, denominator: 2 }), { text: "0.50", bar: "##########" }) && same(PassesModel.intensityCell(null), { text: "-", bar: "" }), "an intensity is two decimals and a bar of up to 20 #");
check(PassesModel.intensityCell({ numerator: 3, denominator: 2 }).bar.length === 20, "a bar is at most 20 characters");
const report = {
  holds: true,
  rows: [
    { pass: 1, dynamic: "mp", plays: ["melody", "bass"], intensity: { numerator: 2, denominator: 5 } },
    { pass: 2, plays: ["melody", "bass", "inner-41"], intensity: null },
  ],
};
check(same(PassesModel.reportRows(report), [{ pass: 1, dynamic: "mp", plays: "melody, bass", intensity: "0.40", bar: "########" }, { pass: 2, dynamic: "-", plays: "melody, bass, inner-41", intensity: "-", bar: "" }]), "the report rows give the dynamic, the lines and the intensity");
check(PassesModel.holdsText(report) === "The energy holds" && PassesModel.holdsText({ holds: false }) === "The energy does not hold" && PassesModel.holdsText({}) === "" && PassesModel.holdsText(null) === "", "the energy holds, does not hold, or nothing is said");

finish();
