"""RND-BLOCKS: how glance-render draws prose, lists, quotes and rules."""
import re

from e2e import columns, plain, spans, style_of

DOC = """# Title

Some **bold** and *ital* and `code` and ~~gone~~ [link](http://x.io).

> quote here

- one
- two
  1. nested

1. first
2. second

---

A paragraph long enough that it has to wrap when the terminal is only forty columns wide, so a reader sees several lines.
"""


def run(t):
    f = t.note("a.md", DOC)
    out = t.render("-w", 40, f).out
    lines = plain(out).split("\n")
    t.check("RND-BLOCKS-1", "Title" in lines[0] and "# " not in lines[0]
            and style_of(out, "Title") is not None and "1" in style_of(out, "Title").split(";"))

    t.check("RND-BLOCKS-2", "1" in style_of(out, "bold").split(";") and "3" in style_of(out, "ital").split(";")
            and "9" in style_of(out, "gone").split(";")
            and "**" not in plain(out) and "~~" not in plain(out))

    link = [l for l in lines if "link" in l][0]
    t.check("RND-BLOCKS-3", "x.io" not in plain(out) and "link." in link
            and "4" in style_of(out, "link").split(";"))

    t.check("RND-BLOCKS-4", any(l.strip() == "• one" for l in lines) and any(l.strip() == "1. first" for l in lines)
            and any(l.strip() == "│ quote here" for l in lines))
    nest = [l for l in lines if "nested" in l][0]
    t.check("RND-BLOCKS-5", len(nest) - len(nest.lstrip()) > len([l for l in lines if "• two" in l][0])
            - len([l for l in lines if "• two" in l][0].lstrip()))

    t.check("RND-BLOCKS-6", any(set(l) == {"─"} and len(l) == 40 for l in lines))
    para = [l for l in lines if "paragraph" in l or "wrap" in l or "several" in l]
    t.check("RND-BLOCKS-7", len(para) >= 2 and all(len(l) <= 40 for l in lines))

    loose = t.render("-w", 40, stdin="a **bold **x and\n\nStray\n---\n").out
    ll = plain(loose).split("\n")
    t.check("RND-BLOCKS-8", ll[0] == "a boldx and" and "1" in style_of(loose, "bold").split(";")
            and "Stray" in ll and any(set(l) == {"─"} for l in ll) and style_of(loose, "Stray") == "0")

    piped = t.render("-w", 40, stdin=DOC).out
    t.check("RND-BLOCKS-9", piped == out and t.glance(stdin=DOC).out == t.render(stdin=DOC).out)

    dark = t.render("-w", 40, f).out
    light = t.render("-w", 40, "-l", f).out
    nord = t.render("-w", 40, "--theme", "nord", f).out
    t.check("RND-BLOCKS-10", plain(light) == plain(dark) == plain(nord) and len({dark, light, nord}) == 3)

    long = "summary: " + " ".join("word%d" % i for i in range(20)) + " " + "x" * 50
    fields = ["title: **Not bold**", "# a comment", "tags:", "  - memory", long]
    front = t.render("-w", 40, stdin="---\n" + "\n".join(fields) + "\n---\n# T\n\ntext\n").out
    fl = plain(front).split("\n")
    wrapped = fl[4:fl.index("", 4)]
    t.check("RND-BLOCKS-13", fl[:4] == fields[:4] and "".join(wrapped) == long and all(len(l) <= 40 for l in wrapped)
            and not any(l.startswith("---") for l in fl) and "2" in style_of(front, fields[0]).split(";")
            and [l.strip() for l in fl[fl.index("", 4):] if l.strip()] == ["T", "text"]
            and plain(t.render("-w", 40, stdin="---\r\ntitle: x\r\n---\r\ntext\r\n").out).split("\n")[0] == "title: x")

    rule = [plain(t.render("-w", 40, stdin=s).out).split("\n")[0] for s in (
        "---\n\nNote: text\n\n---\n", "---\nplain words\n---\n", "---\ntitle: x\n\nnever closed\n")]
    t.check("RND-BLOCKS-14", all(set(l) == {"─"} for l in rule))

    pairs = {"**`-`** (or x) and **`b`** end": "- (or x) and b end", "**a *b* c** and **d** end": "a b c and d end",
             "***a** b* and **c** end": "a b and c end", "**a *b*** and **c** end": "a b and c end",
             "x \\** and **c** end": "x ** and c end", "** loose `x` ** and **c** end": "loose x and c end",
             "__`a`__ and __b__ end": "a and b end"}
    t.check("RND-BLOCKS-11", all(plain(t.render("-w", 60, stdin=s + "\n").out).split("\n")[0] == want
                                 for s, want in pairs.items()))

    raw = t.dir / "raw.md"
    raw.write_bytes(b"\xef\xbb\xbf# Top\n\nred \x1b[31m \x1b]0;x\x07 \xc2\x9b2J caff\xe8 end\n\n```\nq\0r\n```\n\n"
                    b"| a\x1b[2J |\n|---|\n| b\0c |\n\nlast\n")
    drawn = plain(t.render("-w", 60, raw).out)
    t.check("RND-BLOCKS-15", drawn.split("\n")[0].strip() == "Top"
            and all(w in drawn for w in ("red \u241b[31m", "caff\ufffd end", "q\ufffdr", "a\u241b[2J", "b\ufffdc", "last"))
            and not any(ord(c) < 32 and c != "\n" or 0x7f <= ord(c) < 0xa0 for c in drawn))

    under = {"> beta": "│ beta", "# beta": "beta", "```\n  beta\n  ```": "beta", "- beta": "• beta", "***": "─" * 40}
    seen = {k: [l.strip() for l in plain(t.render("-w", 40, stdin="- alpha\n  %s\n- gamma\n" % k).out).split("\n") if l.strip()]
            for k in under}
    bare = [l.strip() for l in plain(t.render("-w", 40, stdin="1. one\n2.\n3. ```\n   code\n   ```\n4. four\n").out).split("\n")]
    t.check("RND-BLOCKS-16", all(seen[k] == ["• alpha", want, "• gamma"] for k, want in under.items())
            and [l for l in bare if l] == ["1. one", "2.", "3.", "code", "4. four"], (seen, bare))

    tags = t.render("-w", 60, stdin="run <name> now a<br>b\n\n<div>\nkept words\n</div>\n\n| <id> |\n|---|\n| x |\n\nend\n").out
    tl = [l.strip(" │") for l in plain(tags).split("\n") if l.strip()]
    t.check("RND-BLOCKS-17", tl[:4] == ["run <name> now a<br>b", "<div>", "kept words", "</div>"] and "<id>" in tl
            and tl[-1] == "end" and "2" in style_of(tags, "<name>").split(";"), tl)

    refs = plain(t.render("-w", 60, stdin="R&amp;D &lt;b&gt; &egrave; &#8212; &#x41; &nope; end\n\n| a &gt; b |\n|---|\n| c |\n\n![x &amp; y](no.png)\n").out)
    t.check("RND-BLOCKS-18", refs.split("\n")[0] == "R&D <b> è — A &nope; end" and "│ a > b │" in refs and "▦ x & y" in refs, refs[:200])

    japanese = "日本語の段落はとても長いので折り返す必要があります。"
    hard = ("see https://x.io/%s/END now\n\n%s\n\nrun `make check with a long list of names` ok\n\n# %s abc\n\n%s\n"
            % ("a" * 70, japanese * 2, "t" * 35, "".join("%s- n%d\n" % ("  " * i, i) for i in range(12))))
    letters = "".join(re.sub(r"[`#-]", "", hard).split())
    tight = {}
    for w in (3, 8, 17, 39, 40, 41):
        wrapped = plain(t.render("-w", w, stdin=hard).out).split("\n")
        tight[w] = (max(map(columns, wrapped)), "".join("".join(wrapped).split()).replace("•", "") == letters)
    t.check("RND-BLOCKS-19", all(widest <= w and whole for w, (widest, whole) in tight.items()), tight)

    crlf = "# T\n\ntext ** b ** x\n---\n\n- a\n\n  b\n"
    t.check("RND-BLOCKS-20", plain(t.render("-w", 60, stdin="price** and cost** are\n").out).split("\n")[0] == "price** and cost** are"
            and t.render("-w", 40, t.note("crlf.md", crlf.replace("\n", "\r\n"))).out == t.render("-w", 40, stdin=crlf).out)

    plainly = t.render("-w", 40, stdin="first  \nsecond\n\n3. three\n4. four\n\nsee [[note|label]] and __ loose __ end\n").out
    t.check("RND-BLOCKS-21", plain(plainly).split("\n")[:8] == ["first", "second", "", "  3. three", "  4. four", "", "see label and loose end", ""]
            and "4" in style_of(plainly, "label").split(";") and "1" in style_of(plainly, "loose").split(";"), plain(plainly))

    field = "---\ntitle: " + "\u65e5\u672c\u8a9e" * 12 + "\n---\n"
    rows = plain(t.render("-w", 30, stdin=field).out).split("\n")
    t.check("RND-BLOCKS-22", max(map(columns, rows)) <= 30 and "".join(rows).count("\u65e5\u672c\u8a9e") == 12, rows)

    titled = t.note("titled.md", "Title\n===\n\ntext\n---\nmore\n\n1\n==\n2\n")
    page = t.render("--html", titled).out
    drawn = t.render("-w", 40, titled).out
    t.check("RND-BLOCKS-23", [(h["level"], h["title"]) for h in t.glance("--outline", titled).json()] == [(1, "Title")]
            and "<h1>Title</h1>" in page and "<p>text</p>\n<hr>\n<p>more</p>" in page and "<h2" not in page
            and "===" not in drawn and "==" in drawn and "\u2500" * 40 in drawn
            and any("1" in p.split(";") and s.strip() == "Title" for p, s in spans(drawn)))

    quoted = t.note("quoted.md", "# Outer\n\n> Dashed\n> ---\n> text\n\n> Short\n> ==\n> text\n\n- > Listed\n  > -\n\n> Real\n> ===\n> text\n")
    page = t.render("--html", quoted).out
    t.check("RND-BLOCKS-24", [h["title"] for h in t.glance("--outline", quoted).json()] == ["Outer", "Real"]
            and "<p>Dashed</p>\n<hr>" in page and "==\ntext" in page and "<h2" not in page, page[-600:])
