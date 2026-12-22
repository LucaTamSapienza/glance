"""AGT-EDIT: surgical section edits through glance --edit and --set-frontmatter."""
import time
import os
from concurrent.futures import ThreadPoolExecutor

DOC = ("# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n## Notes\n\nnote body\n\n"
       "Setext Sec\n==========\n\nsetext body\n")
FENCED = "# Title\n\n## Real\n\ntext\n\n```\n## Fake\n```\n\n## After\n\nlast\n"


def section_lines(text, heading):
    """Body lines of `## heading` up to the next heading line (ATX or setext)."""
    lines = text.split("\n")
    start = lines.index("## " + heading) + 1
    end = start
    while end < len(lines) and not lines[end].startswith("## ") and not lines[end].startswith("==="):
        end += 1
    return lines[start:end]


def run(t):
    f = t.note("a.md", DOC, mode=0o600)
    r = t.glance("--edit", f, "append", "Tasks", "- three")
    after = f.read()
    body = [x for x in section_lines(after, "Tasks") if x.strip()]
    t.check("AGT-EDIT-1", r.code == 0 and body[-1] == "- three" and body[:2] == ["- one", "- two"])
    t.check("AGT-EDIT-2", after == "# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n- three\n\n## Notes\n\n"
            "note body\n\nSetext Sec\n==========\n\nsetext body\n")
    t.check("AGT-EDIT-3", f.mode == 0o600)

    g = t.note("g.md", DOC)
    t.glance("--edit", g, "insert", "Tasks", "- zero")
    ins = [x for x in section_lines(g.read(), "Tasks") if x.strip()]
    t.check("AGT-EDIT-4", ins[0] == "- zero" and ins[1:] == ["- one", "- two"])

    h = t.note("h.md", DOC)
    t.glance("--edit", h, "replace", "Notes", "fresh")
    rep = h.read()
    t.check("AGT-EDIT-5", rep == "# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n## Notes\n\nfresh\n\n"
            "Setext Sec\n==========\n\nsetext body\n")

    k = t.note("k.md", DOC)
    t.glance("--edit", k, "before", "Notes", "## Added")
    lines = k.read().split("\n")
    t.check("AGT-EDIT-6", "## Added" in lines and lines.index("## Added") < lines.index("## Notes")
            and lines.index("## Added") > lines.index("- two"))

    fz = t.note("fz.md", FENCED)
    r = t.glance("--edit", fz, "append", "Fake", "- x", code=None)
    t.check("AGT-EDIT-7", r.code == 1 and fz.read() == FENCED)

    r = t.glance("--edit", fz, "append", "Nope", "- x", code=None)
    t.check("AGT-EDIT-8", r.code == 1 and r.json() == {"ok": False, "error": "heading not found"}
            and fz.read() == FENCED)

    s = t.note("s.md", DOC)
    t.glance("--edit", s, "append", "Notes", "- appended")
    sx = s.read()
    t.check("AGT-EDIT-9", sx.index("- appended") < sx.index("Setext Sec"))

    fm = t.note("fm.md", "# No frontmatter\n\nbody\n")
    t.glance("--set-frontmatter", fm, "status", "draft")
    t.glance("--set-frontmatter", fm, "status", "final")
    t.glance("--set-frontmatter", fm, "title", "a: b")
    text = fm.read()
    t.check("AGT-EDIT-10", text.startswith("---\n") and text.count("status:") == 1
            and "status: final" in text and 'title: "a: b"' in text and text.endswith("# No frontmatter\n\nbody\n"))

    nl = t.note("nl.md", "# T\n")
    r = t.glance("--set-frontmatter", nl, "k", "two\nlines", code=None)
    t.check("AGT-EDIT-11", r.code == 1 and nl.read() == "# T\n")

    twice = "# T\n\n## Tasks\n\n- a\n\n## Notes\n\nn\n\n## Tasks\n\n- b\n"
    dup = t.note("dup.md", twice)
    ok = True
    for op in ("append", "insert", "replace", "before"):
        r = t.glance("--edit", dup, op, "Tasks", "- x", code=None)
        ok = ok and r.code == 1 and dup.read() == twice and r.json() == {
            "ok": False, "error": "heading is ambiguous", "matches": 2, "lines": [3, 11], "candidates": ["Tasks @3", "Tasks @11"]}
    # Two headings the reader sees, each hidden from a naive scan of the source.
    hidden = {"crlf": "## Tasks\r\n\r\nX\r\n\r\n```text\r\nfoo\r\n```\r\n\r\n## Tasks\r\n\r\nY\r\n",
              "link": "## Tasks\n\nX\n\n## [Tasks](https://example.com)\n\nY\n",
              "underlined": "## Tasks\n\nX\n\nTasks\n=====\n\nY\n",
              "quote": "## Tasks\n\nX\n\n> ## Tasks\n"}
    for name, text in hidden.items():
        path = t.dir / (name + ".md")
        path.write_bytes(text.encode())
        r = t.glance("--edit", path, "replace", "Tasks", "Z", code=None)
        ok = ok and r.code == 1 and r.json().get("matches") == 2 and path.read_bytes() == text.encode()
    r = t.glance("--edit", dup, "append", "Notes", "more")
    t.check("AGT-EDIT-12", ok and r.code == 0 and "n\n\nmore\n" in dup.read())

    # A heading nobody sees does not make the visible one ambiguous.
    cm = t.note("cm.md", "## Tasks\n\nX\n\n## Other\n\n<!--\n## Tasks\n-->\n")
    r = t.glance("--edit", cm, "append", "Tasks", "Y")
    under = t.note("under.md", "## Tasks\n\nX\n\n## Other\n\n<!--\nTasks\n=====\n-->\n")
    r2 = t.glance("--edit", under, "replace", "Tasks", "Z", code=None)
    lone_text = "## Other\n\n<!--\nTasks\n=====\n-->\n\nKeep this visible.\n"
    lone = t.note("lone.md", lone_text)
    r3 = t.glance("--edit", lone, "replace", "Tasks", "Z", code=None)
    t.check("AGT-EDIT-14", r2.code == 0 and under.read().startswith("## Tasks\n\nZ\n\n## Other\n\n<!--")
            and r3.code == 1 and lone.read() == lone_text and r.code == 0 and cm.read() == "## Tasks\n\nX\n\nY\n\n## Other\n\n<!--\n## Tasks\n-->\n")

    # Titles that start with something other than plain text still name their own section.
    for i, title in enumerate(("&amp;", "&#65; x", "`code`", "**bold**", "[a](b.md)", "\\# esc", "<b>tag</b> y", "![i](a.png) pic")):
        text = "## Parent\n\n### %s\n\nold\n\n### Sibling\n\nkeep sibling\n\n## End\n\nend\n" % title
        sib = t.note("sib%d.md" % i, text)
        shown = t.glance("--outline", sib).json()[1]["title"]
        for anchor in (shown, title):
            sib.path.write_text(text)
            r = t.glance("--edit", sib, "replace", anchor, "new", code=None)
            ok = ok and r.code == 0 and sib.read() == text.replace("\nold\n", "\nnew\n")
    t.check("AGT-EDIT-15", ok)

    top = "---\n# Tasks\nTasks: 1\n---\n\n"
    fronted = t.note("fronted.md", top + "# T\n\n## Tasks\n\nold\n\n## End\n\nend\n")
    r = t.glance("--edit", fronted, "replace", "Tasks", "new", code=None)
    r2 = t.glance("--edit", fronted, "append", "Tasks: 1", "x", code=None)
    t.check("AGT-EDIT-16", r.code == 0 and r2.code == 1
            and fronted.read() == top + "# T\n\n## Tasks\n\nnew\n\n## End\n\nend\n"
            and [h["title"] for h in t.glance("--outline", fronted).json()] == ["T", "Tasks", "End"])

    op = t.note("op.md", DOC)
    r = t.glance("--edit", op, "frobnicate", "Notes", "- x", code=None)
    t.check("AGT-EDIT-13", r.code == 2 and "OP must be" in r.err and op.read() == DOC)

    raw = t.dir / "raw.md"

    def after(before, *cmd):
        """The bytes of a file holding `before` once the command has run, and its result."""
        raw.write_bytes(before)
        r = t.glance(cmd[0], raw, *cmd[1:], code=None)
        return raw.read_bytes(), r

    nul = b"# A\n\nx\0y\n\n## B\n\nkeep\n\n## C\n\nc\n"
    t.check("AGT-EDIT-17", after(nul, "--edit", "append", "B", "new")[0] == nul.replace(b"keep\n", b"keep\n\nnew\n")
            and after(nul, "--set-frontmatter", "k", "v")[0] == b"---\nk: v\n---\n\n" + nul)

    # Each of these belongs to section A whole, whatever a line of it looks like alone.
    inside = ["| a | b |\n|---|---|\n| 1 | 2 |\n---", "> quote\n---", "- item\n  goes on\n---", "<div>\n## Not\n</div>",
              "- ```\n  ## Not\n  ```", "```x``` inline", "text\n---\nmore", "1\n=\n1"]
    # And these start the next one: replacing A must leave them alone.
    follows = ["## B\n\nb\n", "B\n===\n\nb\n", "two\nlines\n=====\n\nb\n", "##B\n\nb\n"]
    wrong = [(i, f) for i in inside for f in follows
             if after(("## A\n\n%s\n\n%s" % (i, f)).encode(), "--edit", "replace", "A", "new")[0] != ("## A\n\nnew\n\n" + f).encode()
             or after(("## A\n\n%s\n\n%s" % (i, f)).encode(), "--edit", "append", "A", "new")[0]
             != ("## A\n\n%s\n\nnew\n\n%s" % (i, f)).encode()]
    t.check("AGT-EDIT-18", not wrong, wrong[:2])

    langs = "## C\n\nc\n\n## C++\n\ncpp\n\n## \u7b2c1\u7ae0\n\nchapter\n".encode()
    exact, _ = after(langs, "--edit", "replace", "C++", "new")
    others = [after(langs, "--edit", "replace", a, "new") for a in ("C#", "\u7b2c1\u7bc0", "1")]
    t.check("AGT-EDIT-19", exact == langs.replace(b"cpp", b"new")
            and all(b == langs and r.code == 1 and r.json()["error"] == "heading not found" for b, r in others)
            and after(langs, "--edit", "replace", "## C++", "new")[0] == exact)

    real = t.note("real/note.md", "# A\n\nx\n")
    link = t.dir / "via.md"
    (t.dir / "hop.md").symlink_to("real/note.md")
    link.symlink_to(t.dir / "hop.md")                  # a chain: each link stays one
    t.glance("--edit", link, "append", "A", "one")
    t.glance("--set-frontmatter", link, "k", "v")
    t.check("AGT-EDIT-20", link.is_symlink() and (t.dir / "hop.md").is_symlink() and real.read() == "---\nk: v\n---\n\n# A\n\nx\n\none\n\n")

    # Long enough that the writers overlap.
    log = t.note("log.md", "# Log\n\n## Items\n\n- start\n\n" + "## Other\n\ntext\n\n" * 3000)
    with ThreadPoolExecutor(12) as pool:
        said = list(pool.map(lambda i: t.glance("--edit", log, "append", "Items", "- item%d." % i).json()["ok"], range(12)))
    t.check("AGT-EDIT-21", all(said) and all("- item%d." % i in log.read() for i in range(12)))

    locked = t.note("locked.md", "# A\n\nx\n", mode=0o444)
    r = t.glance("--edit", locked, "append", "A", "new", code=None)
    r2 = t.glance("--set-frontmatter", locked, "k", "v", code=None)
    t.check("AGT-EDIT-22", os.geteuid() == 0 or (locked.read() == "# A\n\nx\n" and r.code == r2.code == 1
            and r.json() == r2.json() == {"ok": False, "error": "file is read-only"}))

    crlf = b"## A\r\n\r\nx\r\n\r\n## B\r\n"
    fm = b"---\r\ntitle: x\r\n---\r\n\r\nb\r\n"
    t.check("AGT-EDIT-23", after(crlf, "--edit", "append", "A", "one\ntwo")[0] == b"## A\r\n\r\nx\r\n\r\none\r\ntwo\r\n\r\n## B\r\n"
            and after(fm, "--set-frontmatter", "title", "y")[0] == fm.replace(b": x", b": y"))

    block = "---\ntags:\n%s\ntitle: x\n---\n\nbody\n"
    values = ["  - a\n  - b", "- a\n- b", "  one\n\n  two", "  [a,\n  b\n]"]
    t.check("AGT-EDIT-24", all(after((block % v).encode(), "--set-frontmatter", "tags", "z")[0]
                               == b"---\ntags: z\ntitle: x\n---\n\nbody\n" for v in values))

    rules = b"---\n\nIntro text\n\n---\n\n# T\n"
    bom = b"\xef\xbb\xbf---\ntitle: x\n---\n\n# T\n"
    t.check("AGT-EDIT-25", after(rules, "--set-frontmatter", "k", "v")[0] == b"---\nk: v\n---\n\n" + rules
            and after(bom, "--set-frontmatter", "k", "v")[0] == bom.replace(b"x\n", b"x\nk: v\n"))

    bad = [after(b"# T\n", "--set-frontmatter", k, "v") for k in ("", "# k", "- k", "a: b")]
    t.check("AGT-EDIT-26", all(b == b"# T\n" and r.code == 1 and "key" in r.json()["error"] for b, r in bad)
            and "single line" in after(b"# T\n", "--set-frontmatter", "k", "a\nb")[1].json()["error"])

    long = t.note("a" * 252 + ".md", "# N\n")
    r = t.glance("--edit", long, "append", "N", "more", code=None)
    t.check("AGT-EDIT-27", r.code == 0 and "more" in long.read())

    marked = "\ufeff# T\n\nbody\n\n## B\n\nb\n".encode()
    t.check("AGT-EDIT-28", after(marked, "--edit", "replace", "T", "new")[0] == "\ufeff# T\n\nnew\n\n".encode()
            and after(marked, "--edit", "before", "T", "new")[0] == "\ufeffnew\n\n".encode() + marked[3:])

    held = b"## A\n\nw1\n\n> ## Quoted\n> w2\n\n- ## Listed\n\n  w3\n\nw4\n\n## B\n\nb\n"
    shown = t.glance("--section", str(t.note("held.md", held.decode())) + "#A").json()["text"]
    refused = [after(held, "--edit", "replace", a, "new") for a in ("Quoted", "Listed")]
    t.check("AGT-EDIT-29", all(w in shown for w in ("w1", "Quoted", "w2", "Listed", "w3", "w4"))
            and after(held, "--edit", "replace", "A", "new")[0] == b"## A\n\nnew\n\n## B\n\nb\n"
            and all(b == held and r.code == 1 and "quote or a list" in r.json()["error"] for b, r in refused))

    picture = b"# T\n\n## ![](p.png)\n\nx\n\n## B\n"
    t.check("AGT-EDIT-30", after(picture, "--edit", "append", "p.png", "new")[0]
            == b"# T\n\n## ![](p.png)\n\nx\n\nnew\n\n## B\n")

    kept, named = [], []
    for title, anchor in (("![](p.png)", "p.png"), ("[\nLabel](u)", "Label"), ("![](p.png)\nTitle", "p.png Title"),
                          ("[Foo](\nhttps://e.com)", "Foo"), ("Title\n![](p.png)", "Title p.png"),
                          ("[Link](u)", "[Link](u)"), ("```\ncode\n```\n![](p.png)", "p.png"),
                          ("***\n![](p.png)", "p.png"), ("> ```\n> code\n> ```\n![](p.png)", "p.png")):
        head, last = "%s\n===\n\n" % title, "# After\n\nlast\n"
        note = "# Parent\n\nold\n\n" + head + "keep\n\n" + last
        lead = title[:title.index("![")] if "```" in title or "***" in title else ""     # not of the title
        got, _ = after(note.encode(), "--edit", "replace", "Parent", "new")
        kept.append(got == ("# Parent\n\nnew\n\n" + head[len(lead):] + "keep\n\n" + last).encode())
        got, _ = after(note.encode(), "--edit", "replace", anchor, "new")
        named.append(got == ("# Parent\n\nold\n\n" + head + "new\n\n" + last).encode())
    t.check("AGT-EDIT-31", all(kept), kept)
    t.check("AGT-EDIT-32", all(named), named)

    slash = t.note("slash.md", "# A\n\nx\n")
    os.mkfifo(t.dir / "pipe.md")
    late, paths = time.time() + 5, ("%s/" % slash, t.dir / "pipe.md", "%s/" % (t.dir / "pipe.md"))
    got = [t.glance(*a, code=None) for p in paths for a in (("--edit", p, "append", "A", "y"), ("--set-frontmatter", p, "k", "v"))]
    t.check("AGT-EDIT-33", time.time() < late and slash.read() == "# A\n\nx\n"
            and all(r.code == 1 and r.json()["error"] == "cannot read file" for r in got))

    # One of several headings with the same text is named by its path, or by its line when the path is shared too.
    log = b"# Log\n\n## 1.2\n\n### Added\n\nold\n\n## 1.1\n\n### Added\n\nold\n\n## Twin\n\nold\n\n## Twin\n\nold\n"
    parts = log.split(b"old")
    want = {"1.2 > Added": 0, "Log > 1.1 > Added": 1, "Twin @15": 2, "Log > Twin @19": 3}
    got = {a: after(log, "--edit", "replace", a, "new")[0] for a in want}
    t.check("AGT-EDIT-60", all(got[a].rstrip() == (b"old".join(parts[:i + 1]) + b"new" + b"old".join(parts[i + 1:])).rstrip()
                               for a, i in want.items()), got)
    refused = [after(log, "--edit", "replace", a, "new") for a in ("Added", "Log > Twin", "Twin @16", "1.3 > Added", "Twin @", "Twin @99999999999999999999")]
    t.check("AGT-EDIT-61", all(b == log and r.code == 1 for b, r in refused) and [len(r.json().get("candidates", [])) for _, r in refused] == [2, 2, 0, 0, 0, 0])
    signs = b"## A > B\n\nold\n\n## A\n\n### B\n\nold\n"
    t.check("AGT-EDIT-62", after(signs, "--edit", "replace", "A > B", "new")[0] == signs.replace(b"old", b"new", 1))
