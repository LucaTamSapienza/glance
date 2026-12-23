"""Verify the actual launch files before publishing either master in out/."""
import json
import re
import subprocess
import sys
from pathlib import Path


def decode(path, *args):
    """Fail on decode errors, even when FFmpeg could conceal them."""
    return subprocess.check_output(["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-i", path, *args])


def frames(path):
    """Read a digest for each decoded frame so the two edits can be compared exactly."""
    raw = decode(path, "-map", "0:v:0", "-f", "framemd5", "-").decode()
    return [line.rsplit(",", 1)[1].strip() for line in raw.splitlines() if not line.startswith("#")]


def inspect(path, audio):
    """Check all timestamps, codec metadata and presentation lengths."""
    info = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-of", "json", "-show_entries",
        "frame=media_type,best_effort_timestamp_time:stream=codec_name,codec_type,width,height,pix_fmt,"
        "color_space,avg_frame_rate,duration,sample_rate,channels,start_time", path]))
    video, *sound = info["streams"]
    assert video["codec_name"] == "h264" and video["pix_fmt"] == "yuv420p"
    assert video["color_space"] == "bt709" and video["avg_frame_rate"] == "30/1"
    assert (video["width"], video["height"]) == (1920, 1080)
    assert len(sound) == int(audio)
    if audio:
        a = sound[0]
        assert a["codec_name"] == "aac" and a["channels"] == 2 and a["sample_rate"] == "48000"
    for stream in info["streams"]:
        assert float(stream["start_time"]) == 0 and abs(float(stream["duration"]) - 43) < .001
    pts = [float(f["best_effort_timestamp_time"]) for f in info["frames"] if f["media_type"] == "video"]
    assert len(pts) == 1290 and all(abs(t - i / 30) < .00001 for i, t in enumerate(pts))
    return info["streams"]


def levels(path):
    """Measure the decoded AAC rather than the PCM being sent into the encoder."""
    result = subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-i", path, "-vn",
                             "-af", "ebur128=peak=true", "-f", "null", "-"],
                            text=True, capture_output=True, check=True)
    summary = result.stderr.split("Summary:")[-1]
    loudness = float(re.search(r"I:\s+(-?[\d.]+) LUFS", summary)[1])
    peak = float(re.search(r"Peak:\s+(-?[\d.]+) dBFS", summary)[1])
    assert abs(loudness + 14) < 1 and peak <= -1, summary
    return dict(integrated_lufs=loudness, true_peak_dbtp=peak)


def check_clicks(path):
    """Match each resampled key sound to the decoded mix within a quarter of a frame."""
    import numpy as np
    from mix_audio import load, score_edit, add_effects, ROOT, SR

    edit = json.loads((ROOT / "audio.json").read_text())["edit"]
    track = load(path).mean(axis=1)
    reference = np.zeros((len(track), 2))
    cues = score_edit(reference, edit)
    add_effects(reference, cues)
    clicks = reference.mean(axis=1)
    offsets = []
    for cue in cues:
        t = round(cue["at"] * SR)
        click = clicks[t - 800:t + 1168]
        window = track[t - 1400:t + 1768]
        correlation = np.correlate(window, click, mode="valid")
        index = int(np.argmax(correlation))
        match = window[index:index + len(click)]
        strength = correlation[index] / (np.linalg.norm(click) * np.linalg.norm(match))
        assert abs(index - 600) < SR / 120 and strength > .2, (cue, index, strength)
        offsets.append(index - 600)
    return offsets


def main(work):
    """Verify both encodes against their sources and keep a small quality report."""
    master = work / "glance.mp4"
    silent = work / "glance-silent.mp4"
    report = {"streams": inspect(master, True), "audio": levels(master)}
    report["click_offsets_samples"] = check_clicks(master)
    inspect(silent, False)
    first, last = (frames(work.parent / name) for name in ("film-so-far.mp4", "closing.mp4"))
    assert (len(first), len(last)) == (630, 660)
    assert first + last == frames(silent) == frames(master), "Picture changed during assembly"
    black = decode(master, "-vf", "select=eq(n\\,1289),format=gray", "-frames:v", "1",
                   "-pix_fmt", "gray", "-f", "rawvideo", "-")
    assert len(black) == 1920 * 1080 and max(black) <= 3, "Last frame is not black"
    report.update(matching_frames=len(first + last), final_frame_max=max(black))
    (work / "verified.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
