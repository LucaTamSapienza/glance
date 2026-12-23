"""Look for faults a still sheet hides: flicker, stuck frames and wrong single frames.

Usage: check_film.py FILM.mp4 (needs numpy, ffmpeg). Reads the finished film small and grey,
so 43 seconds take a few seconds. Exits 1 and names the frames when something is wrong.
"""
import subprocess
import sys

import numpy as np

W, H = 192, 108


def runs(frames, gap=4):
    """Join neighbouring frame numbers into (first, last) pairs."""
    out = []
    for f in frames:
        if out and f - out[-1][1] <= gap:
            out[-1][1] = f
        else:
            out.append([f, f])
    return out


def main():
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", sys.argv[1], "-vf", "scale=%d:%d" % (W, H), "-pix_fmt", "gray",
                          "-f", "rawvideo", "-"], capture_output=True, check=True).stdout
    film = np.frombuffer(raw, np.uint8).reshape(-1, H, W).astype(np.float32)
    step = np.abs(np.diff(film, axis=0)).mean(axis=(1, 2))          # how far each frame is from the one before
    skip = np.abs(film[2:] - film[:-2]).mean(axis=(1, 2))           # and from the one before that
    # Flicker: a frame far from both neighbours while they are close to each other.
    odd = [i + 1 for i in range(len(skip)) if min(step[i], step[i + 1]) > max(1.6 * skip[i], 2.0)]
    stuck = [i + 1 for i in range(len(step)) if step[i] < 0.02]
    print("%d frames, %.1f s" % (len(film), len(film) / 30))
    for name, found in (("flicker", odd), ("stuck", stuck)):
        print("%s: %s" % (name, ", ".join("%.2f-%.2f s (%d-%d)" % (a / 30, b / 30, a, b) for a, b in runs(found)) or "none"))
    sys.exit(1 if odd or stuck else 0)


main()
