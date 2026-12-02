/* The Project page (R-850): the picked project's tracks (its themes and pieces) and the motifs they share, from the project.motifs query. A row is a
 * family of motifs (its root, opening the motif page), a column a track, a cell the places the track uses the family's members. The project is the
 * sidebar picker's; "All projects" asks to pick one. */

import { el as element } from "../core/dom.js";
import { queryResult } from "../core/api.js";
import ApiRequest from "../core/request.js";
import ProjectModel from "../models/project-model.js";
import { materialsState, openLinkedItem } from "./materials-common.js";
import { shell } from "./shell-context.js";

let serial = 0;

function buildTracks(tracks) {
  const list = element("ul", "project-tracks");
  for (const track of tracks) {
    const item = element("li");
    const open = element("a", "clickable", track.name);
    open.addEventListener("click", () => openLinkedItem(track.type, track.id));
    item.append(open, element("span", "", ` ${track.type} v${track.version}`));
    list.appendChild(item);
  }
  return list;
}

function buildTable(tracks, rows) {
  const table = element("table", "library-table project-table");
  const head = element("tr");
  head.appendChild(element("th", "", "Motif"));
  for (const track of tracks) {
    head.appendChild(element("th", "", track.name));
  }
  table.appendChild(head);
  for (const row of rows) {
    const tr = element("tr");
    const nameCell = element("td");
    const open = element("a", "clickable", row.name);
    open.addEventListener("click", () => openLinkedItem("motif", row.id));
    nameCell.appendChild(open);
    tr.appendChild(nameCell);
    for (const cell of row.cells) {
      const td = element("td", "", cell.text);
      if (cell.title !== "") {
        td.title = cell.title;
      }
      tr.appendChild(td);
    }
    table.appendChild(tr);
  }
  return table;
}

/* Draws the page for the picked project; also called when the picker changes. */
export async function renderProjectView() {
  const mine = (serial += 1);
  const content = shell().contentEl();
  content.innerHTML = "";
  content.appendChild(element("h1", "view-title", "Project"));
  const status = element("div", "piece-list-status");
  status.setAttribute("role", "status");
  const body = element("div", "project-body");
  content.append(status, body);
  const params = ProjectModel.projectRequest(materialsState.filter);
  if (!params) {
    status.textContent = "Pick a project";
    return;
  }
  status.textContent = "Loading";
  const answer = await queryResult("project.motifs", params);
  if (mine !== serial) {
    return;
  }
  if (!answer.ok) {
    status.textContent = ApiRequest.errorText(answer.data, "The project could not be read");
    status.classList.add("error");
    return;
  }
  const tracks = ProjectModel.trackRows(answer.data);
  const rows = ProjectModel.motifRows(answer.data);
  status.textContent = tracks.length === 0 ? "This project has no themes or pieces yet." : rows.length === 0 ? "No motif is used in a track yet." : "";
  body.appendChild(element("h2", "section-title", "Tracks"));
  body.appendChild(buildTracks(tracks));
  if (rows.length > 0) {
    body.appendChild(element("h2", "section-title", "Motifs"));
    body.appendChild(buildTable(tracks, rows));
  }
}
