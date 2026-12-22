"""RDR-TOC: the `t` contents panel and where a jump lands."""
from tui import Tui, scenario

BAR = "#ffc85a"            # the selected entry
NOTE = ("# First\n\n" + "filler\n\n" * 12 + "## Second a\n\n```\n## not a heading\n```\n\n" + "filler\n\n" * 12
        + "### Third\n\nthird body\n\n## Second b\n\nsecond b body\n\n" + "filler\n\n" * 12)


def entries(ui):
    """The panel's rows under its title."""
    rows = [line[:30].rstrip() for line in ui.lines[1:-1]]
    return rows[:next((i for i, r in enumerate(rows) if not r), len(rows))]


def opened(ui):
    return ui.keys("t").until(lambda u: u.lines[0][:30].strip() == "Contents")


@scenario
def run(t):
    with Tui(t, NOTE) as ui:
        ui.keys("j", "j").until(lambda u: u.line_number() == 3)
        shown = opened(ui)
        t.check("RDR-TOC-1", shown and entries(ui) == [" First", "   Second a", "     Third", "   Second b"])
        t.check("RDR-TOC-2", shown and "not a heading" not in "".join(entries(ui)))
        bars = []
        for i, key in enumerate(("k", "j", "j", "j")):
            bars.append(ui.keys(key).until(lambda u: [s[:3] for s in u.spans(BAR)] == [(max(i, 0) + 1, 0, 29)]))
        t.check("RDR-TOC-7", all(bars))
        ui.keys("<esc>")
        t.check("RDR-TOC-4", ui.until(lambda u: "Contents" not in u.lines[0] and u.line_number() == 3))
        opened(ui)
        ui.keys("j", "j", "<enter>")
        landed = ui.until(lambda u: "Contents" not in u.lines[0] and u.lines[0].strip().startswith("Third"))
        cursor = [s for s in ui.spans() if s[0] == 0 and s[1] == s[2] == 0]
        t.check("RDR-TOC-3", landed and bool(cursor))
        t.check("RDR-TOC-6", landed and "third body" in ui.body)
    with Tui(t, "no headings here\n") as ui:
        ui.keys("t")
        t.check("RDR-TOC-5", ui.synced() and "Contents" not in ui.body and "no headings here" in ui.body)
    with Tui(t, "# A\n\n# B\n\ntext\n") as ui:
        opened(ui)
        ui.keys("j")
        ui.write("n.md", "new intro\n\n" * 5 + "# A\n\n# B\n\ntext\n").until(lambda u: "reloaded" in u.bar)
        ui.keys("<enter>").until(lambda u: "Contents" not in u.lines[0])
        t.check("RDR-TOC-8", ui.keys("l").until(lambda u: u.line_number() == 13))
