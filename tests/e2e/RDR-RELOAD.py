"""RDR-RELOAD: the open note changes on disk, with and without unsaved edits."""
import fcntl
import os
import random
import re
import signal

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


def at_line_120(ui):
    """Go there, and wait until the last key is handled: one that comes after a change on
    disk is a reader who has moved on, whose old place glance does not keep."""
    ui.keys("/line 120<enter>", "<esc>").synced()
    ui.keys("l").until(lambda u: u.line_number())


def place(t):
    text = "\n\n".join("line %d" % i for i in range(200)) + "\n"
    with Tui(t, text) as ui:
        at_line_120(ui)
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
            at_line_120(ui)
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
    with Tui(t, {"n.md": "[only copy](o.md)\n", "o.md": "other\n"}, "n.md") as ui:
        (ui.s.notes / "n.md").unlink()
        said = ui.until(lambda u: "deleted on disk" in u.bar)
        ui.keys("<enter>")
        stays = ui.until(lambda u: "unsaved changes" in u.bar) and "only copy" in ui.body
        ui.keys(":q<enter>")
        refused = stays and ui.until(lambda u: ":q! to discard" in u.bar) and ui.quit_status() is None
        ui.keys(":wq<enter>")
        return said and refused and ui.quits() == 0 and ui.file() == "[only copy](o.md)\n"


def while_starting(t):
    """glance read the note before its first paint and watched it only some time after."""
    with Tui(t, "before\n", at_first_paint=lambda u: u.write("n.md", "after\n")) as ui:
        return ui.saw("after")


def turns(t):
    """Somebody holds the note's lock, as `--edit` does from reading it to saving it."""
    with Tui(t, "start\n") as ui:
        path = ui.s.notes / "n.md"
        ui.keys("i", "mine ").until(lambda u: "mine start" in u.body)
        with open(path, "r+") as f:
            fcntl.flock(f, fcntl.LOCK_EX)
            ui.keys("<c-s>").pump(0.2)
            waits = ui.file() == "start\n"
            f.write("agent\n")                              # what a saver that was first leaves
            f.truncate()
        asked = ui.until(lambda u: QUESTION in u.bar) and ui.file() == "agent\n"
        ui.pump(ANSWER_PAUSE)
        ui.keys("k", "<c-s>")
        kept = ui.saved("mine start\n")
        ui.until(lambda u: "written" in u.bar)
        with open(path) as f:
            fcntl.flock(f, fcntl.LOCK_EX)
            ui.keys("X", "<c-s>")
            gave_up = ui.until(lambda u: "not saved: another program" in u.bar) and ui.file() == "mine start\n"
        ui.keys("<c-s>")
        return waits and asked and kept and gave_up and ui.saved("mine Xstart\n")


def undo_reload(t):
    with asked(t) as ui:
        ui.pump(ANSWER_PAUSE)
        ui.keys("r").until(lambda u: "theirs" in u.body)
        ui.keys("<c-z>")
        back = ui.until(lambda u: "mine start" in u.body) and ui.file() == "theirs\n"
        ui.keys("<c-s>")
        back = back and ui.saved("mine start\n")
    with Tui(t, "mine\n\nrest\n") as ui:
        with open(ui.s.notes / "n.md", "w") as f:            # in two steps, one for undo
            f.write("agent\n")
            f.flush()
            ui.saw("agent")
            f.write("\nmore\n")
        ui.saw("more")
        ui.keys("u")
        return (back and ui.until(lambda u: "mine" in u.body and "rest" in u.body and "not saved" in u.bar)
                and ui.file() == "agent\n\nmore\n")


def question_is_current(t):
    """Undo, a second change and a link, between the change on disk and the answer."""
    with Tui(t, "start\n") as ui:                          # the last page showed what disk says now
        ui.keys("i", "mine ", "<esc>").until(lambda u: "mine start" in u.body and "READER" in u.bar)
        ui.keys("i", "<c-z>").until(lambda u: "as in the file" in u.bar)
        ui.write("n.md", "mine start\n")
        shown = ui.until(lambda u: "mine start" in u.body)
    with asked(t) as ui:
        ui.keys("<c-z>").until(lambda u: "undone" in u.bar)
        ui.write("n.md", "newer\n").pump(0.3)
        open_still = ui.until(lambda u: QUESTION in u.bar) and "newer" not in ui.body
        ui.pump(ANSWER_PAUSE)
        ui.keys("r")
        newest = ui.until(lambda u: "newer" in u.body) and ui.file() == "newer\n"
    with Tui(t, {"n.md": "[other](o.md)\n", "o.md": "precious\n"}, "n.md") as ui:
        ui.keys("i", "mine ").until(lambda u: "mine [other" in u.body)
        ui.write("n.md", "theirs\n")
        ui.until(lambda u: QUESTION in u.bar)
        ui.keys("<c-z>", "<esc>", "<enter>").pump(ANSWER_PAUSE)
        ui.keys("r").until(lambda u: "theirs" in u.body)
        return (shown and open_still and newest and "theirs" in ui.body and ui.file("o.md") == "precious\n")


def first_saves(t):
    """Two windows create the same note at the same moment."""
    for _ in range(3):
        with Tui(t, {}, "new.md") as one, Tui(t, {}, "new.md", beside=one) as two:
            pair = ((one, "alpha"), (two, "beta"))
            for ui, text in pair:
                ui.keys("i", text).until(lambda u: text in u.body)
            for ui, _ in pair:
                os.kill(ui.s.pid, signal.SIGSTOP)
            for ui, _ in pair:
                ui.s.send(b"\x13")
            for ui, _ in pair:
                os.kill(ui.s.pid, signal.SIGCONT)
            asks = [ui.until(lambda u: "written" in u.bar or QUESTION in u.bar) and QUESTION in ui.bar for ui, _ in pair]
            kept = [text in ui.body for ui, text in pair]
            if sum(asks) != 1 or not all(kept) or one.file("new.md") != pair[asks.index(False)][1]:
                return False
    return True


def cannot_check(t):
    """A file glance cannot read, and a link that moves while the save waits."""
    with Tui(t, "start\n") as ui:
        path = ui.s.notes / "n.md"
        ui.keys("i", "mine ").until(lambda u: "mine start" in u.body)
        ui.write("n.md", "secret\n")
        path.chmod(0o200)
        ui.keys("<c-s>").pump(0.3)
        blind = "written" not in ui.bar
        path.chmod(0o600)
        blind = os.geteuid() == 0 or blind and ui.file() == "secret\n"      # root reads everything
    with Tui(t, {"a.md": "start\n", "b.md": "start\n", "n.md": "x"}, "a.md") as host:
        link = host.s.notes / "link.md"
        link.symlink_to("a.md")
        with Tui(t, {}, "link.md", beside=host) as ui, open(host.s.notes / "a.md") as a, open(host.s.notes / "b.md") as b:
            ui.keys("i", "mine ").until(lambda u: "mine start" in u.body)
            fcntl.flock(a, fcntl.LOCK_EX)
            fcntl.flock(b, fcntl.LOCK_EX)
            ui.keys("<c-s>").pump(0.2)
            link.unlink()
            link.symlink_to("b.md")
            fcntl.flock(a, fcntl.LOCK_UN)
            ui.pump(0.3)
            waits = ui.file("a.md") == ui.file("b.md") == "start\n"
            fcntl.flock(b, fcntl.LOCK_UN)
            return blind and waits and ui.saved("mine start\n", "b.md") and link.is_symlink()


def gone_is_unsaved(t):
    """The only copy of a deleted note is on the screen."""
    with Tui(t, "precious\n") as ui:
        path = ui.s.notes / "n.md"
        ui.keys("i", "X", "<c-z>").until(lambda u: "as in the file" in u.bar)
        path.unlink()
        ui.until(lambda u: "deleted on disk" in u.bar)
        ui.keys("<right>")
        marked = ui.until(lambda u: "n.md *" in u.bar)
        ui.write("n.md", "another\n")
        asks = ui.until(lambda u: QUESTION in u.bar) and "precious" in ui.body
        ui.pump(ANSWER_PAUSE)
        ui.keys("k", "<c-s>")
        kept = ui.saved("precious\n")
    with Tui(t, "precious\n") as ui:                         # both are there when glance looks
        os.kill(ui.s.pid, signal.SIGSTOP)
        ui.s.send(b":q\r")
        (ui.s.notes / "n.md").unlink()
        os.kill(ui.s.pid, signal.SIGCONT)
        return marked and asks and kept and ui.saw(":q! to discard") and ui.quit_status() is None


def claims_hold(t, seed):
    """Typing, undo, saves and answers mixed with a program that writes and deletes the note:
    whenever glance says that the text is the file's, it is."""
    rnd, insert = random.Random(seed), False

    def holds(ui):
        saved = QUESTION not in ui.bar and ("INSERT" in ui.bar and " *" not in ui.bar or any(
            m in ui.bar for m in ("as in the file", "reloaded from disk", "written")))
        return not saved or ui.file() is not None and ui.body.rstrip() == ui.file().rstrip()
    with Tui(t, "start\n") as ui:
        for n in range(25):
            op = rnd.choice("ttuuyeewwwdsssrk")
            if op == "t" and insert:
                ui.keys("u%d " % n)
            elif op in "uys":
                ui.keys({"u": "<c-z>", "y": "<c-y>", "s": "<c-s>"}[op])
            elif op == "e":
                ui.keys("<esc>" if insert else "i")
                insert = not insert
            elif op == "w":
                ui.write("n.md", rnd.choice(["start\n", "ext%d\n" % n, "ext%d\n" % (n - 1)]))
            elif op == "d":
                (ui.s.notes / "n.md").unlink(missing_ok=True)
            elif op in "rk" and QUESTION in ui.bar:
                ui.pump(ANSWER_PAUSE)
                ui.keys(op)
            ui.pump(0.04)
            if not ui.until(holds, patience=2):
                return False
        return ui.quit_status() is None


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
    t.check("RDR-RELOAD-13", turns(t))
    t.check("RDR-RELOAD-14", undo_reload(t))
    t.check("RDR-RELOAD-15", question_is_current(t))
    t.check("RDR-RELOAD-16", first_saves(t))
    t.check("RDR-RELOAD-17", cannot_check(t))
    t.check("RDR-RELOAD-18", all(claims_hold(t, seed) for seed in range(3)))
    t.check("RDR-RELOAD-19", gone_is_unsaved(t))
