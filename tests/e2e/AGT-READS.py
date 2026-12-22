"""AGT-READS: bounded read commands that return JSON an agent can parse."""
import os

A = ("# A\n\n## S1\n\nalpha text [[b]] and [web](http://e.com) and [rel](sub/c.md)\n\n"
     "### Deep dive\n\ndeep\n\n```\n## Fenced\n```\n\n## S2\n\nSIBLING-SENTINEL\n")


def run(t):
    a = t.note("v/a.md", A)
    t.note("v/b.md", "# B\n\n[[c]] [[d]]\n")
    t.note("v/d.md", "# D\n\nend\n")
    t.note("v/sub/c.md", "# C\n\nzebra unique\n")
    v = t.dir / "v"

    full = t.glance("--outline", a).json()
    shallow = t.glance("--outline", a, "--depth", 2, "--abstract").json()
    t.check("AGT-READS-1", [h["title"] for h in full] == ["A", "S1", "Deep dive", "S2"]
            and [h["level"] for h in full] == [1, 2, 3, 2])
    t.check("AGT-READS-2", [h["title"] for h in shallow] == ["A", "S1", "S2"]
            and shallow[1]["abstract"].startswith("alpha text"))

    s = t.glance("--section", "%s#S1" % a).json()
    slug = t.glance("--section", "%s#deep-dive" % a).json()
    miss = t.glance("--section", "%s#Nope" % a)
    t.check("AGT-READS-3", s.get("found") and "alpha text" in s.get("text", "") and "deep" in s.get("text", "")
            and "SIBLING-SENTINEL" not in s.get("text", "") and "SIBLING-SENTINEL" not in slug.get("text", "")
            and slug.get("found") and "Deep dive" in slug.get("text", "") and "deep" in slug.get("text", "")
            and "alpha" not in slug.get("text", "")
            and set(s["receipt"]) >= {"used_tokens", "raw_tokens", "saved_pct"}
            and s["receipt"]["used_tokens"] < s["receipt"]["raw_tokens"])
    t.check("AGT-READS-4", miss.json() == {"anchor": "Nope", "found": False})

    links = t.glance("--links", a).json()
    t.check("AGT-READS-5", links == [{"target": "b", "wiki": True},
                                     {"target": "http://e.com", "wiki": False},
                                     {"target": "sub/c.md", "wiki": False}])

    back = t.glance("--backlinks", "c", v, "--context").json()
    t.check("AGT-READS-6", {b["note"] for b in back["backlinks"]} == {"a.md", "b.md"}
            and any(b.get("context") == "[[c]] [[d]]" for b in back["backlinks"]))

    near1 = t.glance("--neighbors", "b", v).json()
    near2 = t.glance("--neighbors", "a", v, "--depth", 2).json()
    none = t.glance("--neighbors", "zzz", v).json()
    t.check("AGT-READS-7", {n["note"]: n["distance"] for n in near1["neighbors"]} == {"a.md": 1, "sub/c.md": 1, "d.md": 1}
            and {n["note"]: n["distance"] for n in near2["neighbors"]} == {"b.md": 1, "sub/c.md": 1, "d.md": 2}
            and none["found"] is False and none["neighbors"] == [])

    g = t.glance("--graph", v).json()
    edges = {(e["from"], e["to"]) for e in g["edges"]}
    t.check("AGT-READS-8", set(g["nodes"]) == {"a.md", "b.md", "d.md", "sub/c.md"}
            and edges == {("a.md", "b.md"), ("b.md", "sub/c.md"), ("b.md", "d.md"), ("a.md", "sub/c.md")})

    old = t.dir / "v" / "b.md"
    os.utime(old, (1_000_000_000, 1_000_000_000))
    since = t.glance("--since", 1_500_000_000, v).json()
    t.check("AGT-READS-9", {c["note"] for c in since["changed"]} == {"a.md", "d.md", "sub/c.md"}
            and t.glance("--since", 99_999_999_999, v).json()["changed"] == [])

    t.check("AGT-READS-10", t.glance("--outline", t.dir / "no-such.md", code=None).code == 1)

    # Command lines that ask for nothing glance knows end at once with status 2; none opens the editor.
    doc = t.note("cli/doc.md", "# C# notes\n\nsharp\n\n## Q #1\n\none\n")
    wrong = [["--outline"], ["--section"], ["--links"], ["--context"], ["--backlinks", "a"], ["--neighbors", "a"], ["--since", "5"],
             ["--graph"], ["--edit", doc, "append", "x"], ["--set-frontmatter", doc, "k"], ["--export"], ["--theme"],
             ["--version"], ["--outlin", doc], [doc, "--outline"],
             ["--outline", doc, "--dept", "1"], ["--context", "q", t.dir, "--budgte", "9"]]
    got = [t.glance(*a, code=None) for a in wrong]
    t.check("AGT-READS-40", all(r.code == 2 and not r.out and ("usage: " in r.err or "unknown option" in r.err) for r in got))
    numbers = [["--context", "sharp", t.dir, "--budget", n] for n in ("abc", "4k", "-1", "9" * 30, "")]
    numbers += [["--context", "sharp", t.dir, "--budget"], ["--outline", doc, "--depth", "x"], ["--neighbors", "doc", t.dir, "--depth", "1.5"],
                ["--since", "2026-12-01", t.dir]]
    got = [t.glance(*a, code=None) for a in numbers]
    t.check("AGT-READS-41", all(r.code == 2 and not r.out and "needs a whole number" in r.err for r in got))
    got = [t.glance(flag, t.dir / "cli", code=None) for flag in ("--outline", "--section", "--links")]
    t.check("AGT-READS-42", all(r.code == 1 and not r.out and "cli" in r.err for r in got))
    hashed = t.note("cli/a#b.md", "# H\n")
    t.check("AGT-READS-43", all(t.glance("--section", a, code=None).out.startswith('{"anchor":"%s","found":true' % anchor)
                                for a, anchor in (("%s#C# notes" % doc, "C# notes"), ("%s#Q #1" % doc, "Q #1"),
                                                  (hashed, ""), ("%s#H" % hashed, "H"))))
