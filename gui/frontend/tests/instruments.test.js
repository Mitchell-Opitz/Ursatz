/* Confirms the instrument registry (instruments.js): the fallback for
 * unmapped programs, a mapped program, a part override winning over the
 * program, and registering a second source. Plain Node script, no
 * dependencies. Run directly: `node frontend/tests/instruments.test.js`. */
import Instruments from "../public/score/instruments.js";
import { check, finish } from "./support/check.js";

function source(id) {
  return { id, label: id, credit: "", load: () => Promise.resolve(), start: () => ({ stop() {} }) };
}

const registry = Instruments.createInstrumentRegistry({ fallback: "piano" });
registry.register(source("piano"));
check(registry.sources().length === 1, "a registered source is listed");
check(registry.sourceForProgram(0).id === "piano" && registry.sourceForProgram(73).id === "piano", "unmapped programs use the fallback");

registry.register(source("flute"));
check(registry.sources().map((s) => s.id).join() === "piano,flute", "a second source is listed after the first");
check(registry.sourceForProgram(73).id === "piano", "registering a source alone changes no program");
registry.mapProgram(73, "flute");
check(registry.sourceForProgram(73).id === "flute" && registry.sourceForProgram(0).id === "piano", "a mapped program uses its source");
check(registry.sourceForPart(2, 73).id === "flute", "a part with no override uses its program's source");

registry.setPartSource(2, "piano");
check(registry.sourceForPart(2, 73).id === "piano", "a part override wins over the program");
check(registry.sourceForPart(3, 73).id === "flute", "other parts are not affected by the override");
registry.setPartSource(2, null);
check(registry.sourceForPart(2, 73).id === "flute", "clearing an override goes back to the program");

let threw = false;
try {
  registry.mapProgram(5, "missing");
} catch (err) {
  threw = true;
}
check(threw, "mapping a program to an unknown source throws");
threw = false;
try {
  registry.register({ id: "broken" });
} catch (err) {
  threw = true;
}
check(threw, "a source without load and start is rejected");

/* Percussion parts (R-825): one source for them, and the part override still wins. */
check(registry.sourceForPart(4, { program: 73, percussion: true }).id === "flute", "with no percussion source a percussion part follows its program");
registry.register(source("kit"));
registry.mapPercussion("kit");
check(registry.sourceForPart(4, { program: 73, percussion: true }).id === "kit", "a percussion part plays the percussion source, whatever its program");
check(registry.sourceForPart(4, { program: 73, percussion: false }).id === "flute" && registry.sourceForPart(4, 73).id === "flute", "a part that is not percussion, and a program number alone, play by program");
registry.setPartSource(4, "piano");
check(registry.sourceForPart(4, { program: 73, percussion: true }).id === "piano", "an override of a percussion part wins over the percussion source");
registry.setPartSource(4, null);
registry.mapPercussion(null);
check(registry.sourceForPart(4, { program: 0, percussion: true }).id === "piano", "clearing the percussion source goes back to the program");
let percussionThrew = false;
try {
  registry.mapPercussion("missing");
} catch (err) {
  percussionThrew = true;
}
check(percussionThrew, "mapping percussion to an unknown source throws");

finish();
