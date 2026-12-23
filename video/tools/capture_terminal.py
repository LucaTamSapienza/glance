"""Film one real glance session as character grids, for the film's terminal scene.

An agent edits a note with `glance --edit` while the reader is open, the reader
reloads by itself, and a person corrects one word and saves. Every frame is what
glance painted. Usage: capture_terminal.py GLANCE OUT.json [COLUMNSxROWS] (run from video/).
"""
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("drive", HERE.parent / ".agents/skills/verify-glance/drive.py")
drive = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drive)

SIZE = tuple(int(n) for n in (sys.argv[3] if len(sys.argv) > 3 else "92x24").split("x"))
NOTE, HEADING = "decisions.md", "We moved to one weekly release"
AGENT_TEXT = "Next release: Wednesday at seven."     # the film has just asked why it is only on Tuesdays


def main():
    binary, out = str(Path(sys.argv[1]).resolve()), Path(sys.argv[2])
    opts = SimpleNamespace(bin=binary, vault=str(HERE / "vault"), file=NOTE, size=SIZE, theme="everforest",
                           config=None, background="dark")
    frames = []
    with tempfile.TemporaryDirectory(prefix="glance-film-") as tmp:
        s = drive.Session(opts, Path(tmp).resolve())

        def shoot(label):
            frames.append({"label": label, "cursor": [s.screen.x, s.screen.y], "grid": [
                [[c[0], c[1], c[2]] for c in row] for row in s.screen.grid]})

        def press(label, *steps):
            for step in steps:
                for data in drive.encode(step):
                    s.send(data)
                    s.settle()
                    shoot(label)
        try:
            s.settle(react=5, quiet=0.4, limit=6)
            shoot("open")
            press("scroll", *["j"] * 4)
            command = [binary, "--edit", NOTE, "append", HEADING, AGENT_TEXT]
            done = subprocess.run(command, cwd=s.notes, env=s.env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
            s.settle(react=3, quiet=0.4, limit=5)
            shoot("agent")
            press("find", "/Wednesday", "<enter>")
            press("insert", "i")
            press("fix", *["<del>"] * len("Wednes"), *"Tues")
            press("reader", "<esc>")
            press("save", ":w", "<enter>")
            note = (s.notes / NOTE).read_text()
        finally:
            s.close()
    out.write_text(json.dumps({"size": SIZE, "command": command[1:], "edit": json.loads(done.stdout or "{}"),
                               "frames": frames}, ensure_ascii=False, separators=(",", ":")))
    for label in dict.fromkeys(f["label"] for f in frames):
        f = [f for f in frames if f["label"] == label][-1]
        print("=== %s %s" % (label, f["cursor"]))
        print("\n".join("".join(c[0] for c in row).rstrip() for row in f["grid"]))
    print("frames %d, exit %d %s" % (len(frames), done.returncode, done.stderr))
    print("saved:", [l for l in note.split("\n") if "Next release" in l])


main()
