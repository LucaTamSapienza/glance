"""RND-IMAGE: images in glance-render reserve rows by aspect ratio."""
import base64
import os
import struct

from e2e import plain, png, style_of
from tui import Tui, no_terminal

# 32 x 8 pixels, the left half red and the right half blue, in each format.
HALVES = {
    "png": "iVBORw0KGgoAAAANSUhEUgAAACAAAAAIAQMAAACiS2/sAAAABlBMVEXcFBQUFNwwZNYXAAAAE0lEQVR42mNkYPjPwMTAwECAAAAmQwEPYu1fTwAA"
           "AABJRU5ErkJggg==",
    "jpeg": "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAA0JCgsKCA0LCgsODg0PEyAVExISEyccHhcgLikxMC4pLSwzOko+MzZGNywtQFdBRkxOUlNSMj5aYVpQ"
            "YEpRUk//2wBDAQ4ODhMREyYVFSZPNS01T09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT09PT0//wAARCAAIACAD"
            "AREAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAAAAX/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFwEBAQEBAAAAAAAAAAAAAAAAAAcFBv/EABQR"
            "AQAAAAAAAAAAAAAAAAAAAAD/2gAMAwEAAhEDEQA/AILMdyAkqYnoD//Z",
    "gif": "R0lGODdhIAAIAIEAANwUFBQU3AAAAAAAACwAAAAAIAAIAAAIMgABCBxIsCCAAAgTKlwYwKDDgQwjJnz4UKJEig4tRsRoUCNDjgU9LgRJUKRCkhBN"
           "IgwIADs=",
    "bmp": "Qk0+AQAAAAAAAD4AAAAoAAAAIAAAAAgAAAABAAgAAAAAAAABAADEDgAAxA4AAAIAAAACAAAAFBTcANwUFAAAAAAAAAAAAAAAAAAAAAAAAQEBAQEB"
           "AQEBAQEBAQEBAQAAAAAAAAAAAAAAAAAAAAABAQEBAQEBAQEBAQEBAQEBAAAAAAAAAAAAAAAAAAAAAAEBAQEBAQEBAQEBAQEBAQEAAAAAAAAAAAAA"
           "AAAAAAAAAQEBAQEBAQEBAQEBAQEBAQAAAAAAAAAAAAAAAAAAAAABAQEBAQEBAQEBAQEBAQEBAAAAAAAAAAAAAAAAAAAAAAEBAQEBAQEBAQEBAQEB"
           "AQEAAAAAAAAAAAAAAAAAAAAAAQEBAQEBAQEBAQEBAQEBAQAAAAAAAAAAAAAAAAAAAAABAQEBAQEBAQEBAQEBAQEB",
    "webp": "UklGRkwAAABXRUJQVlA4IEAAAAAQAwCdASogAAgAAUAmJaACdMoRwN4B+IH6q8YFygATfQAA/vHcj/x7l9gfn/8RI9MQVn/rs9OVNYK1noRtAAAA",
}


def reserved(output, alt):
    """Rows reserved after the `▦ alt` label: the blank lines up to the next text."""
    lines = plain(output).split("\n")
    n = 0
    for line in lines[lines.index("▦ " + alt) + 1:]:
        if line.strip():
            break
        n += 1
    return n


def drawn(t, kind):
    """Whether the Reader draws the halves of this picture, red beside blue, above the next text."""
    def shown(ui):
        rows = [i for i, line in enumerate(ui.lines) if line.startswith("after")]
        cells = [(y, x, [int(bg[i:i + 2], 16) for i in (1, 3, 5)]) for y, a, b, bg, _ in ui.spans() if bg for x in range(a, b + 1)]
        red = [(y, x) for y, x, (r, g, b) in cells if r > 180 and b < 80]
        blue = [(y, x) for y, x, (r, g, b) in cells if b > 180 and r < 80]
        return (rows and min(len(red), len(blue)) > 60 and max(red)[0] < rows[0]
                and max(x for _, x in red) <= min(x for _, x in blue) + 1)
    files = {"n.md": "before\n\n![p](p.%s)\n\nafter\n" % kind, "p." + kind: base64.b64decode(HALVES[kind])}
    with Tui(t, files, "n.md", size=(60, 24)) as ui:
        return ui.until(shown)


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

    def segment(marker, data):
        return b"\xff" + bytes([marker]) + struct.pack(">H", len(data) + 2) + data
    frame = b"\x08" + struct.pack(">HH", 1000, 1000) + b"\x03" + b"\0" * 9
    (t.dir / "photo.jpg").write_bytes(b"\xff\xd8" + segment(0xE1, b"x" * 60000) * 2 + segment(0xC0, frame) + b"\xff\xd9")
    (t.dir / "tall.png").write_bytes(png(1, 1).replace(struct.pack(">II", 1, 1), struct.pack(">II", 1, 2**31 - 1)))
    (t.dir / "low.bmp").write_bytes(b"BM" + b"\0" * 16 + struct.pack("<ii", 10, -2**31) + b"\0" * 40)
    os.mkfifo(t.dir / "pipe")
    odd = t.render("-w", 60, t.note("odd.md", "".join("![%s](%s)\n\nafter\n\n" % (n, n) for n in ("photo.jpg", "tall.png", "low.bmp", "pipe")))).out
    t.check("RND-IMAGE-8", plain(odd).count("after") == 4 and reserved(odd, "photo.jpg") == reserved(odd, "tall.png") == 20
            and reserved(odd, "low.bmp") == reserved(odd, "pipe") == 8, plain(odd))

    def webp(kind, body):
        return b"RIFF" + b"\0" * 4 + b"WEBP" + kind + b"\0" * 4 + body + b"\0" * 16
    flat = {"gif": b"GIF89a" + struct.pack("<HH", 400, 100) + b"\0" * 20, "bmp": b"BM" + b"\0" * 16 + struct.pack("<ii", 400, -100) + b"\0" * 20,
            "x.webp": webp(b"VP8X", b"\0" * 4 + (399).to_bytes(3, "little") + (99).to_bytes(3, "little")),
            "l.webp": webp(b"VP8L", b"\x2f" + (399 | 99 << 14).to_bytes(4, "little")),
            "y.webp": webp(b"VP8 ", b"\0" * 6 + struct.pack("<HH", 400, 100))}
    for name, data in flat.items():
        (t.dir / ("flat." + name)).write_bytes(data)
    shapes = t.render("-w", 40, t.note("shapes.md", "".join("![%s](%s/flat.%s)\n\nafter\n\n" % (n, t.dir, n) for n in flat))).out
    t.check("RND-IMAGE-9", {n: reserved(shapes, n) for n in flat} == {n: 5 for n in flat}
            and "4" in style_of(shapes, "gif").split(";"), plain(shapes))

    missing = no_terminal()
    seen = {} if missing else {kind: bool(drawn(t, kind)) for kind in HALVES}
    if missing:
        print("SKIPPED RND-IMAGE-10: no pseudo-terminal here (%s)" % missing)
    t.check("RND-IMAGE-10", all(seen.values()), seen)
