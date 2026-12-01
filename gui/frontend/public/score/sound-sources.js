/* The built-in sound sources for the instrument registry (instruments.js):
 * "gm-piano", the trumpet, trombone, French horn, electric bass, strings,
 * flute, clarinet and square lead ("gm-trumpet" and so on) and the drum kit
 * "gm-percussion" play samples from the vendored FluidR3 GM soundfonts and
 * "basic-synth" is an oscillator voice that needs no files. All follow the
 * source contract {id, label, credit, load(ctx, {pitches}), start(ctx,
 * destination, {pitch, velocity, when, duration}) -> {stop(when)}}.
 *
 * Needs Web Audio and a document; keyName and pitchPlan are pure. */

const LOWEST_PITCH = 21; /* A0 */
const HIGHEST_PITCH = 108; /* C8 */
const NOTE_NAMES = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"];

/* MIDI pitch to the soundfont's key name, with flats: 60 is C4, 61 is Db4. */
function keyName(pitch) {
  return NOTE_NAMES[((pitch % 12) + 12) % 12] + (Math.floor(pitch / 12) - 1);
}

/* The sample to play for a pitch and how much to shift it: pitches outside
 * A0 to C8 use the nearest sample with playbackRate shifted. */
function pitchPlan(pitch) {
  const samplePitch = Math.min(HIGHEST_PITCH, Math.max(LOWEST_PITCH, Math.round(pitch)));
  return { key: keyName(samplePitch), rate: Math.pow(2, (pitch - samplePitch) / 12) };
}

/* ---- soundfont sources ---- */

const SOUNDFONT_FOLDER = "vendor/soundfonts/fluidr3-gm/";
const PIANO_ATTACK = 0.003;
const PIANO_RELEASE = 0.25;
const FIRST_DRUM_KEY = 35; /* B1 */
const LAST_DRUM_KEY = 81; /* A5 */
const FLUID_CREDIT = "FluidR3_GM by Frank Wen, rendered by Benjamin Gleitzman (midi-js-soundfonts), CC BY 3.0";
const DRUM_CREDIT = "General MIDI drum kit rendered from FluidR3_GM by Frank Wen (MIT license) with FluidSynth";

/* A source that plays the samples of one vendored soundfont file ({id, label, file, global, credit, percussion}): the file's name in the soundfonts folder and
 * the name MIDI.Soundfont.<global> it defines. Each source has its own script promise and its own buffers, so two sources never share a decoded key. A pitched
 * source shifts a pitch outside A0 to C8 as pitchPlan does; a percussion source plays only the keys 35 to 81 of the kit, each as it was struck, and skips any
 * other pitch. */
function createSoundfontSource(options) {
  const buffers = new Map(); /* key name -> decoded AudioBuffer */
  const decoding = new Map(); /* key name -> pending promise */
  let soundfontPromise = null;
  const percussion = options.percussion === true;

  /* The key to play for a pitch and its playback rate; null for a pitch the source does not play. */
  function planFor(pitch) {
    if (percussion) {
      const key = Math.round(pitch);
      return key >= FIRST_DRUM_KEY && key <= LAST_DRUM_KEY ? { key: keyName(key), rate: 1 } : null;
    }
    return pitchPlan(pitch);
  }

  function loadSoundfont() {
    if (soundfontPromise) {
      return soundfontPromise;
    }
    soundfontPromise = new Promise((resolve, reject) => {
      const present = () => globalThis.MIDI && globalThis.MIDI.Soundfont && globalThis.MIDI.Soundfont[options.global];
      if (present()) {
        resolve(present());
        return;
      }
      const tag = document.createElement("script");
      tag.src = SOUNDFONT_FOLDER + options.file;
      tag.async = true;
      tag.onload = () => (present() ? resolve(present()) : reject(new Error("The soundfont file is empty")));
      tag.onerror = () => reject(new Error("The soundfont file could not be loaded"));
      document.head.appendChild(tag);
    });
    soundfontPromise.catch(() => {
      soundfontPromise = null; /* allow a retry on the next Play */
    });
    return soundfontPromise;
  }

  function decodeKey(ctx, key) {
    if (buffers.has(key)) {
      return Promise.resolve(buffers.get(key));
    }
    if (decoding.has(key)) {
      return decoding.get(key);
    }
    const pending = loadSoundfont()
      .then((font) => {
        if (!font[key]) {
          throw new Error(`No sample for ${key}`);
        }
        return fetch(font[key]);
      })
      .then((response) => response.arrayBuffer())
      .then((bytes) => ctx.decodeAudioData(bytes))
      .then((buffer) => {
        buffers.set(key, buffer);
        decoding.delete(key);
        return buffer;
      });
    pending.catch(() => decoding.delete(key));
    decoding.set(key, pending);
    return pending;
  }

  return {
    id: options.id,
    label: options.label,
    credit: options.credit,
    /* Loads the soundfont script, then decodes only the keys the pitches use; any other key is decoded on demand. */
    load(ctx, hints) {
      const pitches = (hints && hints.pitches) || [];
      const plans = pitches.map(planFor).filter((plan) => plan !== null);
      const keys = Array.from(new Set(plans.map((plan) => plan.key)));
      return loadSoundfont().then(() => Promise.all(keys.map((key) => decodeKey(ctx, key)))).then(() => undefined);
    },
    start(ctx, destination, note) {
      const plan = planFor(note.pitch);
      if (!plan) {
        return { stop() {} };
      }
      const buffer = buffers.get(plan.key);
      if (!buffer) {
        /* Not decoded yet: decode for next time and skip this note. */
        decodeKey(ctx, plan.key).catch(() => {});
        return { stop() {} };
      }
      const when = Math.max(note.when, ctx.currentTime);
      const velocity = note.velocity;
      /* A drum sounds to the end of its sample, whatever the length of its note. */
      const release = percussion ? when + (buffer.duration || 1) : when + Math.max(note.duration, PIANO_ATTACK);
      const fade = percussion ? 0.05 : PIANO_RELEASE;
      const source = ctx.createBufferSource();
      source.buffer = buffer;
      source.playbackRate.value = plan.rate;
      const gain = ctx.createGain();
      gain.gain.setValueAtTime(0, when);
      gain.gain.linearRampToValueAtTime(velocity, when + PIANO_ATTACK);
      gain.gain.setValueAtTime(velocity, release);
      gain.gain.linearRampToValueAtTime(0, release + fade);
      source.connect(gain);
      gain.connect(destination);
      source.start(when);
      source.stop(release + fade + 0.05);
      source.onended = () => gain.disconnect();
      return {
        stop(at) {
          const t = Math.max(at, ctx.currentTime);
          gain.gain.cancelScheduledValues(t);
          gain.gain.setTargetAtTime(0, t, 0.05);
          try {
            source.stop(t + 0.4);
          } catch (err) {
            /* already stopped */
          }
        },
      };
    },
  };
}

const gmPiano = createSoundfontSource({
  id: "gm-piano",
  label: "Acoustic grand piano",
  file: "acoustic_grand_piano-mp3.js",
  global: "acoustic_grand_piano",
  credit: FLUID_CREDIT,
});

/* The sounds beside the piano: id, label, file, global and the General MIDI programs each plays (R-825). */
const GM_SOUNDS = [
  { id: "gm-trumpet", label: "Trumpet", file: "trumpet-mp3.js", global: "trumpet", programs: [56] },
  { id: "gm-trombone", label: "Trombone", file: "trombone-mp3.js", global: "trombone", programs: [57] },
  { id: "gm-french-horn", label: "French horn", file: "french_horn-mp3.js", global: "french_horn", programs: [60] },
  { id: "gm-electric-bass", label: "Electric bass", file: "electric_bass_finger-mp3.js", global: "electric_bass_finger", programs: [33] },
  { id: "gm-strings", label: "String ensemble", file: "string_ensemble_1-mp3.js", global: "string_ensemble_1", programs: [48] },
  { id: "gm-flute", label: "Flute", file: "flute-mp3.js", global: "flute", programs: [73] },
  { id: "gm-clarinet", label: "Clarinet", file: "clarinet-mp3.js", global: "clarinet", programs: [71] },
  { id: "gm-square-lead", label: "Square lead", file: "lead_1_square-mp3.js", global: "lead_1_square", programs: [80] },
];

const soundSources = GM_SOUNDS.map((sound) => ({ source: createSoundfontSource({ ...sound, credit: FLUID_CREDIT }), programs: sound.programs }));

const gmPercussion = createSoundfontSource({
  id: "gm-percussion",
  label: "Drum kit",
  file: "percussion-mp3.js",
  global: "percussion",
  credit: DRUM_CREDIT,
  percussion: true,
});

/* ---- basic-synth ---- */

const SYNTH_ATTACK = 0.005;
const SYNTH_DECAY = 0.3;
const SYNTH_SUSTAIN = 0.3;
const SYNTH_RELEASE = 0.2;
const SYNTH_OCTAVE_GAIN = 0.2;

const basicSynth = {
  id: "basic-synth",
  label: "Basic synth",
  credit: "",
  load() {
    return Promise.resolve();
  },
  start(ctx, destination, note) {
    const when = Math.max(note.when, ctx.currentTime);
    const velocity = note.velocity;
    const release = when + Math.max(note.duration, SYNTH_ATTACK);
    const frequency = 440 * Math.pow(2, (note.pitch - 69) / 12);
    const envelope = ctx.createGain();
    const body = ctx.createOscillator();
    body.type = "triangle";
    body.frequency.value = frequency;
    const octave = ctx.createOscillator();
    octave.type = "sine";
    octave.frequency.value = frequency * 2;
    const octaveGain = ctx.createGain();
    octaveGain.gain.value = SYNTH_OCTAVE_GAIN;
    body.connect(envelope);
    octave.connect(octaveGain);
    octaveGain.connect(envelope);
    envelope.connect(destination);

    const sustain = velocity * SYNTH_SUSTAIN;
    const decayEnd = when + SYNTH_ATTACK + SYNTH_DECAY;
    envelope.gain.setValueAtTime(0, when);
    envelope.gain.linearRampToValueAtTime(velocity, when + SYNTH_ATTACK);
    let level = sustain;
    if (release >= decayEnd) {
      envelope.gain.linearRampToValueAtTime(sustain, decayEnd);
    } else {
      const progress = Math.max(0, (release - when - SYNTH_ATTACK) / SYNTH_DECAY);
      level = velocity - (velocity - sustain) * progress;
      envelope.gain.linearRampToValueAtTime(level, release);
    }
    envelope.gain.setValueAtTime(level, release);
    envelope.gain.linearRampToValueAtTime(0, release + SYNTH_RELEASE);
    body.start(when);
    octave.start(when);
    body.stop(release + SYNTH_RELEASE + 0.05);
    octave.stop(release + SYNTH_RELEASE + 0.05);
    body.onended = () => envelope.disconnect();
    return {
      stop(at) {
        const t = Math.max(at, ctx.currentTime);
        envelope.gain.cancelScheduledValues(t);
        envelope.gain.setTargetAtTime(0, t, 0.05);
        try {
          body.stop(t + 0.4);
          octave.stop(t + 0.4);
        } catch (err) {
          /* already stopped */
        }
      },
    };
  },
};

const api = {
  keyName,
  pitchPlan,
  createSoundfontSource,
  gmPiano,
  gmPercussion,
  basicSynth,
  sources: () => [gmPiano, ...soundSources.map((entry) => entry.source), gmPercussion, basicSynth],
  /* Registers every source, maps the General MIDI programs of the sounds and the drum kit, and falls back to the piano. */
  createDefaultRegistry(Instruments) {
    const registry = Instruments.createInstrumentRegistry({ fallback: gmPiano.id });
    registry.register(gmPiano);
    for (const entry of soundSources) {
      registry.register(entry.source);
      for (const program of entry.programs) {
        registry.mapProgram(program, entry.source.id);
      }
    }
    registry.register(gmPercussion);
    registry.mapPercussion(gmPercussion.id);
    registry.register(basicSynth);
    return registry;
  },
};
export default api;
