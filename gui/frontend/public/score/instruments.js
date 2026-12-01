/* The instrument layer: a registry of sound sources, a map from a MIDI
 * program to a source, one source for percussion parts, and per-part overrides. A source is
 * {id, label, credit, load(ctx) -> Promise,
 *  start(ctx, destination, {pitch, velocity, when, duration}) -> {stop(when)}}.
 * Adding an instrument later is one register() and one mapProgram(), with no
 * change to the playback engine or the transport.
 *
 * Pure, no Web Audio access (sources do that), so Node tests load this file
 * directly. */

function createInstrumentRegistry(options) {
  const fallbackId = options && options.fallback;
  const byId = new Map();
  const programs = new Map();
  const parts = new Map();
  let percussionId = null;

  function register(source) {
    if (!source || typeof source.id !== "string" || source.id === "") {
      throw new Error("A sound source needs an id");
    }
    if (typeof source.load !== "function" || typeof source.start !== "function") {
      throw new Error(`Sound source ${source.id} needs load and start`);
    }
    byId.set(source.id, source);
  }

  function known(sourceId) {
    if (!byId.has(sourceId)) {
      throw new Error(`Unknown sound source ${sourceId}`);
    }
  }

  function mapProgram(program, sourceId) {
    known(sourceId);
    programs.set(program, sourceId);
  }

  /* The source every percussion part plays unless a part has an override of its own. */
  function mapPercussion(sourceId) {
    if (sourceId === null || sourceId === undefined) {
      percussionId = null;
      return;
    }
    known(sourceId);
    percussionId = sourceId;
  }

  function setPartSource(part, sourceId) {
    if (sourceId === null || sourceId === undefined) {
      parts.delete(part);
      return;
    }
    known(sourceId);
    parts.set(part, sourceId);
  }

  function sourceForProgram(program) {
    const id = programs.has(program) ? programs.get(program) : fallbackId;
    return byId.get(id) || null;
  }

  /* The source of a part: its override, else the percussion source for a percussion part, else its program's source. The second argument is a program
   * number or {program, percussion}. */
  function sourceForPart(part, info) {
    const program = info !== null && typeof info === "object" ? info.program : info;
    const percussion = info !== null && typeof info === "object" && info.percussion === true;
    if (parts.has(part) && byId.has(parts.get(part))) {
      return byId.get(parts.get(part));
    }
    if (percussion && percussionId !== null) {
      return byId.get(percussionId);
    }
    return sourceForProgram(program);
  }

  function sources() {
    return Array.from(byId.values());
  }

  return { register, mapProgram, mapPercussion, sourceForProgram, setPartSource, sourceForPart, sources };
}

const api = { createInstrumentRegistry };
export default api;
