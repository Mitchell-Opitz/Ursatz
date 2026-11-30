/* The Combine section of the motif detail's Other tab (R-808, R-813): this motif's segment joined to the segments of up to three other motifs into a motif of
 * its own. Each part is a motif (this one, or one the picker finds: a full melodic motif), a segment of it (the whole motif, or one of the segments its
 * analysis gives) and a transpose from -7 to 7 steps; the parts can be moved up and down. Preview asks composer.combine and shows the joined motif's score
 * with playback, nothing saved; Keep as motif sends item.combine with a name and opens the new motif. The join, the checks and the refusals are the
 * workshop's and the Composer's. ctx is {id, item, body, projectId, items(), send(request), scoreWorkspace?, opened(id)}. */

import { el as element } from "../core/dom.js";
import { commandResult, queryResult } from "../core/api.js";
import ApiRequest from "../core/request.js";
import MaterialsModel from "../models/materials-model.js";
import ScoreWorkspace from "../score/score-workspace.js";
import { buildThemeMotifPicker } from "./themes-view.js";

const PARTS_MIN = 2;
const PARTS_MAX = 4;
const TRANSPOSE_MIN = -7;
const TRANSPOSE_MAX = 7;
const NAME_MAX = 200;

/* The segments an analyzed motif body offers: [{label, first, last}]. */
function segmentsOf(body) {
  const analysis = body && body.motif && body.motif.analysis;
  const items = analysis && analysis.segments && Array.isArray(analysis.segments.items) ? analysis.segments.items : [];
  return items.filter((segment) => typeof segment.label === "string" && segment.label !== "");
}

function select(options, value, onChange) {
  const node = element("select");
  for (const option of options) {
    const item = element("option", "", option.label);
    item.value = String(option.value);
    node.appendChild(item);
  }
  node.value = String(value);
  node.addEventListener("change", () => onChange(node.value));
  return node;
}

function button(label, onClick, variant) {
  const node = element("button", variant || "button-secondary", label);
  node.type = "button";
  node.addEventListener("click", onClick);
  return node;
}

function transposeOptions() {
  const options = [];
  for (let step = TRANSPOSE_MIN; step <= TRANSPOSE_MAX; step++) {
    options.push({ value: step, label: step > 0 ? `+${step}` : String(step) });
  }
  return options;
}

function mount(parent, ctx) {
  const workspaces = ctx.scoreWorkspace || ScoreWorkspace;
  const section = element("div", "materials-combine");
  section.appendChild(element("h2", "section-title", "Combine"));
  const list = element("div", "combine-parts");
  const status = element("div", "upload-status");
  status.setAttribute("role", "status");
  const scoreHost = element("div", "combine-score");
  const parts = [
    { self: true, ref: { item_id: ctx.id, version: ctx.item.current_version }, body: ctx.body, segment: "", transpose: 0 },
    { self: false, ref: null, body: null, segment: "", transpose: 0 },
  ];
  let urls = [];
  let workspace = null;

  function say(text, isError) {
    status.textContent = text || "";
    status.classList.toggle("error", Boolean(isError));
  }

  function clearScore() {
    if (workspace) {
      workspace.destroy();
      workspace = null;
    }
    for (const url of urls) {
      URL.revokeObjectURL(url);
    }
    urls = [];
    scoreHost.textContent = "";
  }

  function move(index, by) {
    const [part] = parts.splice(index, 1);
    parts.splice(index + by, 0, part);
    draw();
  }

  function drawPart(part, index) {
    const row = element("div", "combine-part");
    row.appendChild(element("strong", "", `Part ${index + 1}: `));
    if (part.self) {
      row.appendChild(element("span", "", `${ctx.item.name} (this motif)`));
    } else {
      const picker = buildThemeMotifPicker({
        role: "melodic",
        items: () => ctx.items(),
        onChange: (value, body) => {
          part.ref = value;
          part.body = value ? body : null;
          part.segment = "";
          draw();
        },
      });
      row.appendChild(picker.el);
      if (part.ref) {
        picker.setValue(part.ref);
      }
    }
    const segments = segmentsOf(part.body);
    const choices = [{ value: "", label: "Whole" }, ...segments.map((segment) => ({ value: segment.label, label: `${segment.label} (notes ${segment.first + 1}-${segment.last + 1})` }))];
    const segmentSelect = select(choices, part.segment, (value) => { part.segment = value; });
    segmentSelect.setAttribute("aria-label", `segment of part ${index + 1}`);
    const transposeSelect = select(transposeOptions(), part.transpose, (value) => { part.transpose = Number(value); });
    transposeSelect.setAttribute("aria-label", `transpose of part ${index + 1}`);
    const label = (text, control) => {
      const field = element("label", "filter-field", `${text} `);
      field.appendChild(control);
      return field;
    };
    row.append(label("Segment", segmentSelect), label("Transpose", transposeSelect));
    if (index > 0) {
      row.appendChild(button("Up", () => move(index, -1)));
    }
    if (index < parts.length - 1) {
      row.appendChild(button("Down", () => move(index, 1)));
    }
    if (!part.self && parts.length > PARTS_MIN) {
      row.appendChild(button("Remove", () => {
        parts.splice(index, 1);
        draw();
      }));
    }
    return row;
  }

  function draw() {
    list.innerHTML = "";
    parts.forEach((part, index) => {
      if (index > 0) {
        list.appendChild(element("div", "piece-list-status", "joined to"));
      }
      list.appendChild(drawPart(part, index));
    });
    if (parts.length < PARTS_MAX) {
      list.appendChild(button("Add part", () => {
        parts.push({ self: false, ref: null, body: null, segment: "", transpose: 0 });
        draw();
      }));
    }
  }

  /* The params' parts, or {error}. */
  function partsParams() {
    const made = [];
    for (let i = 0; i < parts.length; i++) {
      if (!parts[i].ref) {
        return { error: `Choose the motif of part ${i + 1}.` };
      }
      const part = { item_id: parts[i].ref.item_id, version: parts[i].ref.version, transpose: parts[i].transpose };
      if (parts[i].segment !== "") {
        part.segment = parts[i].segment;
      }
      made.push(part);
    }
    return { parts: made };
  }

  async function preview() {
    const made = partsParams();
    if (made.error) {
      say(made.error, true);
      return;
    }
    say("Joining...");
    const answer = await queryResult("composer.combine", { parts: made.parts });
    if (!answer.ok) {
      say(ApiRequest.errorText(answer.data, "The motifs could not be joined"), true);
      return;
    }
    const rendered = await ctx.send(MaterialsModel.renderRequest(answer.data.body));
    if (!rendered.ok) {
      say(ApiRequest.errorText(rendered.data, "The joined motif could not be rendered"), true);
      return;
    }
    clearScore();
    const xml = URL.createObjectURL(new Blob([rendered.data.musicxml], { type: "application/xml" }));
    const playback = URL.createObjectURL(new Blob([JSON.stringify(rendered.data.playback)], { type: "application/json" }));
    urls = [xml, playback];
    workspace = workspaces.mount(scoreHost, { compact: true, title: "Joined motif", subtitle: answer.data.derivation || "", musicxmlUrl: xml, playbackUrl: playback });
    say(answer.data.derivation || "Joined.");
  }

  async function keep(nameInput) {
    const made = partsParams();
    const name = nameInput.value.trim();
    if (made.error) {
      say(made.error, true);
      return;
    }
    if (name === "" || name.length > NAME_MAX) {
      say(`Name the new motif (1 to ${NAME_MAX} characters).`, true);
      return;
    }
    say("Saving...");
    const answer = await commandResult("item.combine", { params: { parts: made.parts, name, project_id: ctx.projectId } });
    if (!answer.ok) {
      say(ApiRequest.errorText(answer.data, "The motif could not be saved"), true);
      return;
    }
    say(`Saved as ${name}.`);
    if (answer.data.item && answer.data.item.id) {
      ctx.opened(answer.data.item.id);
    }
  }

  const name = element("input");
  name.type = "text";
  name.placeholder = "Name of the new motif";
  const actions = element("div", "upload-controls");
  actions.append(button("Preview", preview, "button-primary"), name, button("Keep as motif", () => keep(name)));
  draw();
  section.append(list, actions, status, scoreHost);
  parent.appendChild(section);
  return { el: section, parts, preview, destroy: clearScore };
}

export default { mount };
