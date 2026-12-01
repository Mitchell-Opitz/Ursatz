#!/usr/bin/env python3
"""Makes the General MIDI drum kit as a MIDI.js soundfont (P74 B11, R-825).

Usage: make-percussion-soundfont.py <FluidR3_GM.sf2> <percussion-mp3.js>

Plays keys 35 to 81 of channel 10 (velocity 100, three beats at 480 ticks) through FluidSynth at 44.1 kHz and gain 0.8, removes the silence at the
end (below -60 dB), encodes mono MP3 at 64 kbit/s with ffmpeg and writes `MIDI.Soundfont.percussion = {"B1": "data:audio/mp3;base64,..."}`, each key
named with flats as keyName in gui/frontend/public/score/sound-sources.js names a pitch. Needs fluidsynth, ffmpeg and the python3 package mido.
"""
import base64
import os
import subprocess
import sys
import tempfile

import mido

FIRST_KEY = 35
LAST_KEY = 81
NAMES = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]


def key_name(key):
    return NAMES[key % 12] + str(key // 12 - 1)


def render_key(sf2, key, folder):
    midi_path = os.path.join(folder, "k.mid")
    wav_path = os.path.join(folder, "k.wav")
    mp3_path = os.path.join(folder, "k.mp3")
    midi = mido.MidiFile(ticks_per_beat=480)
    track = mido.MidiTrack()
    midi.tracks.append(track)
    track.append(mido.Message("note_on", channel=9, note=key, velocity=100, time=0))
    track.append(mido.Message("note_off", channel=9, note=key, velocity=0, time=480 * 3))
    midi.save(midi_path)
    subprocess.run(["fluidsynth", "-ni", "-q", "-F", wav_path, "-r", "44100", "-g", "0.8", sf2, midi_path], check=True, capture_output=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav_path, "-ac", "1", "-af",
                    "silenceremove=stop_periods=-1:stop_duration=0.3:stop_threshold=-60dB", "-b:a", "64k", mp3_path], check=True)
    with open(mp3_path, "rb") as handle:
        return base64.b64encode(handle.read()).decode()


def main(argv):
    if len(argv) != 3:
        sys.stderr.write(__doc__)
        return 1
    sf2, output = argv[1], argv[2]
    rows = []
    with tempfile.TemporaryDirectory() as folder:
        for key in range(FIRST_KEY, LAST_KEY + 1):
            rows.append('"%s": "data:audio/mp3;base64,%s"' % (key_name(key), render_key(sf2, key, folder)))
    with open(output, "w") as handle:
        handle.write("if (typeof(MIDI) === 'undefined') var MIDI = {};\n")
        handle.write("if (typeof(MIDI.Soundfont) === 'undefined') MIDI.Soundfont = {};\n")
        handle.write("MIDI.Soundfont.percussion = {\n")
        handle.write(",\n".join(rows))
        handle.write("\n}\n")
    print(len(rows), os.path.getsize(output))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
