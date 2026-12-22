"""RDR-SEARCH: `/`, `n`, `N` and the highlight in the Reader."""
from tui import Tui, scenario

FOCUS = "#ffaa28"          # the match the cursor is on, in the automatic dark theme
MATCH = "#dcc83c"          # the others
CURSOR = "#ebebeb"
NOTE = """# Kiwi title

one kiwi and **bold** text, perché no

```
code KIWI here
```

| a | b |
|---|---|
| x | kiwi |

last #tag line
"""


def marked(ui, *colors):
    """The rows holding a match drawn in one of the colours."""
    return sorted({s[0] for s in ui.spans() if s[3] in colors})


def bar(ui, text):
    return ui.until(lambda u: text in u.bar)


@scenario
def run(t):
    with Tui(t, NOTE) as ui:
        ui.keys("/kiwi<enter>")
        first = bar(ui, 'match 1/4 for "kiwi"')
        rows = [y for y, line in enumerate(ui.lines[:-1]) if "kiwi" in line.lower()]
        t.check("RDR-SEARCH-1", first and marked(ui, FOCUS, MATCH) == rows and marked(ui, FOCUS) == rows[:1]
                and [s[4].lower() for s in ui.spans(MATCH)] == ["kiwi"] * 3
                and [(s[0], s[4]) for s in ui.spans(CURSOR)] == [(rows[0], "K")])
        t.check("RDR-SEARCH-3", len(rows) == 4 and "code KIWI" in ui.lines[rows[2]] and "│" in ui.lines[rows[3]])
        walk = []
        for key, n in (("n", 2), ("n", 3), ("n", 4), ("n", 1), ("N", 4), ("N", 3)):
            walk.append(bar(ui.keys(key), "match %d/4" % n) and
                        marked(ui, FOCUS) == [rows[n - 1]])
        t.check("RDR-SEARCH-2", all(walk))
        ui.keys("<esc>")
        t.check("RDR-SEARCH-6", bar(ui, "READER  n.md  —  Ln") and not marked(ui, FOCUS, MATCH))
        t.check("RDR-SEARCH-4", bar(ui.keys("/**<enter>"), "no results") and bar(ui.keys("/# K<enter>"), "no results"))
        ui.keys("g", "j", "j")
        ui.synced()
        ui.keys("l").until(lambda u: u.line_number() == 3)
        missing = bar(ui.keys("/zebra<enter>"), 'no results for "zebra"')
        t.check("RDR-SEARCH-5", missing and ui.keys("l").until(lambda u: u.line_number() == 3))
        ui.keys("/perché<enter>")
        t.check("RDR-SEARCH-7", bar(ui, "match 1/1") and [s[4] for s in ui.spans(FOCUS)] == ["erché"]
                and [s[4] for s in ui.spans(CURSOR)] == ["p"])
        ui.keys("/", "<esc>")
        t.check("RDR-SEARCH-8", bar(ui, "READER  n.md  —  Ln") and not ui.spans(FOCUS))
        ui.keys("/", "perx", "<bs>", "chè", "<bs>", "<up>", "<right>", "é<enter>")
        t.check("RDR-SEARCH-9", bar(ui, 'match 1/1 for "perché"'))
