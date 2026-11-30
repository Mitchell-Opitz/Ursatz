/* Covers the Settings section of the theme page (public/models/settings-panel.js and views/settings-panel.js, R-671): the model words the answer of
 * settings.resolve (source labels, values, overrides, the taste line), the view asks settings.resolve when it is opened, and ticking the box sends
 * settings.switch with "taste" added to the item's off list (its other words kept) and asks again. Plain Node script, run through ctest. */
import SettingsPanel from "../public/models/settings-panel.js";
import { buildSettingsSection } from "../public/views/settings-panel.js";
import { byCommand, openPage } from "./support/page.js";
import { check, finish, same } from "./support/check.js";

const eq = (actual, expected, what) => check(same(actual, expected), what);

/* the model */
const resolution = {
  taste: "none",
  off: [],
  values: [
    { key: "melody.keep", value: 3, from: "item:thm-1" },
    { key: "melody.nct_types", value: ["passing", "neighbor"], from: "taste:none" },
    { key: "melody.plain_shaping", value: true, from: "taste:all" },
    { key: "motif.avoid_repeats", value: false, from: "project:prj-1" },
    { key: "development.basic_as_written", value: true, from: "style:sty-1" },
    { key: "melody.leaps", value: 2, from: "request" },
    { key: "melody.register", value: 1, from: "explore" },
    { key: "melody.density", value: 1, from: "default" },
  ],
  overrides: [
    { rule: "leaps", action: "reweight", weight: 9, from: "item:thm-1" },
    { rule: "parallel-fifths", action: "waive", from: "project:prj-1" },
  ],
};
eq(
  SettingsPanel.settingsRows(resolution).map((row) => [row.key, row.value, row.from]),
  [
    ["melody.keep", "3", "this theme"],
    ["melody.nct_types", "passing, neighbor", "taste profile none"],
    ["melody.plain_shaping", "on", "taste profile all"],
    ["motif.avoid_repeats", "off", "project"],
    ["development.basic_as_written", "on", "style"],
    ["melody.leaps", "2", "this request"],
    ["melody.register", "1", "explore"],
    ["melody.density", "1", "default"],
  ],
  "the rows word each value and each source",
);
eq(
  SettingsPanel.overrideRows(resolution),
  [
    { text: "leaps reweight 9", from: "this theme" },
    { text: "parallel-fifths waive", from: "project" },
  ],
  "the overrides read as the rule, the action and a weight, with their source",
);
check(SettingsPanel.tasteLine(resolution) === "Taste profile: none", "the taste line names the profile");
check(SettingsPanel.tasteLine({ taste: "none", off: ["style", "taste"] }) === "Taste profile: off for this theme", "or says it is off for this theme");
eq(SettingsPanel.withTaste(["project"], true), ["taste", "project"], "taste is added in front of the other words");
eq(SettingsPanel.withTaste(["taste", "style"], false), ["style"], "and taken out leaving the others");
eq(SettingsPanel.settingsRows(null), [], "no resolution has no rows");

/* the view */
(async () => {
  let off = ["style"];
  const page = await openPage({
    "POST /api/workshop/query/settings.resolve": () => ({
      status: 200,
      body: { ok: true, taste: "none", off: off.includes("taste") ? off : [], values: [{ key: "melody.keep", value: 3, from: "item:thm-1" }], overrides: [], document: null },
    }),
    "POST /api/workshop/query/settings.scope": () => ({ status: 200, body: { ok: true, scope: "item:thm-1", values: {}, off } }),
    "POST /api/workshop/query/settings.keys": () => ({
      status: 200,
      body: { ok: true, keys: [{ key: "melody.keep", type: "integer" }, { key: "melody.waive", type: "words", words: ["parallel-fifths"] }, { key: "motif.avoid_repeats", type: "boolean" }, { key: "development.basic_as_written", type: "boolean" }], rules: [] },
    }),
    "POST /api/workshop/command": byCommand({
      "settings.set": (command) => ({ status: 200, body: { ok: true, scope: command.params.scope, values: { [command.params.key]: command.params.value } } }),
      "settings.unset": (command) => ({ status: 200, body: { ok: true, scope: command.params.scope, values: {} } }),
      "settings.switch": (command) => {
        off = command.params.off;
        return { status: 200, body: { ok: true, scope: command.params.scope, values: {}, off } };
      },
    }),
  });
  const section = buildSettingsSection({ id: "thm-1" });
  page.content.appendChild(section);
  check(section.tagName === "DETAILS" && !section.open, "the section is a closed details");
  check(page.callsTo("POST", "/api/workshop/query/settings.resolve").length === 0, "nothing is asked until it is opened");
  section.open = true;
  section.dispatchEvent({ type: "toggle" });
  await page.settle();
  const asked = page.callsTo("POST", "/api/workshop/query/settings.resolve");
  check(asked.length === 1 && asked[0].body.item_id === "thm-1", "opening it sends settings.resolve for the theme");
  const text = section.textContent;
  check(text.includes("Taste profile: none") && text.includes("melody.keep") && text.includes("this theme"), "it shows the taste line and the settings with their source");
  const box = section.querySelector("input");
  check(box && box.type === "checkbox" && box.checked === false, "the checkbox is not ticked");
  box.click();
  await page.settle();
  const sent = page.commands("settings.switch");
  check(sent.length === 1 && sent[0].params.scope === "item:thm-1" && same(sent[0].params.off, ["taste", "style"]), "ticking it sends settings.switch with taste added and the other word kept");
  check(page.callsTo("POST", "/api/workshop/query/settings.resolve").length === 2, "and it resolves again");
  check(section.textContent.includes("Taste profile: off for this theme"), "the taste line says it is off for this theme");

  /* a section's settings (R-802, R-806): its scope, the keys it takes, Set and Unset */
  let section_values = [{ key: "melody.waive", value: ["parallel-fifths"], from: "section:pce-1/a" }, { key: "melody.keep", value: 2, from: "item:pce-1" }];
  const resolved = [];
  page.routes["POST /api/workshop/query/settings.resolve"] = (request) => {
    resolved.push(request.body);
    return { status: 200, body: { ok: true, taste: "none", off: [], values: section_values, overrides: [], document: null } };
  };
  const scoped = buildSettingsSection({ id: "pce-1", sectionId: "a", label: "A" });
  page.content.appendChild(scoped);
  scoped.open = true;
  scoped.dispatchEvent({ type: "toggle" });
  await page.settle();
  check(resolved.length === 1 && resolved[0].item_id === "pce-1" && resolved[0].section_id === "a", "a section's panel resolves with the item and the section");
  check(scoped.textContent.includes("Settings of section A") && scoped.textContent.includes("this section"), "it names the section as the source of its values");
  const unsets = scoped.querySelectorAll(".settings-unset");
  check(unsets.length === 1, "only a value the section's scope holds can be unset");
  const choices = Array.from(scoped.querySelector("select").options).map((option) => option.value);
  check(same(choices, ["melody.keep", "melody.waive", "development.basic_as_written"]), "the key select lists the melody and development keys a section scope takes");
  scoped.querySelector("select").value = "melody.keep";
  const typed = scoped.querySelector(".settings-value-input");
  typed.value = "4";
  scoped.querySelector(".settings-set-button").click();
  await page.settle();
  const set = page.commands("settings.set");
  check(set.length === 1 && set[0].params.scope === "section:pce-1/a" && set[0].params.key === "melody.keep" && set[0].params.value === 4, "Set sends settings.set into the section scope with the value typed as its kind");
  check(resolved.length === 2, "and the panel resolves again");
  scoped.querySelector("select").value = "melody.waive";
  scoped.querySelector(".settings-value-input").value = "parallel-fifths, no-crossing";
  scoped.querySelector(".settings-set-button").click();
  await page.settle();
  check(same(page.commands("settings.set")[1].params.value, ["parallel-fifths", "no-crossing"]), "a list is words separated by commas or spaces");
  scoped.querySelector("select").value = "melody.keep";
  scoped.querySelector(".settings-value-input").value = "many";
  scoped.querySelector(".settings-set-button").click();
  await page.settle();
  check(page.commands("settings.set").length === 2 && scoped.textContent.includes("a whole number"), "a value that does not fit its kind is refused on the page");
  scoped.querySelector(".settings-unset").click();
  await page.settle();
  const unset = page.commands("settings.unset");
  check(unset.length === 1 && unset[0].params.scope === "section:pce-1/a" && unset[0].params.key === "melody.waive", "Unset sends settings.unset for the key");
  eq(SettingsPanel.sectionKeys({ keys: [{ key: "melody.keep", type: "integer" }, { key: "motif.plan", type: "plan" }, { key: "texture.waive", type: "words" }, { key: "development.contrast.x", type: "integer" }] }).map((entry) => entry.key), ["melody.keep", "development.contrast.x"], "the model keeps the melody and development keys");
  check(SettingsPanel.valueFromText("integer", "x") === null && SettingsPanel.valueFromText("boolean", "on") === true && SettingsPanel.valueFromText("ratio", "1/2") === "1/2" && SettingsPanel.sourceLabel("section:pce-1/a") === "this section", "values are typed by kind, a section source is this section");
  finish();
})();
