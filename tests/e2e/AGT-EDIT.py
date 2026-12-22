"""AGT-EDIT: surgical section edits through glance --edit and --set-frontmatter."""
import fcntl
import json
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

    with ThreadPoolExecutor(3) as pool:                # they share no file
        list(pool.map(lambda part: part(t), (creation, typed_values, revisions)))


def tree(folder):
    """Every path under a folder, links not followed, with the content of its files."""
    return sorted((str(p), p.read_bytes() if p.is_file() else b"") for p in folder.rglob("*"))


def creation(t):
    """--create: a new note, or a refusal that leaves everything as it was."""
    box = t.dir / "box"
    box.mkdir()
    text = "---\ntags: [a]\n---\n\n# New\n\nbody"
    r = t.glance("--create", box / "a/b/new.md", text, code=None)
    ended = t.glance("--create", box / "ended.md", "# E\n", code=None)
    empty = t.glance("--create", box / "a/empty.MD", "", code=None)
    new, usual = box / "a/b/new.md", t.note("usual.md", "")
    t.check("AGT-EDIT-40", r.code == ended.code == empty.code == 0 and new.read_bytes() == (text + "\n").encode()
            and (box / "ended.md").read_bytes() == b"# E\n" and (box / "a/empty.MD").read_bytes() == b""
            and new.stat().st_mode & 0o777 == usual.mode and new.stat().st_nlink == 1
            and r.json() == {"ok": True, "file": str(new), "bytes": len(text) + 1, "rev": t.glance("--section", new).json()["rev"]}
            and sorted(p.name for p in box.rglob("*")) == ["a", "b", "empty.MD", "ended.md", "new.md"])

    (box / "link.md").symlink_to("ended.md")
    (box / "dangling.md").symlink_to("nothing.md")
    (box / "folder.md").mkdir()
    before = tree(box)
    got = [t.glance("--create", box / n, "other", code=None) for n in ("ended.md", "a/b/new.md", "link.md", "dangling.md", "folder.md")]
    t.check("AGT-EDIT-41", tree(box) == before
            and all(r.code == 1 and r.json() == {"ok": False, "error": "the note already exists"} for r in got))

    names = ["n/x.txt", "n/x", "n/", "n/.md", "n/.x.md", ".n/x.md", "n/x\n.md", "n/../../up.md", "n/../up.md", "x.md/", ""]
    got = [t.glance("--create", "%s/%s" % (box, n) if n else "", "x", code=None) for n in names]
    two = t.glance("--create", box / "n/x.md", "one", "two", code=None)
    t.check("AGT-EDIT-42", tree(box) == before and not (t.dir / "up.md").exists() and two.code == 2
            and all(r.code == 1 and r.json()["error"] for r in got), [n for n, r in zip(names, got) if r.code != 1])

    shut = box / "shut"
    shut.mkdir()
    shut.chmod(0o555)
    before = tree(box)
    got = [t.glance("--create", box / n, "x", code=None) for n in ("m/n/%s.md" % ("a" * 300), "ended.md/x.md", "ended.md/n/x.md")]
    if os.geteuid() != 0:
        got += [t.glance("--create", shut / n, "x", code=None) for n in ("x.md", "n/x.md")]
    t.check("AGT-EDIT-43", tree(box) == before and all(r.code == 1 and "cannot create the note: " in r.json()["error"] for r in got))
    shut.chmod(0o755)

    # Several rounds, because the writers have to meet in the same instant.
    fair = []
    for n in range(4):
        path = box / ("race%d/deep/x.md" % n)
        with ThreadPoolExecutor(12) as pool:
            said = list(pool.map(lambda i: t.glance("--create", path, "writer %d\n" % i * 2000, code=None), range(12)))
        won = [i for i, r in enumerate(said) if r.code == 0]
        fair.append(len(won) == 1 and path.read_text() == "writer %d\n" % won[0] * 2000
                    and [p.name for p in path.parent.iterdir()] == ["x.md"]
                    and all(r.json()["error"] == "the note already exists" for i, r in enumerate(said) if i not in won))
    t.check("AGT-EDIT-44", all(fair), fair)


def typed_values(t):
    """--set-frontmatter --json: a value keeps its type, and stays one value."""
    f = t.note("values.md", "")

    def line(value, *options):
        """What is written for `value` between a key before and a key after it, or None when it is refused."""
        f.path.write_text("---\na: 1\nk:\n  - old\nz: 2\n---\n\n# T\n", encoding="utf-8")
        r, before = t.glance("--set-frontmatter", f, "k", value, *options, code=None), f.read()
        if r.code:
            return None
        top, _, rest = f.read().partition("k: ")
        value, _, rest = rest.partition("\nz: 2\n---\n\n# T\n")
        return value if top == "---\na: 1\n" and not rest else "damaged: " + before

    pairs = {'["a","b c"]': "[a, b c]", "[]": "[]", "5": "5", "-1.50": "-1.50", "true": "true", "[1, false]": "[1, false]",
             '"a: b"': '"a: b"', '"5"': "5"}
    got = {v: line(v, "--json") for v in pairs}
    t.check("AGT-EDIT-45", got == pairs
            and line('["a","b"]') == '"[\\"a\\",\\"b\\"]"' and line("true") == "true", got)

    # Text in a list that would become something else, or that tries to leave its place.
    items = {"5": '"5"', "true": '"true"', "No": '"No"', "null": '"null"', "2026-12-22": '"2026-12-22"', "~": '"~"', "": '""',
             "a, b": '"a, b"', "a?": '"a?"', "a]": '"a]"', "{a": '"{a"', 'a"]': '"a\\"]"', "a\\": '"a\\\\"', "a: b": '"a: b"', "- a": '"- a"',
             "a #b": '"a #b"', "x\u2028evil: 1": '"x\\u2028evil: 1"', "x\u0085---": '"x\\x85---"', "x\x1b": '"x\\x1B"', "perch\u00e9": "perch\u00e9"}
    got = {v: line(json.dumps(["s", v]), "--json") for v in items}
    wrong = [(v, got[v]) for v, w in items.items() if got[v] != "[s, %s]" % w]
    t.check("AGT-EDIT-46", not wrong and line("x\u0085---") == '"x\\x85---"', wrong)

    bad = ['["a\\nevil: 1"]', '"a\\nevil: 1"', '[["a"]]', '{"a":1}', "null", "[null]", "[a, b]", "", '["a"] x']
    t.check("AGT-EDIT-47", all(line(v, "--json") is None for v in bad) and line("x") == "x"
            and "value must be" in t.glance("--set-frontmatter", f, "k", "null", "--json", code=None).json()["error"])


def revisions(t):
    """--if-rev: a write that knows an older version of the note changes nothing."""
    start = "# S\n\n## Plan\n\nold\n\n## Other\n\no\n"
    f = t.note("rev.md", start)
    rev = lambda: t.glance("--section", str(f) + "#Plan").json().get("rev")
    seen = rev()
    first = t.glance("--edit", f, "replace", "Plan", "first", "--if-rev", seen, code=None)
    after = f.read()
    late = [t.glance("--edit", f, "replace", "Plan", "second", "--if-rev", seen, code=None),
            t.glance("--set-frontmatter", f, "k", "v", "--if-rev", seen, code=None)]
    t.check("AGT-EDIT-48", first.code == 0 and after == start.replace("old", "first") and f.read() == after
            and all(r.code == 1 and r.json() == {"ok": False, "error": "the note is not at revision if_rev: read it again"} for r in late))

    chain = [first.json().get("rev") == rev()]
    for cmd in (("--edit", f, "append", "Other", "x"), ("--set-frontmatter", f, "k", '["v"]', "--json"), ("--edit", f, "append", "Other", "y")):
        r = t.glance(*cmd, "--if-rev", rev(), code=None)
        chain.append(r.code == 0 and r.json().get("rev") == rev())
    now = rev() or "none"
    f.path.write_bytes(f.path.read_bytes().replace(b"# S", b"# Z"))        # another section
    t.check("AGT-EDIT-49", all(chain) and now != "none" and rev() != now, chain)

    race = t.note("race.md", start + "\ntext\n" * 3000)
    seen = t.glance("--section", race).json().get("rev")
    with ThreadPoolExecutor(12) as pool:
        said = list(pool.map(lambda i: t.glance("--edit", race, "append", "Plan", "- item%d." % i, "--if-rev", seen, code=None).code, range(12)))
    once = sorted(said) == [0] + [1] * 11 and race.read().count("- item") == 1
    # The note changes while an edit that knew it waits for the lock.
    with open(race.path, "r+b") as held, ThreadPoolExecutor(1) as pool:
        seen = t.glance("--section", race).json().get("rev")
        fcntl.flock(held, fcntl.LOCK_EX)
        waiting = pool.submit(t.glance, "--edit", race, "append", "Plan", "- late", "--if-rev", seen, code=None)
        time.sleep(0.5)
        blocked = not waiting.done()
        held.write(b"# Z")
        held.flush()
        fcntl.flock(held, fcntl.LOCK_UN)
        late = waiting.result()
    t.check("AGT-EDIT-50", once and blocked and late.code == 1 and "- late" not in race.read() and race.read().startswith("# Z"))

    before = f.read()
    edit, front = ("--edit", f, "append", "Other", "z"), ("--set-frontmatter", f, "k", "z")
    got = [t.glance(*cmd, *more, code=None).code for cmd in (edit, front) for more in
           (["--if-rv", now], ["--if-rev"], [now], ["--if-rev", ""], ["--if-rev", now[:-1]], ["--if-rev", now + "0"])]
    t.check("AGT-EDIT-51", got == [2, 2, 2, 1, 1, 1] * 2 and f.read() == before, got)
