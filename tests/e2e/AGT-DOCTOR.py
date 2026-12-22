"""AGT-DOCTOR: the vault hygiene report and its exit codes."""
import json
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

    t.note("e/a.md", "# A\n\n![[b]] ![[gone]] ![[gone.png|300]]\n\n![alt](lost.png)\n")
    t.note("e/b.md", "# B\n\n[[a]]\n")
    r = t.glance("--doctor", t.dir / "e", code=None)
    rep = r.json()
    t.check("AGT-DOCTOR-40", r.code == 2 and note(rep, "a.md")["dangling"] == ["gone", "gone.png", "lost.png"]
            and note(rep, "b.md")["dangling"] == [] and rep["summary"]["dangling"] == 1, rep)

    # One missing file among embeds that are all fine: only it is named.
    t.note("f/notes/a.md", "# A\n\n![[deep.png]] ![[Deep.PNG|300]] ![[img/deep.png]] ![[doc.pdf#page=2]] ![x](my%20pic.png) ![x](my%20pic.png?raw=true)\n\n"
           "![x](https://example.com/a.png) ![x](//example.com/a.png) ![x](data:image/png;base64,AAAA) ![[#A]] ![[../b]]\n\n"
           "| a |\n|---|\n| ![[deep.png\\|300]] [[b\\|text]] |\n\n![[g/deep.png]]\n")
    t.note("f/b.md", "# B\n\n[[a]]\n")
    for name in ("files/img/deep.png", "files/doc.pdf", "files/my pic.png"):
        t.note("f/" + name, "x")
    rep = t.glance("--doctor", t.dir / "f", code=None).json()
    t.check("AGT-DOCTOR-41", note(rep, "notes/a.md")["dangling"] == ["g/deep.png"], rep)

    t.note("g/hub.md", "# Hub\n\n![[part#Some heading]] ![[plan.png]]\n")
    t.note("g/part.md", "# Part\n")
    t.note("g/plan.png.md", "# About the picture\n")
    t.note("g/plan.png", "x")
    rep = t.glance("--doctor", t.dir / "g", code=None).json()
    t.check("AGT-DOCTOR-42", note(rep, "part.md")["inbound"] == 1 and note(rep, "part.md")["flags"] == []
            and note(rep, "hub.md")["outbound"] == 1 and note(rep, "plan.png.md")["flags"] == ["orphan"], rep)

    t.note("h/a.md", "# A\n\n```\n![[one.png]]\n![x](two.png)\n```\n\nWrite `![[three.png]]`.\n\n    ![[four.png]]\n\n![[five.png]]\n")
    rep = t.glance("--doctor", t.dir / "h", code=None).json()
    t.check("AGT-DOCTOR-43", note(rep, "a.md")["dangling"] == ["five.png"], rep)

    out = t.dir / "outside"
    t.note("k/sub/a.md", "# A\n\n![[../../outside/s.png]] ![x](../../outside/s.png) ![x](%s/s.png) ![[%s/s.png]] ![[link.png]] ![[door/s.png]] "
           "![[../gone.png]] ![[gone.png]]\n" % (out, out))
    (t.dir / "k/link.png").symlink_to(out / "s.png")
    (t.dir / "k/door").symlink_to(out)
    ask = {"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": "vault_doctor", "arguments": {"dir": "."}}}
    seen = []
    out.mkdir()
    for _ in range(2):                                  # without the file outside, then with it
        replies, _res = t.mcp(ask, root=t.dir / "k")
        seen.append(note(json.loads(replies[0]["result"]["content"][0]["text"]), "sub/a.md")["dangling"])
        (out / "s.png").write_text("x")
    t.check("AGT-DOCTOR-44", seen == [["../gone.png", "gone.png"]] * 2, seen)
