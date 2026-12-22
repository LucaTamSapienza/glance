"""AGT-READS: bounded read commands that return JSON an agent can parse."""
import os
import re
import time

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

    gone = t.glance("--backlinks", "zzz", v).json()
    folders = [t.glance(*a, code=None) for a in (("--backlinks", "c", t.dir / "nodir"), ("--neighbors", "c", t.dir / "nodir"),
               ("--graph", t.dir / "nodir"), ("--since", 0, t.dir / "nodir"), ("--context", "x", t.dir / "nodir"))]
    t.check("AGT-READS-11", gone == {"note": "zzz", "found": False, "backlinks": []} and back["found"] is True
            and all(r.code == 1 and r.json() == {"ok": False, "error": "cannot read vault directory"} for r in folders))

    lang = t.note("lang.md", "# T\n\n## C\n\nplain c\n\n## C++\n\nplus plus\n\n## Citt\u00e0 \u2014 UNO\n\nurbs\n")
    got = {a: t.glance("--section", "%s#%s" % (lang, a)).json() for a in ("C++", "c", "C&", "citt\u00e0-uno", "citt-uno")}
    t.check("AGT-READS-12", "plus plus" in got["C++"].get("text", "") and "plain c" in got["c"].get("text", "")
            and not got["C&"]["found"] and "urbs" in got["citt\u00e0-uno"].get("text", "") and not got["citt-uno"]["found"])

    t.note("m/api.md", "# API\n")
    t.note("m/x.md", "# X\n\na rapid therapist\n\nsee [[api]] here\n")
    t.note("m/y.md", "# Y\n\napi first\n\nread [the docs][d] now\n\n[d]: api.md\n")
    m = t.glance("--backlinks", "api", t.dir / "m", "--context").json()["backlinks"]
    t.check("AGT-READS-13", {b["note"]: b["context"] for b in m} == {"x.md": "see [[api]] here", "y.md": "read [the docs][d] now"})

    t.note("n/README.md", "# R\n\n[site](https://example.com/a/plan.md) [d](docs/README.md) [s](my%20plan.md)\n")
    t.note("n/docs/README.md", "# D\n\n[up](../README.md)\n")
    t.note("n/docs/use.md", "# U\n\n[here](README.md)\n")
    t.note("n/plan.md", "# P\n")
    t.note("n/my plan.md", "# M\n")
    n = t.dir / "n"
    edges = {(e["from"], e["to"]) for e in t.glance("--graph", n).json()["edges"]}
    linking = {q: {b["note"] for b in t.glance("--backlinks", q, n).json()["backlinks"]} for q in ("plan", "docs/README.md")}
    t.check("AGT-READS-14", edges == {("README.md", "docs/README.md"), ("README.md", "my plan.md"),
                                      ("docs/README.md", "README.md"), ("docs/use.md", "docs/README.md")}
            and linking == {"plan": set(), "docs/README.md": {"README.md", "docs/use.md"}})

    latin = t.dir / "latin.md"
    latin.write_bytes(b"# Caf\xe9\n\n\xc3\xa8 \xff\n")
    t.check("AGT-READS-15", t.glance("--outline", latin).json()[0]["title"] == "Caf\ufffd"
            and "\u00e8 \ufffd" in t.glance("--section", latin).json()["text"])

    # Command lines that ask for nothing glance knows end at once with status 2; none opens the editor.
    doc = t.note("cli/doc.md", "# C# notes\n\nsharp\n\n## Q #1\n\none\n")
    wrong = [["--outline"], ["--section"], ["--links"], ["--context"], ["--backlinks", "a"], ["--neighbors", "a"], ["--since", "5"],
             ["--graph"], ["--edit", doc, "append", "x"], ["--set-frontmatter", doc, "k"], ["--export"], ["--theme"],
             ["--version"], ["--outlin", doc], [doc, "--outline"],
             ["--outline", doc, "--dept", "1"], ["--context", "q", t.dir, "--budgte", "9"]]
    got = [t.glance(*a, code=None) for a in wrong]
    t.check("AGT-READS-16", all(r.code == 2 and not r.out and ("usage: " in r.err or "unknown option" in r.err) for r in got))
    numbers = [["--context", "sharp", t.dir, "--budget", n] for n in ("abc", "4k", "-1", "9" * 30, "")]
    numbers += [["--context", "sharp", t.dir, "--budget"], ["--outline", doc, "--depth", "x"], ["--neighbors", "doc", t.dir, "--depth", "1.5"],
                ["--since", "2026-12-01", t.dir]]
    got = [t.glance(*a, code=None) for a in numbers]
    t.check("AGT-READS-17", all(r.code == 2 and not r.out and "needs a whole number" in r.err for r in got))
    got = [t.glance(flag, t.dir / "cli", code=None) for flag in ("--outline", "--section", "--links")]
    t.check("AGT-READS-18", all(r.code == 1 and not r.out and "cli" in r.err for r in got))
    hashed = t.note("cli/a#b.md", "# H\n")
    t.check("AGT-READS-19", all(t.glance("--section", a, code=None).out.startswith('{"anchor":"%s","found":true' % anchor)
                                for a, anchor in (("%s#C# notes" % doc, "C# notes"), ("%s#Q #1" % doc, "Q #1"),
                                                  (hashed, ""), ("%s#H" % hashed, "H"))))

    held = t.note("held.md", "## A\n\nw1\n\n> ## Quoted\n> w2\n\n- ## Listed\n\n  w3\n\n- w4\n\nw5\n\n##\n\nw6\n")
    titles = [h["title"] for h in t.glance("--outline", held).json()]
    has = {a: re.findall(r"w\d", t.glance("--section", "%s#%s" % (held, a)).json()["text"]) for a in titles}
    t.check("AGT-READS-20", has == {"A": ["w1", "w2", "w3", "w4", "w5"], "Quoted": ["w2"], "Listed": ["w3"]}, has)

    (t.dir / "wide.png").write_bytes(b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x64\0\0\x03\xe8\x08\x02\0\0\0")
    text = [t.glance("--section", t.note("pic%s" % name, "# P\n\n![alt](%s)\n\nafter\n" % name)).json()["text"] for name in ("wide.png", "none.png")]
    t.check("AGT-READS-21", text[0] == text[1] and "alt\n\nafter" in text[0], text)

    # One rule for a name that several notes have: the note beside the link, else the nearest.
    s = t.dir / "same"
    t.note("same/a/status.md", "# A\n")
    t.note("same/b/status.md", "# B\n")
    t.note("same/b/log.md", "[[status]] [[status#B|here]] [s](status.md)\n")
    t.note("same/b/deep/far.md", "[[status]]\n")
    t.note("same/c/path.md", "[[a/status]] [x](../b/status.md) [[old/log]]\n")
    t.note("same/out.md", "[up](../log.md)\n")
    graph = t.glance("--graph", s).json()["edges"]
    leads = lambda note: [e["to"] for e in graph if e["from"] == note]
    t.check("AGT-READS-40", [set(leads(n)) for n in ("b/log.md", "b/deep/far.md")] == [{"b/status.md"}] * 2
            and leads("c/path.md") == ["a/status.md", "b/status.md", "b/log.md"], graph)
    t.check("AGT-READS-44", leads("out.md") == [], graph)

    for i in range(30):
        t.note("many/p%02d/README.md" % i, "# P\n\n[[only%d]]\n" % i)
        t.note("many/p%02d/only%d.md" % (i, i), "# O\n\n[[README]]\n")
    t.note("many/README.md", "# Root\n")
    many, ok = t.dir / "many", True
    for flag, key in (("--neighbors", "neighbors"), ("--backlinks", "backlinks")):
        r = t.glance(flag, "README", many, code=None)
        no = r.json()
        ok = ok and r.code == 1 and no["ok"] is False and no["matches"] == 31 and len(no.get("candidates", [])) == 20
        for name in no.get("candidates", []):
            got = t.glance(flag, name, many).json()
            i = name[1:3]
            ok = ok and got["resolved"] == name and [n["note"] for n in got[key]] == (["p%s/only%d.md" % (i, int(i))] if "/" in name else [])
        one, astray = t.glance(flag, "only7", many).json(), t.glance(flag, "p08/only7", many).json()
        ok = ok and one["resolved"] == "p07/only7.md" and not astray["found"] and astray[key] == []
    t.check("AGT-READS-41", ok, no)

    log = t.note("log.md", "# Log\n\n## 1.2\n\n### Added\n\nw1\n\n## 1.1\n\n### Added\n\nw2\n\n### Fixed\n\nw3\n\n"
                           "## Added\n\nw4\n\n## Twin\n\nw5\n\n## Twin\n\nw6\n")
    ask = lambda note, anchor: t.glance("--section", "%s#%s" % (note, anchor), code=None)
    words = lambda r: re.findall(r"w\d", r.json().get("text", "")) if r.code == 0 else r.json()
    no, twins = ask(log, "Added"), ask(log, "Twin")
    named = no.json().get("candidates", []) + twins.json().get("candidates", [])
    t.check("AGT-READS-42", no.code == 1 and no.json()["ok"] is False and no.json()["matches"] == 3 and no.json()["lines"] == [5, 11, 19]
            and twins.code == 1 and [words(ask(log, a)) for a in named] == [["w1"], ["w2"], ["w4"], ["w5"], ["w6"]]
            and words(ask(log, "log > 1.1 > ## fixed")) == ["w3"] and ask(log, "1.2 > Fixed").json()["found"] is False, named)

    signs = t.note("signs.md", "# T\n\n## A > B\n\nw1\n\n## A\n\n### B\n\nw2\n\n## x > y\n\n### C\n\nw3\n\n## C\n\nw4\n\n## Call @7\n\nw5\n")
    t.check("AGT-READS-43", [words(ask(signs, a)) for a in ("A > B", "T > A > B", "B", "x > y > C", "T > x > y > C", "Call @7")]
            == [["w1"], ask(signs, "T > A > B").json(), ["w2"], ["w3"], ["w3"], ["w5"]]
            and ask(signs, "T > A > B").json()["candidates"] == ["A > B", "B"])

    # A note made to be slow: every heading looks like a path, and each fits the one asked for.
    arrows = " > ".join("a" * 30)
    slow = t.note("slow.md", "# T\n\n" + "## %s > a\n\n### %s\n\nx\n\n" % (arrows, arrows) * 1000)
    start = time.time()
    no = ask(slow, arrows).json()
    t.check("AGT-READS-45", time.time() - start < 5 and no.get("matches") == 1000 and len(no["candidates"]) <= 20
            and ask(slow, no["candidates"][3]).code == 0)
