"""RDR-RELOAD: the open note changes on disk, with and without unsaved edits."""
import re

from tui import ANSWER_PAUSE, Tui, scenario

QUESTION = "file changed on disk"


def asked(t):
    """glance in Insert with `mine ` typed, and the question on screen: disk says `theirs`."""
    ui = Tui(t, "start\n")
    ui.keys("i", "mine ").until(lambda u: "mine start" in u.body)
    ui.write("n.md", "theirs\n")
    ui.until(lambda u: QUESTION in u.bar)
    return ui


def outside_changes(t):
    with Tui(t, "one\n") as ui:
        (ui.s.notes / "n.md").write_text("two in place\n")
        in_place = ui.saw("two in place")
        atomic = ui.write("n.md", "three atomic\n").saw("three atomic")
        (ui.s.notes / "n.md").write_text("four in place\n")
        return in_place and ui.saw("four in place"), atomic


def answers(t):
    with asked(t) as ui:
        untouched = QUESTION in ui.bar and "mine start" in ui.body and ui.file() == "theirs\n"
        ui.pump(ANSWER_PAUSE)
        ui.keys("r")
        reload = ui.saw("theirs") and "mine" not in ui.body and ui.file() == "theirs\n"
    with asked(t) as ui:
        ui.pump(ANSWER_PAUSE)
        ui.keys("k").until(lambda u: "kept your version" in u.bar)
        kept = ui.file() == "theirs\n"
        ui.write("other.md", "x")                      # any event in the folder looks again
        ui.keys("X").until(lambda u: "mine Xstart" in u.body)
        quiet = not ui.until(lambda u: QUESTION in u.bar, patience=0.5)
        ui.keys("<esc>", ":w<enter>")
        return untouched, reload and kept and ui.saved("mine Xstart\n"), quiet


def typing_through(t):
    with Tui(t, "start\n") as ui:
        ui.keys("i", "mine ").until(lambda u: "mine start" in u.body)
        ui.write("n.md", "theirs\n")
        typed = ""
        while QUESTION not in ui.bar and len(typed) < 200:     # a fast typist: r and k only
            ui.keys("rk")
            typed += "rk"
            ui.pump(0.02)
        ui.keys("rk")
        text = "mine " + typed + "rkstart"
        kept = ui.until(lambda u: text in "".join(u.lines[:-1]) and QUESTION in u.bar)
        ui.keys("<c-s>").pump(0.1)
        refused = ui.file() == "theirs\n" and QUESTION in ui.bar
        ui.pump(ANSWER_PAUSE)
        ui.keys("k", "<c-s>")
        return kept and refused and ui.saved(text + "\n")


def scrolling(t):
    with asked(t) as ui:
        ui.pump(ANSWER_PAUSE)
        ui.keys("<wheel-down>").pump(0.1)
        return QUESTION in ui.bar


def two_sessions(t):
    with Tui(t, "shared\n") as one, Tui(t, {}, "n.md", beside=one) as two:
        two.keys("i", "second ").until(lambda u: "second shared" in u.body)
        two.keys("<c-s>")
        return one.saw("second shared") and two.until(lambda u: "written" in u.bar)


def own_save(t):
    with Tui(t, "mine\n") as ui:
        ui.keys("i", "X", "<c-s>").until(lambda u: "written" in u.bar)
        ui.keys("Y").until(lambda u: "XYmine" in u.body)
        return not ui.until(lambda u: QUESTION in u.bar, patience=0.6) and ui.file() == "Xmine\n"


def place(t):
    text = "\n\n".join("line %d" % i for i in range(200)) + "\n"
    with Tui(t, text) as ui:
        ui.keys("/line 120<enter>", "<esc>").until(lambda u: u.line_number())
        before = ui.line_number()
        with open(ui.s.notes / "n.md", "w") as f:              # empties the note first
            f.write(text[:900])
            f.flush()
            f.write(text[900:] + "\nadded at the end\n")
        return ui.until(lambda u: "reloaded" in u.bar) and ui.synced() and \
            ui.keys("l").until(lambda u: u.line_number() == before)


def slow_writer(t):
    """The first half of the note is on the screen before the second one is written."""
    text, good = "\n\n".join("line %d" % i for i in range(200)) + "\n", True
    for mode, place in ((None, lambda u: u.line_number()), ("i", lambda u: re.search(r"Ln (\d+), Col", u.bar)[1])):
        with Tui(t, text) as ui:
            ui.keys("/line 120<enter>", "<esc>").until(lambda u: u.line_number())
            if mode:
                ui.keys(mode).until(lambda u: "Col" in u.bar)
            before = place(ui)
            with open(ui.s.notes / "n.md", "w") as f:
                f.write(text[:900])
                f.flush()
                good = good and ui.until(lambda u: "reloaded" in u.bar and "line 120" not in u.body)
                f.write(text[900:] + "\nadded at the end\n")
            good = good and ui.saw("line 120")
            ui.keys("l" if not mode else "<right>").until(lambda u: "Ln" in u.bar)
            good = good and place(ui) == before
    return good


def deleted(t):
    with Tui(t, "only copy\n") as ui:
        (ui.s.notes / "n.md").unlink()
        said = ui.until(lambda u: "deleted on disk" in u.bar)
        ui.keys(":q<enter>")
        refused = ui.until(lambda u: ":q! to discard" in u.bar) and ui.quit_status() is None
        ui.keys(":wq<enter>")
        return said and refused and ui.quits() == 0 and ui.file() == "only copy\n"


def while_starting(t):
    """glance read the note before its first paint and watched it only some time after."""
    with Tui(t, "before\n", at_first_paint=lambda u: u.write("n.md", "after\n")) as ui:
        return ui.saw("after")


@scenario
def run(t):
    in_place, atomic = outside_changes(t)
    t.check("RDR-RELOAD-1", in_place)
    t.check("RDR-RELOAD-2", atomic)
    untouched, chosen, not_again = answers(t)
    t.check("RDR-RELOAD-3", untouched)
    t.check("RDR-RELOAD-4", chosen)
    t.check("RDR-RELOAD-5", two_sessions(t))
    t.check("RDR-RELOAD-6", own_save(t))
    t.check("RDR-RELOAD-7", place(t))
    t.check("RDR-RELOAD-8", typing_through(t))
    t.check("RDR-RELOAD-9", scrolling(t) and not_again)
    t.check("RDR-RELOAD-10", deleted(t))
    t.check("RDR-RELOAD-11", while_starting(t))
    t.check("RDR-RELOAD-12", slow_writer(t))
