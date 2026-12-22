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

    # The size of the report: the summary and the exit status are about the vault, not about what is shown.
    for i in range(800):
        t.note("large/projects/some-area/n%03d.md" % i, "# N\n\n[[n%03d]]\n" % ((i + 1) % 800))
    big = t.glance("--doctor", t.dir / "large")
    t.note("large/zz/todo.md", "# T\n\n[[n000]] TODO: this\n")
    t.note("large/zz/dead.md", "# D\n\n[[n000]] [[ghost]]\n")
    t.note("large/zz/alone.md", "# A\n")
    old = t.note("large/zz/old.md", "# O\n\n[[n000]]\n")
    os.utime(old.path, (stamp, stamp))
    r, every, one = (t.glance("--doctor", t.dir / "large", *a, code=None) for a in ([], ["--limit", 0], ["--limit", 1]))
    rep, full = r.json(), every.json()
    t.check("AGT-DOCTOR-20", len(big.out.encode()) <= 4 * 4000 and len(r.out.encode()) <= 4 * 4000
            and rep.get("total") == 804 and rep.get("shown") == len(rep["notes"]) > 20 and len(full["notes"]) == 804 and "total" not in full
            and rep["summary"] == full["summary"] == one.json()["summary"] and rep["summary"]["notes"] == 804)
    clean = t.glance("--doctor", t.dir / "v", "--limit", 1, code=None)
    t.check("AGT-DOCTOR-21", [r.code, every.code, one.code, big.code, clean.code] == [2, 2, 2, 0, 0]
            and clean.json()["summary"]["clean"] is True and clean.json().get("total") == 2 and one.json().get("shown") == 1)
    t.check("AGT-DOCTOR-22", [n["note"][3:] for n in rep["notes"][:4]] == ["dead.md", "todo.md", "alone.md", "old.md"]
            and one.json()["notes"] == rep["notes"][:1] and not any(n["flags"] for n in rep["notes"][4:]))

    t.note("dead/a.md", "# A\n\n" + " ".join("[[ghost-%d]]" % i for i in range(700)) + "\n")
    t.note("dead/b.md", "# B\n\n[[a]] [[gone]]\n")
    short, full = (t.glance("--doctor", t.dir / "dead", *a, code=None).json() for a in ([], ["--limit", 0]))
    t.check("AGT-DOCTOR-23", len(note(short, "a.md")["dangling"]) == 20 and note(short, "a.md").get("dangling_total") == 700
            and note(short, "b.md")["dangling"] == ["gone"] and "dangling_total" not in note(short, "b.md")
            and len(note(full, "a.md")["dangling"]) == 700 and "dangling_total" not in note(full, "a.md"))

    bad = [t.glance("--doctor", *a, code=None) for a in ([t.dir / "v", "--limit", "x"], ["--limit"], ["--limt", "3"])]
    here = t.run("glance", "--doctor", "--limit", "1", cwd=t.dir / "v").json()
    t.check("AGT-DOCTOR-24", all(r.code == 2 and not r.out and r.err for r in bad) and here["vault"] == "." and here.get("shown") == 1)
