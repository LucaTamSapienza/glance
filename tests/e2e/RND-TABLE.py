"""RND-TABLE: bordered, aligned tables in glance-render."""
from e2e import plain, style_of

DOC = """| Name | Qty | Note |
|:-----|----:|:----:|
| apple | 3 | ok |
| kiwi fruit | 12 | a longer note |

after
"""

CHECK_MARK = "\u2714\ufe0f"
THUMBS_UP = "\U0001F44D\U0001F3FD"

WIDE_DOC = """| City | Name | Visited |
|:-----|:----:|--------:|
| Tokyo | 東京 | 🗼 |
| Kyoto | 京都市 | %s |
| Osaka | 大阪 | %s |
| Paris | Paris | 🥐 |

after
""" % (CHECK_MARK, THUMBS_UP)

# Terminal columns of each wide cell text. An emoji followed by variation
# selector 16 or a skin-tone modifier draws as one two-column glyph.
WIDE_COLUMNS = {"京都市": 6, "東京": 4, "大阪": 4, "🗼": 2, CHECK_MARK: 2, THUMBS_UP: 2, "🥐": 2}
JUNCTIONS = set("┌┬┐├┼┤└┴┘│")


def narrow(line):
    """The line with each wide cell text replaced by '#' per column it takes,
    so string positions become terminal columns."""
    for text, cols in WIDE_COLUMNS.items():
        line = line.replace(text, "#" * cols)
    return line


def run(t):
    f = t.note("t.md", DOC)
    out = t.render("-w", 80, f).out
    lines = [l for l in plain(out).split("\n") if l]
    box = lines[:-1]
    t.check("RND-TABLE-1", box[0].startswith("┌") and box[0].endswith("┐") and box[-1].startswith("└")
            and box[-1].endswith("┘") and box[2].startswith("├")
            and all(l.startswith("│") and l.endswith("│") for l in (box[1], box[3], box[4])))
    t.check("RND-TABLE-2", len({len(l) for l in box}) == 1 and lines[-1] == "after")

    rows = [[c.strip() for c in l.strip("│").split("│")] for l in (box[1], box[3], box[4])]
    t.check("RND-TABLE-3", rows == [["Name", "Qty", "Note"], ["apple", "3", "ok"],
                                     ["kiwi fruit", "12", "a longer note"]])

    qty = [c for c in box[3].strip("│").split("│")][1]
    note = [c for c in box[3].strip("│").split("│")][2]
    name = [c for c in box[3].strip("│").split("│")][0]
    t.check("RND-TABLE-4", qty.endswith("3 ") and qty.startswith("  ") and name.startswith(" apple")
            and note.startswith("  ") and note.endswith("  ") and abs(len(note) - len(note.lstrip()) - (len(note) - len(note.rstrip()))) <= 1)

    t.check("RND-TABLE-5", "1" in style_of(out, "Name").split(";") and style_of(out, "apple") == "0")

    wide = t.render("-w", 80, t.note("wide.md", WIDE_DOC)).out
    box = [narrow(l) for l in plain(wide).split("\n") if l][:-1]
    single_column = all(c.isascii() or "\u2500" <= c <= "\u257f" for l in box for c in l)
    stops = [[i for i, c in enumerate(l) if c in JUNCTIONS] for l in box]
    t.check("RND-TABLE-6", len(box) == 8 and single_column and len({len(l) for l in box}) == 1
            and all(row == stops[0] for row in stops) and len(stops[0]) == 4)

    names = ["c%d" % i for i in range(60)]
    many = plain(t.render("-w", 80, stdin="|%s|\n|%s\n|%s|\n" % ("|".join(names), "---|" * 60, "|".join(names))).out).split("\n")
    deep = plain(t.render("-w", 80, stdin="| a | b |\n|--:|---|\n| %s | x |\n| y | z |\n" % ("w" * 600)).out).split("\n")[:6]
    t.check("RND-TABLE-8", [c.strip() for c in many[1].strip("│").split("│")] == names == [c.strip() for c in many[3].strip("│").split("│")]
            and len({len(l) for l in deep}) == 1, [len(l) for l in deep])

    marks = "Caffe\u0301 citta\u0300 \u200bx"
    boxed = plain(t.render("-w", 80, stdin="| a | b |\n|---|---|\n| %s | y |\n| z | w |\n" % marks).out).split("\n")[:6]
    drawn = [len(l) - (sum(c in "\u0301\u0300\u200b" for c in l)) for l in boxed]
    t.check("RND-TABLE-9", marks in boxed[3] and len(set(drawn)) == 1, drawn)
