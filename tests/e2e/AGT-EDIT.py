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


def outside(text, heading):
    """The document with the body of `## heading` removed."""
    lines = text.split("\n")
    start = lines.index("## " + heading) + 1
    end = start
    while end < len(lines) and not lines[end].startswith("## ") and not lines[end].startswith("---"):
        end += 1
    return lines[:start] + lines[end:]


def run(t):
    f = t.note("a.md", DOC, mode=0o600)
    before = f.read()
    r = t.glance("--edit", f, "append", "Tasks", "- three")
    after = f.read()
    body = [x for x in section_lines(after, "Tasks") if x.strip()]
    t.check("AGT-EDIT-1", r.code == 0 and body[-1] == "- three" and body[:2] == ["- one", "- two"])
    t.check("AGT-EDIT-2", [x for x in outside(after, "Tasks") if x.strip()]
            == [x for x in outside(before, "Tasks") if x.strip()])
    t.check("AGT-EDIT-3", f.mode == 0o600)

    g = t.note("g.md", DOC)
    t.glance("--edit", g, "insert", "Tasks", "- zero")
    ins = [x for x in section_lines(g.read(), "Tasks") if x.strip()]
    t.check("AGT-EDIT-4", ins[0] == "- zero" and ins[1:] == ["- one", "- two"])

    h = t.note("h.md", DOC)
    t.glance("--edit", h, "replace", "Notes", "fresh")
    rep = h.read()
    t.check("AGT-EDIT-5", "## Notes" in rep and "fresh" in rep and "note body" not in rep
            and "setext body" in rep and "- two" in rep)

    k = t.note("k.md", DOC)
    t.glance("--edit", k, "before", "Notes", "## Added")
    lines = k.read().split("\n")
    t.check("AGT-EDIT-6", "## Added" in lines and lines.index("## Added") < lines.index("## Notes")
            and lines.index("## Added") > lines.index("- two"))

    fz = t.note("fz.md", FENCED)
    r = t.glance("--edit", fz, "append", "Fake", "- x")
    t.check("AGT-EDIT-7", r.code == 1 and fz.read() == FENCED)

    r = t.glance("--edit", fz, "append", "Nope", "- x")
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
    r = t.glance("--set-frontmatter", nl, "k", "two\nlines")
    t.check("AGT-EDIT-11", r.code == 1 and nl.read() == "# T\n")
