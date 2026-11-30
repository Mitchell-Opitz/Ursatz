/* The settings panel's model (R-671): how the answer of settings.resolve is worded for the theme page. Pure functions, no DOM access. The words are
 * the page's own labels of the sources the workshop names (workshop/docs/settings.md): no setting's name or value is known here, only how a source,
 * a value and an override are read aloud. */

/* The label of a source: "default", "style:<id>", "taste:all", "taste:<name>", "project:<id>", "item:<id>", "request" or "explore". */
function sourceLabel(from) {
  const text = typeof from === "string" ? from : "";
  if (text === "default") {
    return "default";
  }
  if (text === "taste:all") {
    return "taste profile all";
  }
  if (text.startsWith("taste:")) {
    return `taste profile ${text.slice("taste:".length)}`;
  }
  if (text.startsWith("style:")) {
    return "style";
  }
  if (text.startsWith("project:")) {
    return "project";
  }
  if (text.startsWith("item:")) {
    return "this theme";
  }
  if (text.startsWith("section:")) {
    return "this section";
  }
  if (text === "request") {
    return "this request";
  }
  if (text === "explore") {
    return "explore";
  }
  return text;
}

/* A value as text: a list joined by ", ", true and false as on and off, any other as given. */
function valueText(value) {
  if (Array.isArray(value)) {
    return value.map((item) => valueText(item)).join(", ");
  }
  if (value === true) {
    return "on";
  }
  if (value === false) {
    return "off";
  }
  if (value === null || value === undefined) {
    return "";
  }
  return String(value);
}

/* Rows {key, value, from} for the settings of a resolution that are not at their default (resolution.values). */
function settingsRows(resolution) {
  const values = resolution && Array.isArray(resolution.values) ? resolution.values : [];
  return values.map((row) => ({ key: row.key, value: valueText(row.value), from: sourceLabel(row.from) }));
}

/* Rows {text, from} for the overrides: "<rule> <action>" and, for a reweight, " <weight>". */
function overrideRows(resolution) {
  const overrides = resolution && Array.isArray(resolution.overrides) ? resolution.overrides : [];
  return overrides.map((entry) => ({
    text: `${entry.rule} ${entry.action}${typeof entry.weight === "number" ? ` ${entry.weight}` : ""}`,
    from: sourceLabel(entry.from),
  }));
}

/* Whether the resolution skipped the taste profiles (its off list names "taste"). */
function tasteIsOff(resolution) {
  return !!(resolution && Array.isArray(resolution.off) && resolution.off.includes("taste"));
}

/* "Taste profile: <name>", or "Taste profile: off for this theme" when the taste is switched off. */
function tasteLine(resolution) {
  if (tasteIsOff(resolution)) {
    return "Taste profile: off for this theme";
  }
  const name = resolution && typeof resolution.taste === "string" ? resolution.taste : "none";
  return `Taste profile: ${name}`;
}

/* The off list of an item scope with "taste" added or removed, its other words kept (in the workshop's order). */
function withTaste(off, on) {
  const kept = Array.isArray(off) ? off.filter((word) => typeof word === "string" && word !== "taste") : [];
  return on ? ["taste", ...kept] : kept;
}

/* The scope of one section of a piece (R-802): "section:<item id>/<section id>". */
function sectionScope(itemId, sectionId) {
  return `section:${itemId}/${sectionId}`;
}

/* The keys of a settings.keys answer that a section scope takes (R-802): the melody and development settings, as [{key, type, words}]. */
function sectionKeys(answer) {
  const keys = answer && Array.isArray(answer.keys) ? answer.keys : [];
  return keys
    .filter((entry) => entry && typeof entry.key === "string" && (entry.key.startsWith("melody.") || entry.key.startsWith("development.")) && entry.type !== "plan")
    .map((entry) => ({ key: entry.key, type: entry.type, words: Array.isArray(entry.words) ? entry.words : [] }));
}

/* A value typed for a key of type integer, boolean, words (a list: words separated by commas or spaces) or ratio (the text n/d); null when it does not fit. */
function valueFromText(type, value) {
  const typed = String(value === undefined || value === null ? "" : value).trim();
  if (type === "integer") {
    return /^-?\d+$/.test(typed) ? Number(typed) : null;
  }
  if (type === "boolean") {
    return /^(true|on|yes)$/i.test(typed) ? true : /^(false|off|no)$/i.test(typed) ? false : null;
  }
  if (type === "words") {
    return typed === "" ? [] : typed.split(/[\s,]+/).filter((word) => word !== "");
  }
  return typed === "" ? null : typed;
}

/* Rows {key, value, from, own} of a section's resolution: `own` is true for a setting that came from the section's scope (it can be unset). */
function sectionRows(resolution, scope) {
  const values = resolution && Array.isArray(resolution.values) ? resolution.values : [];
  return values.map((row) => ({ key: row.key, value: valueText(row.value), from: sourceLabel(row.from), own: row.from === scope }));
}

export default { sourceLabel, valueText, settingsRows, overrideRows, tasteIsOff, tasteLine, withTaste, sectionScope, sectionKeys, valueFromText, sectionRows };
