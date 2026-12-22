"""AGT-READS: bounded read commands that return JSON an agent can parse."""
import os
import re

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
    got = {a: t.glance("--section", "%s#%s" % (lang, a)).json() for a in ("C++", "C-", "C&", "citt\u00e0-uno", "citt-uno")}
    t.check("AGT-READS-12", "plus plus" in got["C++"].get("text", "") and "plain c" in got["C-"].get("text", "")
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

    # The size of an answer. The hub is linked three times by every note, so its edges would repeat.
    big, size = t.dir / "big", 800
    for i in range(size):
        name = "projects/a-long-enough-folder/note-%03d.md" % i
        near = " ".join("[[note-%03d]]" % ((i * 7 + k * 13) % size) for k in range(8))
        os.utime(t.note("big/" + name, "# N\n\n[[hub]] again [[hub]] and [so](../../hub.md) %s\n" % near).path, (1_600_000_000 + i,) * 2)
    os.utime(t.note("big/hub.md", "# Hub\n").path, (1_600_000_000, 1_600_000_000))
    long = t.note("long.md", "".join("## Heading number %d\n\n[[target-%d]] %s\n\n" % (i, i, "word " * 20) for i in range(size)))
    asks = {"nodes": ["--graph", big], "neighbors": ["--neighbors", "hub", big], "backlinks": ["--backlinks", "hub", big, "--context"],
            "changed": ["--since", 0, big], "links": ["--links", long], "headings": ["--outline", long, "--abstract"]}
    out = {k: t.glance(*a) for k, a in asks.items()}
    cut = {k: r.json() for k, r in out.items()}
    count = {"nodes": size + 1, "changed": size + 1}
    del cut["nodes"]["edges"]
    totals = {k: (v["total"], v["shown"]) if k != "nodes" else (v["total"]["nodes"], v["shown"]["nodes"])
              for k, v in cut.items() if "total" in v}
    t.check("AGT-READS-30", all(len(r.out.encode()) <= 4 * 4000 for r in out.values())
            and totals == {k: (count.get(k, size), len(cut[k][k])) for k in asks} and all(n > 20 for _, n in totals.values()), totals)

    every = {k: t.glance(*a, "--limit", 0).json() for k, a in asks.items()}
    lists = {k: v if isinstance(v, list) else v[k] for k, v in every.items()}
    five = {k: t.glance(*a, "--limit", 5).json() for k, a in asks.items()}
    t.check("AGT-READS-31", all(len(lists[k]) == count.get(k, size) and "total" not in every[k] for k in asks)
            and all(five[k][k] == lists[k][:5] and cut[k][k] == lists[k][:len(cut[k][k])] for k in asks)
            and "total" not in t.glance("--backlinks", "note-001", big).json())

    whole, some = every["nodes"], [t.glance("--graph", big, *a).json() for a in (["--limit", 20], [])]
    pairs = [(e["from"], e["to"]) for e in whole["edges"]]
    inside = lambda g: all(e["from"] in g["nodes"] and e["to"] in g["nodes"] for e in g["edges"])
    t.check("AGT-READS-32", len(pairs) == len(set(pairs)) == some[1].get("total", {}).get("edges") and whole["nodes"][0] == "hub.md"
            and all(e["wiki"] for e in whole["edges"]) and all(map(inside, some)) and len(some[0]["edges"]) == 20
            and all(g.get("shown") == {"nodes": len(g["nodes"]), "edges": len(g["edges"])} for g in some))

    hops = t.glance("--neighbors", "note-001", big, "--depth", 2, "--limit", 0).json()["neighbors"]
    ages = [c["mtime"] for c in lists["changed"]]
    t.check("AGT-READS-33", [n["distance"] for n in hops] == sorted(n["distance"] for n in hops) and hops[0]["note"] == "hub.md"
            and hops[-1]["distance"] == 2 and ages == sorted(ages, reverse=True)
            and [h["title"] for h in cut["headings"]["headings"][:2]] == ["Heading number 0", "Heading number 1"])

    wrong = [[*a, "--limit", *n] for a in asks.values() for n in (["-1"], ["2.5"], ["x"], [])]
    got = [t.glance(*a, code=None) for a in wrong]
    t.check("AGT-READS-34", all(r.code == 2 and not r.out and "--limit needs a whole number" in r.err for r in got))
