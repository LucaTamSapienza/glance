"""Hold back reflected light under the two rooftop titles on the release print."""
from pathlib import Path
import subprocess
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
NEGATIVE = ROOT / "out/film-frames"
PRINT = ROOT / "out/launch/print"
FIRST, STOP = 1051, 1196
W, H = 1920, 1080
SHADE = 690


def smooth(a, b, x):
    """Smooth the transitions both across the frame and over the edit."""
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def window():
    """Build a soft knee between dim paper, reflected light and the warm cut letters."""
    x = np.arange(256)
    weight = .33 * smooth(30, 147, x) * (1 - smooth(173, 219, x))
    return (smooth(SHADE, 785, np.arange(H))[:, None] * weight).astype(np.float32)


def expose(frame, image, mask):
    """Multiply all three channels equally to preserve the paper colour."""
    strength = smooth(FIRST, 1064, frame) * (1 - smooth(1164, STOP, frame))
    pixels = image[SHADE:]
    gain = 1 - strength * mask[np.arange(SHADE, H)[:, None], pixels[:, :, 0]]
    pixels[:] = pixels * gain[:, :, None].astype(np.float32) + .5


def develop(first, stop):
    """Stream only the skyline from the original lossless masters into the encoder tray."""
    mask = window()
    opts = ["ffmpeg", "-v", "error", "-xerror", "-nostdin", "-y"]
    raw = ["-f", "rawvideo", "-pix_fmt", "rgb24"]
    read = opts + ["-start_number", str(first), "-i", NEGATIVE / "%04d.png",
                   "-frames:v", str(stop - first), *raw, "-"]
    write = opts + [*raw, "-video_size", f"{W}x{H}", "-i", "-", "-compression_level", "2",
                    "-start_number", str(first), PRINT / "%04d.png"]
    with subprocess.Popen(read, stdout=subprocess.PIPE) as src, subprocess.Popen(write, stdin=subprocess.PIPE) as dest:
        image = np.empty((H, W, 3), dtype=np.uint8)
        for f in range(first, stop):
            if src.stdout.readinto(image) != image.nbytes:
                raise RuntimeError(f"Incomplete skyline at {f}")
            expose(f, image, mask)
            dest.stdin.write(image)
        dest.stdin.close()
        if src.wait() or dest.wait():
            raise RuntimeError("Failed to develop the skyline")


def main():
    """Keep the original frames intact and give FFmpeg one continuous print sequence."""
    PRINT.mkdir(exist_ok=True, parents=True)
    if len(sys.argv) > 1:
        for f in map(int, sys.argv[1:]):
            develop(f, f + 1)
        return
    for f in range(630, 1290):
        name = f"{f:04d}.png"
        if FIRST <= f < STOP:
            continue
        link = PRINT / name
        if link.is_symlink():
            link.unlink()
        link.symlink_to(NEGATIVE / name)
    develop(FIRST, STOP)


if __name__ == "__main__":
    main()
