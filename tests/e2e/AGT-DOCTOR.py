"""AGT-DOCTOR: the vault hygiene report and its exit codes."""
import os
import time


def note(report, name):
    return next(n for n in report["notes"] if n["note"] == name)


def run(t):
    t.note("v/clean.md", "# Clean\n\nlinks to [[other]]\n")
    t.note("v/other.md", "# Other\n\nback to [[clean]]\n")
    r = t.glance("--doctor", t.dir / "v", code=None)
    rep = r.json()
    t.check("AGT-DOCTOR-1", r.code == 0 and rep["summary"]["clean"] is True
            and rep["summary"]["notes"] == 2 and note(rep, "clean.md")["flags"] == [])

    t.note("w/a.md", "# A\n\nsee [[ghost]] and [[b]]\n")
    t.note("w/b.md", "# B\n\nback [[a]]\n")
    t.note("w/lonely.md", "# Lonely\n\nnobody links here\n")
    t.note("w/todo.md", "# Todo\n\nTODO: finish\n\nand [[a]]\n")
    t.note("w/fenced.md", "# Fenced\n\n```\nTODO: not a marker\n[[nowhere]]\n```\n\nlink [[a]]\n")
    r = t.glance("--doctor", t.dir / "w", code=None)
    rep = r.json()
    t.check("AGT-DOCTOR-2", r.code == 2 and note(rep, "a.md")["dangling"] == ["ghost"]
            and "dangling-links" in note(rep, "a.md")["flags"] and rep["summary"]["dangling"] == 1)
    t.check("AGT-DOCTOR-3", "orphan" in note(rep, "lonely.md")["flags"]
            and "orphan" not in note(rep, "b.md")["flags"])
    t.check("AGT-DOCTOR-4", note(rep, "todo.md")["todos"] == 1 and note(rep, "fenced.md")["todos"] == 0
            and note(rep, "fenced.md")["dangling"] == [])

    t.note("x/big.md", "# Big\n\n" + "line\n" * 150 + "[[old]]\n")
    old = t.note("x/old.md", "# Old\n\n[[big]]\n")
    stale = time.time() - 60 * 86400
    os.utime(old.path, (stale, stale))
    r = t.glance("--doctor", t.dir / "x", code=None)
    rep = r.json()
    t.check("AGT-DOCTOR-5", r.code == 2 and "oversized" in note(rep, "big.md")["flags"] and "stale" in note(rep, "old.md")["flags"]
            and "stale" not in note(rep, "big.md")["flags"])

    r = t.glance("--doctor", t.dir / "missing-folder", code=None)
    t.check("AGT-DOCTOR-6", r.code == 1 and r.json()["ok"] is False)

    # Every problem the doctor knows is in this vault; reporting them must not touch it.
    old = t.note("x/bad.md", "# Bad\n\nTODO: fix [[ghost]]\n" + "line\n" * 200)
    stamp = time.time() - 60 * 86400
    os.utime(old.path, (stamp, stamp))

    def state():
        return {str(p): (p.read_bytes() if p.is_file() else None, p.stat().st_mode, p.stat().st_mtime)
                for p in [t.dir / "x", *(t.dir / "x").rglob("*")]}
    before = state()
    r = t.glance("--doctor", t.dir / "x", code=None)
    t.check("AGT-DOCTOR-7", r.code == 2 and state() == before)
