/* The model of a motif's Family tab (R-812, R-813): the item.family query's params (item_id and scope) and the rows of its answer, one per member in the
 * answer's order, each with the plain text of how it comes from its parent. The workshop decides what a family is; this holds no theory. No DOM. */

import { text } from "../core/values.js";

const SCOPES = [
  { value: "project", label: "This project" },
  { value: "all", label: "All projects" },
];

/* The params of the item.family query for item id: scope is project (the default) or all. */
function familyRequest(id, scope) {
  return { item_id: id, scope: scope === "all" ? "all" : "project" };
}

function operationsText(how) {
  const steps = Array.isArray(how.operations) ? how.operations : [];
  return steps.map((step) => text(step && step.op)).join(" then ");
}

function segmentText(segment) {
  if (segment && typeof segment === "object") {
    return `notes ${segment.first} to ${segment.last}`;
  }
  return typeof segment === "string" && segment !== "" ? `${segment}` : "all";
}

/* How a member comes from its parent, as one line: a derived motif "<operations joined by then> (variant|promoted)", a combined motif "joined: <segment>
 * of <name> + <segment> of <name>", a preset theme "preset <name>", a use "uses v<n> in <places>" with "(older version)" when behind; the root says nothing. */
function howText(member) {
  const how = member && member.how && typeof member.how === "object" ? member.how : {};
  if (how.kind === "derived") {
    const kind = member.promoted === true ? "promoted" : "variant";
    const steps = operationsText(how);
    return steps === "" ? kind : `${steps} (${kind})`;
  }
  if (how.kind === "combined") {
    const sources = Array.isArray(how.sources) ? how.sources : [];
    return `joined: ${sources.map((source) => `${segmentText(source.segment)} of ${text(source.name)}`).join(" + ")}`;
  }
  if (how.kind === "preset") {
    return `preset ${text(how.preset_name) || text(how.preset)}`;
  }
  if (how.kind === "uses") {
    const places = Array.isArray(how.where) ? how.where.map((place) => text(place)).join(", ") : "";
    return `uses v${how.version}${places === "" ? "" : ` in ${places}`}${how.behind === true ? " (older version)" : ""}`;
  }
  return "";
}

/* The rows of an answer: {id, name, type, depth, version, project_id, how (text), isRoot}; no rows for no answer. */
function familyRows(answer) {
  const members = answer && Array.isArray(answer.members) ? answer.members : [];
  return members.map((member) => ({
    id: text(member.id),
    name: text(member.name),
    type: text(member.type),
    depth: Number.isInteger(member.depth) ? member.depth : 0,
    version: member.version,
    project_id: text(member.project_id),
    how: howText(member),
    isRoot: member.parent === null || member.parent === undefined,
  }));
}

/* How many items of other projects the project scope left out: 0 when the answer says none. */
function elsewhereCount(answer) {
  return answer && Number.isInteger(answer.elsewhere) && answer.elsewhere > 0 ? answer.elsewhere : 0;
}

export default { SCOPES, familyRequest, familyRows, elsewhereCount, howText };
