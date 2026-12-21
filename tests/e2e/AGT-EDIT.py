"""AGT-EDIT: surgical section edits through glance --edit and --set-frontmatter."""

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
    r = t.glance("--edit", dup, "append", "Notes", "more")
    t.check("AGT-EDIT-12", ok and r.code == 0 and "n\n\nmore\n" in dup.read())

    op = t.note("op.md", DOC)
    r = t.glance("--edit", op, "frobnicate", "Notes", "- x", code=None)
    t.check("AGT-EDIT-13", r.code != 0 and op.read() == DOC)
