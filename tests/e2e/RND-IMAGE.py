"""RND-IMAGE: images in glance-render reserve rows by aspect ratio."""
from e2e import plain, png


def reserved(output, alt):
    """Rows reserved after the `▦ alt` label: the blank lines up to the next text."""
    lines = plain(output).split("\n")
    n = 0
    for line in lines[lines.index("▦ " + alt) + 1:]:
        if line.strip():
            break
        n += 1
    return n


def run(t):
    for name, size in {"wide": (400, 100), "half": (200, 100), "same": (100, 50), "sq": (100, 100)}.items():
        (t.dir / (name + ".png")).write_bytes(png(*size))
    doc = "".join("![%s](%s.png)\n\ntext after %s\n\n" % (n, n, n) for n in ("wide", "half", "same", "sq"))
    f = t.note("i.md", doc + "![gone](nope.png)\n\nend\n")
    out = t.render("-w", 60, f).out
    lines = plain(out).split("\n")
    t.check("RND-IMAGE-1", all("▦ " + a in lines for a in ("wide", "half", "same", "sq", "gone")))
    t.check("RND-IMAGE-2", reserved(out, "wide") < reserved(out, "half") < reserved(out, "sq")
            and reserved(out, "half") == reserved(out, "same"))
    t.check("RND-IMAGE-3", reserved(out, "gone") >= 4 and "end" in lines and "text after sq" in lines)

    narrow = t.render("-w", 30, f).out
    t.check("RND-IMAGE-4", all(reserved(narrow, a) <= reserved(out, a) for a in ("wide", "half", "sq"))
            and reserved(narrow, "wide") < reserved(out, "wide"))

    words = ["word%d" % i for i in range(20)]
    wrapped = plain(t.render("-w", 30, stdin="![%s\n%s](nope.png)\n\nend\n" % (" ".join(words[:9]), " ".join(words[9:]))).out)
    t.check("RND-IMAGE-6", wrapped.split() == ["▦", *words, "end"] and all(len(l) <= 30 for l in wrapped.split("\n")), wrapped)

    cell = plain(t.render("-w", 60, stdin="| a | ![logo](nope.png) |\n|---|---|\n| b | c |\n").out).split("\n")
    t.check("RND-IMAGE-7", cell[0].startswith("┌") and cell[1] == "│ a │ ▦ logo │", cell)
