"""AGT-EDIT: surgical section edits through glance --edit and --set-frontmatter."""
import os

DOC = ("# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n## Notes\n\nnote body\n\n"
       "Setext Sec\n----------\n\nsetext body\n")
FENCED = "# Title\n\n## Real\n\ntext\n\n```\n## Fake\n```\n\n## After\n\nlast\n"


def section_lines(text, heading):
    """Body lines of `## heading` up to the next heading line (ATX or setext)."""
    lines = text.split("\n")
    start = lines.index("## " + heading) + 1
    end = start
    while end < len(lines) and not lines[end].startswith("## ") and not lines[end].startswith("---"):
        end += 1
    return lines[start:end]


def run(t):
    f = t.note("a.md", DOC, mode=0o600)
    r = t.glance("--edit", f, "append", "Tasks", "- three")
    after = f.read()
    body = [x for x in section_lines(after, "Tasks") if x.strip()]
    t.check("AGT-EDIT-1", r.code == 0 and body[-1] == "- three" and body[:2] == ["- one", "- two"])
    t.check("AGT-EDIT-2", after == "# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n- three\n\n## Notes\n\n"
            "note body\n\nSetext Sec\n----------\n\nsetext body\n")
    t.check("AGT-EDIT-3", f.mode == 0o600)

    g = t.note("g.md", DOC)
    t.glance("--edit", g, "insert", "Tasks", "- zero")
    ins = [x for x in section_lines(g.read(), "Tasks") if x.strip()]
    t.check("AGT-EDIT-4", ins[0] == "- zero" and ins[1:] == ["- one", "- two"])

    h = t.note("h.md", DOC)
    t.glance("--edit", h, "replace", "Notes", "fresh")
    rep = h.read()
    t.check("AGT-EDIT-5", rep == "# Title\n\nintro\n\n## Tasks\n\n- one\n- two\n\n## Notes\n\nfresh\n\n"
            "Setext Sec\n----------\n\nsetext body\n")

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
            "ok": False, "error": "heading is ambiguous", "matches": 2, "lines": [3, 11]}
    # Two headings the reader sees, each hidden from a naive scan of the source.
    hidden = {"crlf": "## Tasks\r\n\r\nX\r\n\r\n```text\r\nfoo\r\n```\r\n\r\n## Tasks\r\n\r\nY\r\n",
              "link": "## Tasks\n\nX\n\n## [Tasks](https://example.com)\n\nY\n",
              "dash": "## Tasks\n\nX\n\nTasks\n-----\n\nY\n",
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
    under = t.note("under.md", "## Tasks\n\nX\n\n## Other\n\n<!--\nTasks\n-----\n-->\n")
    r2 = t.glance("--edit", under, "replace", "Tasks", "Z", code=None)
    lone_text = "## Other\n\n<!--\nTasks\n-----\n-->\n\nKeep this visible.\n"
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

    # Saving: which file changes, and what it keeps.
    real = t.note("real/linked.md", "# N\n\ntext\n")
    for name, to in (("one.md", "real/linked.md"), ("two.md", str(t.dir / "one.md"))):
        (t.dir / name).symlink_to(to)
    r = t.glance("--edit", t.dir / "two.md", "append", "N", "more")
    t.check("AGT-EDIT-40", r.json()["ok"] and "more" in real.read()
            and (t.dir / "one.md").is_symlink() and (t.dir / "two.md").is_symlink())
    locked = t.note("locked/n.md", "# N\n", mode=0o444)
    r = t.glance("--edit", locked, "append", "N", "more", code=None)
    t.check("AGT-EDIT-41", r.code == 1 and r.json()["ok"] is False and locked.read() == "# N\n"
            and locked.mode == 0o444 and os.listdir(t.dir / "locked") == ["n.md"])
    long = t.note("a" * 252 + ".md", "# N\n")
    r = t.glance("--edit", long, "append", "N", "more", code=None)
    t.check("AGT-EDIT-42", r.code == 0 and "more" in long.read())
