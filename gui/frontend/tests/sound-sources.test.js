/* Covers the sound sources (public/score/sound-sources.js) with a fake MIDI soundfont global and a recording audio context: the key and the
 * sample plan of a pitch, the registry with the piano as the fallback, the piano loading only the keys a piece uses, a piano note starting a
 * sample at the right rate, a missing sample skipping the note, the basic synth starting two oscillators and a stop silencing a voice.
 * Plain Node script, run through ctest. */
import Instruments from "../public/score/instruments.js";
import SoundSources from "../public/score/sound-sources.js";
import { check, near, same, finish } from "./support/check.js";

/* An audio context that records what the sources ask of it. */
function recorder() {
  const log = [];
  const param = (name) => ({
    set value(v) {
      log.push([name, "value", v]);
    },
    setValueAtTime: (v, t) => log.push([name, "set", v, t]),
    linearRampToValueAtTime: (v, t) => log.push([name, "ramp", v, t]),
    cancelScheduledValues: (t) => log.push([name, "cancel", t]),
    setTargetAtTime: (v, t) => log.push([name, "target", v, t]),
  });
  const node = (kind) => {
    const n = { kind, gain: param(`${kind}.gain`), frequency: param(`${kind}.freq`), playbackRate: param(`${kind}.rate`), connect: (to) => log.push([kind, "connect", to.kind || "destination"]), disconnect() {}, start: (t) => log.push([kind, "start", t]), stop: (t) => log.push([kind, "stop", t]) };
    return n;
  };
  return {
    log,
    currentTime: 1,
    createGain: () => node("gain"),
    createOscillator: () => node("osc"),
    createBufferSource: () => node("sample"),
    decodeAudioData: async () => ({ duration: 2 }),
  };
}

check(SoundSources.keyName(60) === "C4" && SoundSources.keyName(61) === "Db4" && SoundSources.keyName(21) === "A0", "a pitch has the soundfont's key name, with flats");
check(same(SoundSources.pitchPlan(60), { key: "C4", rate: 1 }) && SoundSources.pitchPlan(110).key === "C8" && near(SoundSources.pitchPlan(110).rate, Math.pow(2, 2 / 12)), "a pitch above the samples uses the top one, shifted");
check(SoundSources.pitchPlan(10).key === "A0" && SoundSources.pitchPlan(10).rate < 1, "a pitch below uses the lowest one, shifted down");

const registry = SoundSources.createDefaultRegistry(Instruments);
check(registry.sources().map((s) => s.id).join() === "gm-piano,gm-trumpet,gm-trombone,gm-french-horn,gm-electric-bass,gm-strings,gm-flute,gm-clarinet,gm-square-lead,gm-percussion,basic-synth", "the registry offers the piano, the General MIDI sounds, the drum kit and the basic synth");
check(registry.sourceForProgram(40).id === "gm-piano", "a program with no source plays the piano");
registry.setPartSource(0, "basic-synth");
check(registry.sourceForPart(0, 0).id === "basic-synth" && registry.sourceForPart(1, 0).id === "gm-piano", "a part can be given the basic synth");

/* The piano: the soundfont is a global that holds a data url per key; only the keys of the pitches given are fetched and decoded. */
const fetched = [];
globalThis.MIDI = { Soundfont: { acoustic_grand_piano: { C4: "data:c4", D4: "data:d4", E4: "data:e4" } } };
globalThis.fetch = async (url) => {
  fetched.push(url);
  return { arrayBuffer: async () => new ArrayBuffer(4) };
};
const ctx = recorder();
await SoundSources.gmPiano.load(ctx, { pitches: [60, 62, 60] });
check(same(fetched.sort(), ["data:c4", "data:d4"]), "the piano fetches each key the piece uses once");
const voice = SoundSources.gmPiano.start(ctx, { kind: "bus" }, { pitch: 60, velocity: 0.7, when: 2, duration: 1 });
check(ctx.log.some((row) => row[0] === "sample" && row[1] === "start" && row[2] === 2), "a loaded key plays its sample at the time asked");
check(ctx.log.some((row) => row[0] === "sample.rate" && row[2] === 1), "at the sample's own rate");
ctx.log.length = 0;
voice.stop(3);
check(ctx.log.some((row) => row[0] === "gain.gain" && row[1] === "target" && row[2] === 0), "stopping a voice fades its gain to nothing");
ctx.log.length = 0;
SoundSources.gmPiano.start(ctx, { kind: "bus" }, { pitch: 80, velocity: 0.7, when: 2, duration: 1 });
check(!ctx.log.some((row) => row[1] === "start"), "a key that is not decoded yet is skipped (it is decoded for next time)");
await new Promise((resolve) => setTimeout(resolve, 5));
check(fetched.includes("data:c4") && globalThis.MIDI.Soundfont.acoustic_grand_piano.Ab5 === undefined, "a pitch with no sample in the font stays silent without a failure");

/* Each source has its own script, buffers and decoding: the trumpet and the drum kit load their own globals and never share a key (R-825). */
fetched.length = 0;
globalThis.MIDI.Soundfont.trumpet = { C5: "data:trumpet-c5", C4: "data:trumpet-c4" };
globalThis.MIDI.Soundfont.percussion = { C2: "data:kick", D2: "data:snare", E2: "data:drum-e2" };
const trumpetCtx = recorder();
await registry.sourceForProgram(56).load(trumpetCtx, { pitches: [72] });
await registry.sourceForPart(3, { program: 0, percussion: true }).load(trumpetCtx, { pitches: [36, 38] });
check(same(fetched.sort(), ["data:kick", "data:snare", "data:trumpet-c5"]), "the trumpet and the drum kit each fetch their own keys");
trumpetCtx.log.length = 0;
registry.sourceForProgram(56).start(trumpetCtx, { kind: "bus" }, { pitch: 72, velocity: 0.7, when: 2, duration: 0.5 });
check(trumpetCtx.log.some((row) => row[0] === "sample" && row[1] === "start"), "a loaded trumpet key plays");
trumpetCtx.log.length = 0;
registry.sourceForProgram(0).start(trumpetCtx, { kind: "bus" }, { pitch: 72, velocity: 0.7, when: 2, duration: 0.5 });
check(!trumpetCtx.log.some((row) => row[1] === "start"), "the piano did not decode the trumpet's key: a note of another source's cache is skipped");

/* The percussion source plays only the keys 35 to 81 of the kit and skips any other. */
const drums = SoundSources.gmPercussion;
trumpetCtx.log.length = 0;
drums.start(trumpetCtx, { kind: "bus" }, { pitch: 38, velocity: 0.7, when: 2, duration: 0.01 });
check(trumpetCtx.log.some((row) => row[0] === "sample" && row[1] === "start" && row[2] === 2), "a drum key of the kit plays its sample");
check(trumpetCtx.log.some((row) => row[0] === "sample.rate" && row[2] === 1), "at its own rate, never shifted");
trumpetCtx.log.length = 0;
fetched.length = 0;
drums.start(trumpetCtx, { kind: "bus" }, { pitch: 30, velocity: 0.7, when: 2, duration: 0.01 });
drums.start(trumpetCtx, { kind: "bus" }, { pitch: 90, velocity: 0.7, when: 2, duration: 0.01 });
await new Promise((resolve) => setTimeout(resolve, 5));
check(trumpetCtx.log.length === 0 && fetched.length === 0, "keys 30 and 90 are outside 35 to 81: skipped, and not even fetched");
fetched.length = 0;
await drums.load(trumpetCtx, { pitches: [30, 82, 90] });
check(fetched.length === 0, "loading the kit for pitches outside it fetches nothing (an absent key of the font would have been fetched once)");

/* A drum plays to the end of its sample, whatever the length of its note. */
trumpetCtx.log.length = 0;
drums.start(trumpetCtx, { kind: "bus" }, { pitch: 38, velocity: 0.7, when: 2, duration: 0.01 });
check(trumpetCtx.log.some((row) => row[0] === "gain.gain" && row[1] === "set" && row[3] === 4), "a drum is held for its sample's length (2 s), not its note's");

/* The programs of the sounds. */
check(["gm-trumpet", "gm-trombone", "gm-french-horn", "gm-electric-bass", "gm-strings", "gm-flute", "gm-clarinet", "gm-square-lead"].join() === [56, 57, 60, 33, 48, 73, 71, 80].map((p) => registry.sourceForProgram(p).id).join(), "programs 56, 57, 60, 33, 48, 73, 71 and 80 map to their sounds");
check(registry.sourceForProgram(90).id === "gm-piano" && registry.sourceForProgram(0).id === "gm-piano", "program 90 falls back to the piano, and the piano keeps 0");
check(registry.sourceForPart(5, { program: 56, percussion: true }).id === "gm-percussion", "a percussion part plays the kit whatever its program");

/* The basic synth needs no files. */
await SoundSources.basicSynth.load(ctx);
const synthCtx = recorder();
const synth = SoundSources.basicSynth.start(synthCtx, { kind: "bus" }, { pitch: 69, velocity: 0.5, when: 0.5, duration: 0.2 });
const starts = synthCtx.log.filter((row) => row[0] === "osc" && row[1] === "start");
check(starts.length === 2 && starts.every((row) => row[2] === 1), "the synth starts two oscillators, at the current time when the note is already late");
check(synthCtx.log.some((row) => row[0] === "osc.freq" && row[1] === "value" && near(row[2], 440)), "the pitch 69 is 440 Hz");
synthCtx.log.length = 0;
synth.stop(2);
check(synthCtx.log.filter((row) => row[0] === "osc" && row[1] === "stop").length === 2, "stopping the synth stops both oscillators");

finish();
