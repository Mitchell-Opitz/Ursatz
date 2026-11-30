/* The Family tab of the motif detail (R-812, R-813): the motif's family across its project (the variants, the motifs joined from it, the themes made from it
 * by a preset and the themes and pieces that use it), as a table indented by depth with how each comes from its parent. A scope toggle reloads it for all
 * projects. A row opens its item as the Used by table's rows do. ctx is {id}. */

import { el as element } from "../core/dom.js";
import { queryResult } from "../core/api.js";
import ApiRequest from "../core/request.js";
import FamilyModel from "../models/family-model.js";
import { openLinkedItem } from "./materials-common.js";

function buildTable(rows) {
  const table = element("table", "library-table family-table");
  const head = element("tr");
  for (const label of ["Name", "Type", "How", "Version"]) {
    head.appendChild(element("th", "", label));
  }
  table.appendChild(head);
  for (const row of rows) {
    const tr = element("tr");
    const nameCell = element("td");
    nameCell.style.paddingLeft = `${row.depth * 1.5}rem`;
    const open = element("a", "clickable", row.name);
    open.addEventListener("click", () => openLinkedItem(row.type, row.id));
    nameCell.appendChild(open);
    tr.appendChild(nameCell);
    tr.appendChild(element("td", "", row.type));
    tr.appendChild(element("td", "", row.how));
    tr.appendChild(element("td", "", `v${row.version}`));
    table.appendChild(tr);
  }
  return table;
}

function mount(parent, ctx) {
  const section = element("div", "materials-family");
  section.appendChild(element("h2", "section-title", "Family"));
  const toggle = element("div", "family-scope");
  const buttons = {};
  const status = element("div", "piece-list-status");
  const body = element("div", "family-body");
  let scope = "project";
  let serial = 0;

  async function load() {
    const mine = (serial += 1);
    for (const option of FamilyModel.SCOPES) {
      buttons[option.value].classList.toggle("active", option.value === scope);
      buttons[option.value].setAttribute("aria-pressed", option.value === scope ? "true" : "false");
    }
    status.textContent = "Loading";
    status.classList.remove("error");
    const answer = await queryResult("item.family", FamilyModel.familyRequest(ctx.id, scope));
    if (mine !== serial) {
      return;
    }
    body.innerHTML = "";
    if (!answer.ok) {
      status.textContent = ApiRequest.errorText(answer.data, "The family could not be read");
      status.classList.add("error");
      return;
    }
    const rows = FamilyModel.familyRows(answer.data);
    const elsewhere = FamilyModel.elsewhereCount(answer.data);
    status.textContent =
      rows.length <= 1 && elsewhere === 0 ? "Nothing is derived from, joined to or made from this motif yet." : "";
    body.appendChild(buildTable(rows));
    if (scope === "project" && elsewhere > 0) {
      body.appendChild(element("div", "piece-list-status family-elsewhere", `${elsewhere} more in other projects`));
    }
  }

  for (const option of FamilyModel.SCOPES) {
    const button = element("button", "", option.label);
    button.type = "button";
    button.addEventListener("click", () => {
      scope = option.value;
      load();
    });
    buttons[option.value] = button;
    toggle.appendChild(button);
  }
  section.append(toggle, status, body);
  parent.appendChild(section);
  load();
  return { el: section, reload: load };
}

export default { mount };
