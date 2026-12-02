/* The model of the Project page (R-850): the project.motifs query's params and the rows of its answer, the tracks (the project's themes and pieces)
 * and a row for each family of motifs with, for each track, where its members are used. The workshop decides what a family is; this holds no
 * theory. No DOM. */

import { text } from "../core/values.js";
import FamilyModel from "./family-model.js";

/* The params of the project.motifs query for the picked project, or null when none is picked ("all"). */
function projectRequest(filter) {
  return typeof filter === "string" && filter !== "" && filter !== "all" ? { project_id: filter } : null;
}

/* The tracks of an answer: {id, name, type, version}. */
function trackRows(answer) {
  const tracks = answer && Array.isArray(answer.tracks) ? answer.tracks : [];
  return tracks.map((track) => ({ id: text(track.item_id), name: text(track.name), type: text(track.type), version: track.version }));
}

/* What a theme's compose says of how it developed its motive: one line for each development, "<idea>: <development> (<fidelity>)". */
function developmentTexts(how) {
  const list = how && Array.isArray(how.developments) ? how.developments : [];
  return list.map((entry) => {
    const item = entry && typeof entry === "object" ? entry : {};
    const fidelity = text(item.fidelity);
    return `${text(item.idea)}: ${text(item.development)}${fidelity === "" ? "" : ` (${fidelity})`}`;
  });
}

/* The cell of a family and a track: {text, title} from the family's members that are the track, one for each place the track uses a member; the text
 * is the places joined, with the member's name when it is not the root; the title is howText of the member plus the developments of a theme. An
 * empty cell has empty text and title. */
function cellOf(family, track) {
  const members = Array.isArray(family.members) ? family.members : [];
  const root = family.root && typeof family.root === "object" ? family.root : {};
  const parts = [];
  const titles = [];
  for (const member of members) {
    if (!member || member.id !== track.id) {
      continue;
    }
    const used = members.find((other) => other && other.id === member.parent);
    const places = member.how && Array.isArray(member.how.where) ? member.how.where.map((place) => text(place)).join(", ") : "";
    const named = used && used.id !== root.item_id ? ` (${text(used.name)})` : "";
    parts.push(`${places}${named}`.trim());
    titles.push([FamilyModel.howText(member), ...developmentTexts(member.how)].filter((line) => line !== "").join("\n"));
  }
  return { text: parts.filter((part) => part !== "").join("; "), title: titles.filter((line) => line !== "").join("\n") };
}

/* The rows of the motifs table: {id, name, cells: [{text, title}] one for each track in the tracks' order}; no rows for no answer. */
function motifRows(answer) {
  const tracks = trackRows(answer);
  const motifs = answer && Array.isArray(answer.motifs) ? answer.motifs : [];
  return motifs.map((family) => {
    const root = family && family.root && typeof family.root === "object" ? family.root : {};
    return { id: text(root.item_id), name: text(root.name), cells: tracks.map((track) => cellOf(family, track)) };
  });
}

export default { projectRequest, trackRows, motifRows, developmentTexts };
