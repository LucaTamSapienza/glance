"""AGT-READS: bounded read commands that return JSON an agent can parse."""
import os
import random
import re
import subprocess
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
             ["--verbose"], ["--outlin", doc], [doc, "--outline"],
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
    t.check("AGT-READS-21", text == ["# P\n\n![alt](%s)\n\nafter\n" % name for name in ("wide.png", "none.png")], text)

    # A section is the note's own lines: nothing is lost on the way out, or on the way back in.
    front = "---\ntags: [x]\n---\n\nintro [a](u.md)\n\n"
    parts = {"One": "# One\n\nsee [the *plan*](plan.md \"t\") and [[note#h|label]], **bold** `code` &amp; \\*\n",
             "Table": "## Table\n| k | v |\n|---|:-:|\n| [x](y.md) | `z` |\n\n\n",
             "Lists": "## Lists ##\n\n- a\n    - b\n\n      c  \n1) d\n\n",
             "Fence": "## Fence\n\n```sh\n# not a heading\n```\n",
             "Under Line": "Under\nLine\n=====\nx\n\n",
             "Last": "## Last\n\n\u00e8 [r][1]\n\n[1]: http://e.com/a_b"}
    ends = {"One": "Fence", "Under Line": "Last"}          # the last part each one holds, when not itself
    wrong, back, lines = [], [], []
    for eol in ("\n", "\r\n"):
        whole = (front + "".join(parts.values())).replace("\n", eol).encode()
        f = t.dir / ("own%d.md" % len(eol))
        f.write_bytes(whole)
        names = list(parts)
        listed = {h["title"]: h["line"] for h in t.glance("--outline", f).json()}
        for i, name in enumerate(names):
            want = "".join(parts[n] for n in names[i:names.index(ends.get(name, name)) + 1]).replace("\n", eol)
            s = t.glance("--section", "%s#%s" % (f, name)).json()
            wrong += [] if s["text"] == want else [(name, s["text"], want)]
            cut = b"".join(whole.splitlines(True)[s["start_line"] - 1:s["end_line"]])
            lines += [] if cut == want.encode() and listed[name] == s["start_line"] else [(name, s["start_line"], s["end_line"], listed[name])]
            title = 3 if name == "Under Line" else 1
            for text in (want, want.strip(), "".join(want.splitlines(True)[title:]), want.replace("\r", "")):
                r = t.glance("--edit", f, "replace", name, text)
                back += [] if f.read_bytes() == whole and r.json()["section"] == want else [(name, text)]
                f.write_bytes(whole)
        s = t.glance("--section", f).json()
        wrong += [] if s["text"].encode() == whole and s["start_line"] == 1 and s["end_line"] == len(whole.splitlines()) else [s]
    t.check("AGT-READS-50", not wrong, wrong[:2])
    t.check("AGT-READS-51", not back, back[:2])
    t.check("AGT-READS-52", not lines, lines)

    f = t.note("word.md", "# T\n\n\n## A\n\n\nsee [x](y.md) now\n\n- b\n\n\n\n## B\n\nb\n")
    before = f.read()
    t.glance("--edit", f, "replace", "A", t.glance("--section", "%s#A" % f).json()["text"].replace("now", "later"))
    t.check("AGT-READS-53", f.read() == before.replace("now", "later"), f.read())

    held = "# T\n\n> ## ![](p.png)\n> w1\n> ```\n> w2\n> ```\n\n- ## L\n  w3\n\n  ---\n- w4\n\n> ![](q.png)\n> ===\n> w5\nw6\n\nw7\n"
    f = t.note("inner.md", held)
    got = {a: t.glance("--section", "%s#%s" % (f, a)).json() for a in ("p.png", "L", "q.png")}
    t.check("AGT-READS-54", {a: (s["start_line"], s["end_line"]) for a, s in got.items()} == {"p.png": (3, 7), "L": (9, 12), "q.png": (15, 18)}
            and all(s["text"] == "".join(held.splitlines(True)[s["start_line"] - 1:s["end_line"]]) for s in got.values()), got)

    wide = "# T\n\n## Prices\n\n| a | b |\n|---|---|\n" + "| x | y |\n" * 40 + "| %s | z |\n" % ("long " * 30) + "\n## Other\n\nw\n"
    s = t.glance("--section", "%s#Prices" % t.note("prices.md", wide)).json()
    est = lambda text: max(-(-len(text.encode()) // 4), len(text.split()))
    t.check("AGT-READS-55", s["receipt"]["used_tokens"] == est(s["text"]) < s["receipt"]["raw_tokens"] == est(wide), s["receipt"])

    raw = "# A\n\nx\0y \x1b[31m \x7f \u009b1m\n"
    r = t.glance("--section", "%s#A" % t.note("control.md", raw))
    t.check("AGT-READS-56", r.json()["text"] == raw and not any(c in r.out for c in "\0\x1b\x7f\u009b"), r.out)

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

    t.check("AGT-READS-64", "message" not in whole and all("most connected" in g.get("message", "") and "--context" in g["message"]
            and "--neighbors" in g["message"] for g in some))

    hops = t.glance("--neighbors", "note-001", big, "--depth", 2, "--limit", 0).json()["neighbors"]
    ages = [c["mtime"] for c in lists["changed"]]
    t.check("AGT-READS-33", [n["distance"] for n in hops] == sorted(n["distance"] for n in hops) and hops[0]["note"] == "hub.md"
            and hops[-1]["distance"] == 2 and ages == sorted(ages, reverse=True)
            and [h["title"] for h in cut["headings"]["headings"][:2]] == ["Heading number 0", "Heading number 1"])

    wrong = [[*a, "--limit", *n] for a in asks.values() for n in (["-1"], ["2.5"], ["x"], [])]
    got = [t.glance(*a, code=None) for a in wrong]
    t.check("AGT-READS-34", all(r.code == 2 and not r.out and "--limit needs a whole number" in r.err for r in got))

    show = t.note("emb/show.md", "# Show\n\n![[pic.png|300]] ![alt](pic.png) ![x](data:image/png;base64,AAAA)\n\nfirst ![[other]]\n\n"
                  "then ![[part#Head|see]]\n\n\\![[part]]\n\n| a |\n|---|\n| ![[pic.png\\|40]] |\n")
    t.note("emb/part.md", "# Part\n\n## Head\n")
    t.note("emb/other.md", "# Other\n")
    t.note("emb/pic.png.md", "# About the picture\n")
    t.note("emb/pic.png", "x")
    emb = t.dir / "emb"
    links = t.glance("--links", show).json()
    shown = {"wiki": True, "embed": True}
    t.check("AGT-READS-60", links == [{"target": "pic.png", **shown}, {"target": "pic.png", "wiki": False, "embed": True}, {"target": "other", **shown},
                                      {"target": "part#Head", **shown}, {"target": "part", "wiki": True}, {"target": "pic.png", **shown}], links)
    g = t.glance("--graph", emb).json()
    near = t.glance("--neighbors", "other", emb).json()["neighbors"]
    t.check("AGT-READS-61", set(g["nodes"]) == {"show.md", "part.md", "other.md", "pic.png.md"}
            and [(e["to"], e.get("embed", False)) for e in g["edges"]] == [("other.md", True), ("part.md", True)]
            and near == [{"note": "show.md", "distance": 1, "direction": "backlink"}], g)
    back = t.glance("--backlinks", "part", emb, "--context").json()["backlinks"]
    t.check("AGT-READS-62", back == [{"note": "show.md", "context": "then ![[part#Head|see]]"}], back)
    (emb / "pic.png.md").unlink()
    back = t.glance("--backlinks", "pic.png", emb).json()
    t.check("AGT-READS-63", back == {"note": "pic.png", "found": False, "backlinks": [{"note": "show.md"}]}, back)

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
            and set(leads("c/path.md")) == {"a/status.md", "b/status.md", "b/log.md"}, graph)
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

    ignored(t)


def ignored(t):
    """What .gitignore files leave out, against what git leaves out."""
    git = lambda at, *args: subprocess.run(["git", "-C", str(at), *args], check=True, capture_output=True, env=dict(
        t.env(), GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")).stdout.decode()
    listed = lambda at: {n["note"] for n in t.glance("--since", 0, at, "--limit", 0).json()["changed"]}
    write = lambda name, text: t.note("ig/%s" % name, text)
    ig = t.dir / "ig"
    for name in ("open", "private/plan", "drafts/one", "drafts/keep", "docs/open2", "docs/secret/x", "docs/later"):
        write(name + ".md", "# N\n\nwalrus [[open]] [[plan]]\n")
    write(".gitignore", "# ours\nprivate/\n/drafts/*\n!/drafts/keep.md\n/docs/secret/\n")
    write("docs/.gitignore", "later.md\n")
    git(ig, "init", "-q")
    shown = {"open.md", "drafts/keep.md", "docs/open2.md"}
    graph = t.glance("--graph", ig).json()
    near = t.glance("--neighbors", "open", ig).json()["neighbors"]
    back = t.glance("--backlinks", "open", ig).json()["backlinks"]
    found = t.glance("--context", "walrus", ig).out
    t.check("AGT-READS-65", listed(ig) == set(graph["nodes"]) == shown and listed(ig / "docs") == {"open2.md"}
            and {n["note"] for n in near} | {"open.md"} == {n["note"] for n in back} | {"open.md"} == shown
            and all(n in found for n in shown) and not re.search("plan.md|one.md|secret|later", found), [graph, near, back, found])

    # One folder for each set of rules, so that git is asked once.
    pick, many = random.Random(20261224), t.dir / "rules"
    words = ["a", "b", "ab", "private", "x y", "\u00e9", "n[1]", "b.c", "note"]
    globs = ["*", "?", "**", "*.md", "*b*", "a*", "??", "*.[mM]d", "[ab]*", "[!a]*", "[a-c].md", "[]a]*", "[a-", "n[[]1]", "[[:alpha:]]"]
    for i in range(200):
        folders = ["%03d" % i]
        for _ in range(4):
            folders.append("%s/%s" % (pick.choice(folders), pick.choice(words)))
        for folder in folders:
            for word in pick.sample(words, 3):
                t.note("rules/%s/%s.md" % (folder, word), "x\n")
        for folder in {folders[0], pick.choice(folders)}:
            lines = []
            for _ in range(4):
                parts = [pick.choice(globs) if pick.random() < .4 else pick.choice(words) + pick.choice(["", "", ".md", "*"])
                         for _ in range(pick.choice([1, 1, 2, 3]))]
                lines.append(pick.choice(["", "", "", "!", "/", "**/", "!/", "\\"]) + "/".join(parts) + pick.choice(["", "", "/", "/**", " ", "\r"]))
            t.note("rules/%s/.gitignore" % folder, "\n".join(lines) + pick.choice(["", "\n"]))
    git(many, "init", "-q")
    theirs = {f for f in git(many, "ls-files", "-z", "-o", "--exclude-standard").split("\0") if f.endswith(".md")}
    ours, every = listed(many), len(list(many.rglob("*.md")))
    t.check("AGT-READS-66", ours == theirs and every * .3 < len(ours) < every * .95, [every, len(ours), sorted(ours ^ theirs)[:9]])

    # Whoever names a folder wants what is in it, and still not what a rule inside it leaves out.
    write("private/deep/also.md", "# N\n\nwalrus\n")
    write("private/deep/no.md", "# N\n\nwalrus\n")
    write("private/deep/.gitignore", "no.md\n")
    ways = []
    for rule in ("private/", "private/*", "/private/**", "*.md", "*"):
        write(".gitignore", rule + "\n")
        ways.append(listed(ig / "private") == {"plan.md", "deep/also.md"} and listed(ig / "private/deep") == {"also.md"})
    write(".gitignore", "")
    write("private/.gitignore", "*\n")                       # as tools do to hide the folder they make
    ways.append(listed(ig / "private") == {"plan.md", "deep/also.md"} and not any("private" in n for n in listed(ig)))
    t.check("AGT-READS-67", all(ways), ways)

    write(".gitignore", "private/\n")
    none = [t.glance("--context", "zebra", at, *more, code=None).out for at, more in (
        (ig, []), (ig, ["--json"]), (ig, ["--in", "private"]), (ig / "private/deep", []), (t.dir / "v/sub", ["--in", "nowhere"]))]
    t.check("AGT-READS-68", [".gitignore" in n for n in none] == [True, True, True, True, False]
            and ".gitignore" not in t.glance("--context", "walrus", ig).out, none)

    odd = t.dir / "odd"
    for sub in ("pipe", "folder", "link", "slow"):
        t.note("odd/%s/a.md" % sub, "x\n")
    os.mkfifo(odd / "pipe/.gitignore")
    (odd / "folder/.gitignore").mkdir()
    t.note("rule", "*.md\n")
    (odd / "link/.gitignore").symlink_to(t.dir / "rule")
    t.note("odd/slow/%s.md" % ("a" * 200), "x\n")
    t.note("odd/slow/.gitignore", ("*a" * 100 + "b\n" + "**/a*" * 50 + "/b\n") * 200)
    start = time.time()
    t.check("AGT-READS-69", listed(odd) == {"%s/a.md" % s for s in ("pipe", "folder", "link", "slow")} | {"slow/%s.md" % ("a" * 200)}
            and time.time() - start < 3)
