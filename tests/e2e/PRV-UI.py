"""PRV-UI: what can be checked without a window: the installed layout and refused files."""
import os
import subprocess
import sys

from e2e import ROOT


def run(t):
    # The shell may hand make a literal ~ (zsh does); it means the home folder.
    env = {k: v for k, v in t.env().items() if k not in ("MAKEFLAGS", "MAKELEVEL", "MFLAGS")}
    made = subprocess.run(["make", "install", "PREFIX=~/.local", "DESTDIR="], cwd=str(ROOT), env=env,
                          capture_output=True, text=True, timeout=120)
    prefix = t.home / ".local"
    literal = (ROOT / "~").exists()
    app = prefix / "libexec/glance/Glance.app/Contents/MacOS/Glance"
    t.check("PRV-UI-9", made.returncode == 0 and not literal and os.access(prefix / "bin/glance", os.X_OK)
            and os.access(prefix / "bin/glance-render", os.X_OK)
            and (sys.platform != "darwin" or os.access(app, os.X_OK)), made.stderr[-400:])

    (t.dir / "folder").mkdir()
    refused = [t.glance(name, "--ui", code=None) for name in ("folder", "missing.md")]
    t.check("PRV-UI-10", all(r.code == 1 and name in r.err for r, name in zip(refused, ("folder", "missing.md"))))
