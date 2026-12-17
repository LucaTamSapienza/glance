"""RND-TABLE: bordered, aligned tables in glance-render."""
from e2e import plain, style_of

DOC = """| Name | Qty | Note |
|:-----|----:|:----:|
| apple | 3 | ok |
| kiwi fruit | 12 | a longer note |

after
"""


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
