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

    t.note("y/a.md", "# A\n\nWe mark with `TODO:` here. METODO: uno.\n\n    TODO: indented code\n\n- ```\n  TODO: in a list\n  ```\n\n[[b]]\n")
    t.note("y/b.md", "# B\n\n[[a]] <!-- TODO: hidden -->\n\n- FIXME(luca): item\n")
    rep = t.glance("--doctor", t.dir / "y", code=None).json()
    t.check("AGT-DOCTOR-8", note(rep, "a.md")["todos"] == 0 and note(rep, "b.md")["todos"] == 2)

    t.note("z/a.md", "# A\n\n[b](my%20note.md#top) and [c](sub/my%20note.md)\n")
    t.note("z/my note.md", "# B\n\n[[a]]\n")
    t.note("z/sub/my note.md", "# C\n\n[gone](no%20note.md)\n")
    rep = t.glance("--doctor", t.dir / "z", code=None).json()
    t.check("AGT-DOCTOR-9", note(rep, "a.md")["dangling"] == [] and note(rep, "sub/my note.md")["inbound"] == 1
            and note(rep, "sub/my note.md")["dangling"] == ["no%20note.md"])

    # Reading the folder again for every link took 10 s here.
    for i in range(500):
        t.note("many/d%d/n%d.md" % (i % 20, i), "# N\n\n" + " ".join("[[n%d]]" % ((i * 7 + k * 13) % 500) for k in range(10)))
    start = time.time()
    rep = t.glance("--doctor", t.dir / "many").json()
    t.check("AGT-DOCTOR-10", time.time() - start < 4 and rep["summary"]["notes"] == 500 and note(rep, "d0/n0.md")["inbound"] == 9)

    # A shared name is a fact worth a look, not a problem: the link works. One whose folders are wrong does not.
    for name, text in {"a/status": "[[index]]", "b/status": "[[status]] [[index]]", "index": "[[status]] [[status]] [[a/status]] [[b/status]]"}.items():
        t.note("s/%s.md" % name, "# N\n\n%s\n" % text)
    r = t.glance("--doctor", t.dir / "s", code=None)
    rep = r.json()
    t.check("AGT-DOCTOR-30", r.code == 0 and rep["summary"]["clean"] is True and rep["summary"].get("ambiguous") == 1
            and note(rep, "index.md").get("ambiguous") == [{"link": "status", "notes": 2, "leads_to": "a/status.md"}]
            and all(n["flags"] == [] for n in rep["notes"]) and "ambiguous" not in note(rep, "b/status.md"))
    t.note("s/index.md", "# N\n\n[[old/status]] [moved](old/one.md) [[a/status]] [[b/status]] [[one]]\n")
    t.note("s/c/one.md", "# One\n\n[[index]]\n")
    r = t.glance("--doctor", t.dir / "s", code=None)
    t.check("AGT-DOCTOR-31", r.code == 2 and note(r.json(), "index.md")["dangling"] == ["old/status"])
