"""Mix music and sound effects from audio.json under a silent film (needs numpy, ffmpeg).

Usage: mix_audio.py IN.mp4 OUT.mp4. Times in audio.json are film times, so a clip that
stops early just gets the beginning. Music is laid in parts, each taking the track from a
time ("from") to a place in the film ("at", "until"). Each effect is placed by its loudest moment, or by its first audible one with "align": "start",
and loses its low end, so nothing thumps. Files live in public/audio/, which git ignores:
the Mixkit licences allow ads and social media, not redistribution.
"""
from functools import lru_cache
import json
import re
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np

SR = 48000
LOUDNESS = -14.0            # LUFS, what social feeds play at
MUSIC = -17.0               # dB RMS of the longest part of the music
SFX_FLOOR = 110             # Hz: effects are cut below this
ROOT = Path(__file__).resolve().parent.parent
AUDIO = ROOT / "public/audio"


@lru_cache(maxsize=24)
def load(path):
    """Decode a file to stereo floats."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-ac", "2", "-ar", str(SR), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, 2).astype(np.float64)


def db(x):
    """Decibels to a factor."""
    return 10 ** (x / 20)


def fade(x, into, out):
    """Fade the ends of x, in seconds."""
    a, b = min(int(into * SR), len(x)), min(int(out * SR), len(x))
    x[:a] *= np.linspace(0, 1, a)[:, None]
    x[len(x) - b:] *= np.linspace(1, 0, b)[:, None]
    return x


def cut_lows(x):
    """Remove everything well below SFX_FLOOR."""
    n = len(x)
    f = np.fft.rfftfreq(2 * n, 1 / SR)
    keep = 1 / (1 + (SFX_FLOOR / np.maximum(f, 1e-6)) ** 6)
    return np.fft.irfft(np.fft.rfft(x, 2 * n, axis=0) * keep[:, None], axis=0)[:n]


def place(mix, x, at):
    """Add x to mix with its first sample at `at` (in samples), cutting what falls outside."""
    x, at = (x[-at:], 0) if at < 0 else (x, at)
    x = x[:max(len(mix) - at, 0)]
    mix[at:at + len(x)] += x


def add_music(mix, music):
    """Lay the parts of the track, scaled so that the longest one sits at MUSIC."""
    track = load(AUDIO / music["file"])
    cuts = [track[int(p["from"] * SR):][:int((p["until"] - p["at"]) * SR)].copy() for p in music["parts"]]
    level = db(MUSIC) / np.sqrt(np.mean(max(cuts, key=len) ** 2))
    for p, x in zip(music["parts"], cuts):
        fade(x, p.get("in", 0.01), p["out"])
        place(mix, x * level * db(p.get("gain_db", 0)), int(p["at"] * SR))


def score_edit(mix, edit):
    """Make room in the music for ten key clicks locked to the actual insert-mode frames."""
    frames = edit["frames"]
    assert len(frames) == len(edit["gain_db"]) == len(edit["rate"]) == 10
    # Hold the tune under the correction, letting it rise again as the file is saved.
    t = np.arange(len(mix)) / SR
    a, b = frames[0] / 30, frames[-1] / 30
    u = np.interp(t, [a - .38, a - .04, b + .06, b + .53], [0, 1, 1, 0])
    mix *= db(-3.2 * u * u * (3 - 2 * u))[:, None]
    return [dict(id=edit["id"], at=f / 30, gain_db=gain, rate=rate,
                 pan=-.035 + .041 * max(0, i - 5))
            for i, (f, gain, rate) in enumerate(zip(frames, edit["gain_db"], edit["rate"]))]


def add_effects(mix, effects):
    """Place every effect of the cue sheet."""
    for s in effects:
        x = load(AUDIO / "sfx" / ("%d.mp3" % s["id"]))
        if "rate" in s:
            # Small variations of the same key, with the transient aligned after resampling.
            t = np.arange(0, len(x), s["rate"])
            x = np.column_stack([np.interp(t, np.arange(len(x)), ch) for ch in x.T])
        level = np.abs(x).max(axis=1)
        first = max(int(np.argmax(level > level.max() * 0.05)) - 200, 0)
        lead = 0 if s.get("align") == "start" else int(np.argmax(level)) - first
        x = cut_lows(x / level.max() * 0.7 * db(s["gain_db"]))[first:]
        pan = s.get("pan", 0)
        x *= np.sqrt([1 - pan, 1 + pan])
        if "len" in s:
            x = x[:int(s["len"] * SR)]
        place(mix, fade(x.copy(), 0.004, 0.25 if "len" in s else 0.03), int(s["at"] * SR) - lead)


def main():
    film, out = sys.argv[1:3]
    cue = json.loads((ROOT / "audio.json").read_text())
    seconds = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", film],
                                   capture_output=True, text=True, check=True).stdout)
    mix = np.zeros((int(seconds * SR), 2))
    add_music(mix, cue["music"])
    add_effects(mix, cue["sfx"] + score_edit(mix, cue["edit"]))
    fade(mix, 0, 0.6)
    mix = np.tanh(mix * 1.1)                  # soft ceiling: keeps the quiet parts quiet
    with tempfile.NamedTemporaryFile(suffix=".wav") as tmp:
        with wave.open(tmp.name, "wb") as w:
            w.setnchannels(2), w.setsampwidth(2), w.setframerate(SR)
            w.writeframes((mix * 32767).astype("<i2").tobytes())
        log = subprocess.run(["ffmpeg", "-hide_banner", "-i", tmp.name, "-af", "ebur128", "-f", "null", "-"],
                             capture_output=True, text=True, check=True).stderr
        gain = LOUDNESS - float(re.findall(r"I:\s+(-?[\d.]+) LUFS", log)[-1])
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", film, "-i", tmp.name, "-map", "0:v", "-map", "1:a", "-c:v", "copy",
                        "-af", "volume=%.2fdB,alimiter=limit=0.80:level=false:latency=true" % gain, "-ar", str(SR), "-c:a", "aac",
                        "-b:a", "256k", "-movflags", "+faststart", out], check=True)


if __name__ == "__main__":
    main()
