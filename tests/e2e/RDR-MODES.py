"""RDR-MODES: Reader, Insert and Split, selection, resizing, and leaving glance."""
from tui import Tui, scenario

LONG = "\n\n".join("para%02d " % i + "word " * 40 for i in range(40)) + "\n"


def reading(ui):
    """The paraNN the Reader cursor is in: the last one drawn at or above its row."""
    rows = [s[0] for s in ui.spans() if s[1] == s[2]]
    above = [l for l in ui.lines[:rows[0] + 1] if l.startswith("para")] if rows else []
    return above[-1][:6] if above else None


def selection_survives(t):
    """A selection whose text goes away (a reload) or moves (a resize) yanks text that exists."""
    with Tui(t, LONG, size=(40, 12)) as ui:
        ui.keys("G", "V", "k").until(lambda u: "2 lines" in u.bar)
        ui.write("n.md", "short\n")
        ui.until(lambda u: "short" in u.body)
        ui.keys("g")
        ui.keys("y")
        gone = ui.until(lambda u: "yanked" in u.bar) and ui.stub("clipboard").strip() == "short"
    with Tui(t, LONG, size=(40, 12)) as ui:
        ui.keys("/para30<enter>", "V").until(lambda u: "1 line " in u.bar)
        ui.resize(150, 12).until(lambda u: len(u.lines[0]) > 60)
        ui.keys("y")
        return gone and ui.until(lambda u: "yanked" in u.bar) and "para30" in ui.stub("clipboard")


def resize_keeps_place(t):
    with Tui(t, LONG, size=(40, 12)) as ui:
        ui.keys("/para20<enter>", "<esc>", "j", "j").until(lambda u: u.line_number())
        before = reading(ui)
        ui.resize(110, 14).until(lambda u: len(u.lines[0]) > 60 or len(u.lines[1]) > 60)
        wide = ui.until(lambda u: reading(u) == before)
        ui.resize(36, 9).until(lambda u: max(map(len, u.lines[:-1])) <= 36)
        return before == "para20" and wide and ui.until(lambda u: reading(u) == before)


def split_resize(t):
    """Shrinking Split wraps the preview at the new width: no word is cut at the edge."""
    words = "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda".split()
    with Tui(t, " ".join(words) + "\n", size=(100, 12)) as ui:
        ui.keys("e").until(lambda u: "SPLIT" in u.bar and "lambda" in u.body)
        ui.resize(50, 12)
        return ui.until(lambda u: " ".join(l.partition("│")[2] for l in u.lines[:-1]).split() == words)


@scenario
def run(t):
    t.check("RDR-MODES-10", selection_survives(t))
    t.check("RDR-MODES-11", resize_keeps_place(t))
    t.check("RDR-MODES-12", split_resize(t))
