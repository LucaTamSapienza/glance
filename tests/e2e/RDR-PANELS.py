"""RDR-PANELS: the `?` legend, wheel scrolling and the progress readout."""
from tui import Tui, scenario

NOTE = "# Top\n\n" + "\n\n".join("line %d " % i + "word " * 14 for i in range(60)) + "\n"


def legend(ui):
    """The panel's rows, or [] while it is closed."""
    return [l[50:] for l in ui.lines[:-1]] if " keys " in ui.lines[0][50:] else []


@scenario
def run(t):
    with Tui(t, NOTE, size=(80, 30)) as ui:
        full = ui.body
        ui.keys("?").until(lambda u: legend(u) and "close" in legend(u)[-1])   # the last row drawn
        text = "".join(l[:50] for l in ui.lines[2:8]).split()
        t.check("RDR-PANELS-1", bool(legend(ui)) and text[:16] == ("line 0 " + "word " * 14).split()
                and max(len(l[:50].rstrip()) for l in ui.lines[2:8]) <= 50 and "close" in legend(ui)[-1])
        rows = [r.strip("│ ").strip() for r in legend(ui)[1:-1]]
        t.check("RDR-PANELS-3", all(want in rows for want in ("Navigate", "Document", "View", "Edit & files",
                                                              "/ n N    search", "?        this legend")))
        t.check("RDR-PANELS-2", ui.keys("?").until(lambda u: u.body == full))
        t.check("RDR-PANELS-5", " 0%" in ui.lines[0] and ui.keys("G").until(lambda u: "100%" in u.lines[0])
                and ui.keys("g").until(lambda u: " 0%" in u.lines[0]))
        ui.keys(*["<wheel-down>"] * 40)
        scrolled = ui.until(lambda u: "Top" not in u.lines[0] and u.line_number() == 41
                            and any(s[1] == s[2] for s in u.spans()))
        good = scrolled and ui.keys(*["<wheel-up>"] * 40).until(lambda u: u.line_number() == 1 and "Top" in u.lines[0])
        for mode in "ie":
            ui.keys(mode).until(lambda u: "Esc reader" in u.bar)
            ui.keys(*["<wheel-down>"] * 60)
            good = good and ui.until(lambda u: "line 29" in u.body and "# Top" not in u.body) and ui.cursor[1] < 29
            good = good and ui.keys(*["<wheel-up>"] * 60).until(lambda u: "# Top" in u.lines[0] and u.cursor == (0, 0))
            ui.keys("<esc>").until(lambda u: "READER" in u.bar)
        t.check("RDR-PANELS-4", good)
