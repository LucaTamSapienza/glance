"""RDR-MODES: Reader, Insert and Split, selection, resizing, and leaving glance."""
import os
import signal
import subprocess

from e2e import bin_dir
from tui import PATIENCE, Tui, scenario

LONG = "\n\n".join("para%02d " % i + "word " * 40 for i in range(40)) + "\n"


def reading(ui):
    """The paraNN the Reader cursor is in: the last one drawn at or above its row."""
    rows = [s[0] for s in cursor_cells(ui)]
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


def cursor_cells(ui):
    """The Reader's block cursor, in the automatic dark theme."""
    return ui.spans("#ebebeb")


def reader(t):
    with Tui(t, "# Title\n\n**bold** one\n\n" + "\n\n".join("row %d" % i for i in range(30)) + "\n") as ui:
        shown = "**" not in ui.body and "bold one" in ui.body and [c[:2] for c in cursor_cells(ui)] == [(0, 0)]
        ui.keys("j", "<down>", "l", "<right>", "l", "k", "j", "h", "<left>", "<up>", "<down>")
        moved = ui.until(lambda u: [c[:2] for c in cursor_cells(u)] == [(2, 1)] and u.line_number() == 3)
        bottom = ui.keys("G").until(lambda u: "row 29" in u.body and u.line_number() > 60)
        return shown, moved and bottom and ui.keys("g").until(lambda u: u.line_number() == 1)


def round_trip(t):
    """Into each editor and back: the same line, also inside a wrapped paragraph."""
    text = "# Top\n\n" + "\n\n".join("p%02d first\np%02d " % (i, i) + "word " * 30 for i in range(40)) + "\n\nend\n"
    opens = back = True
    with Tui(t, text) as ui:
        for mode, name in (("i", "INSERT"), ("e", "SPLIT")):
            ui.keys("/p25 first<enter>", "<esc>").until(lambda u: u.line_number())
            line = ui.line_number()
            opens = opens and ui.keys(mode).until(lambda u: name in u.bar)
            at = ui.until(lambda u: u.lines[u.cursor[1]].startswith("p25 first"))
            opens = opens and ui.keys("<esc>").until(lambda u: "READER" in u.bar)
            back = back and at and ui.keys("l").until(lambda u: u.line_number() == line)
    return opens, back


def yanks(t):
    with Tui(t, "one perché two\n\nthree\n") as ui:
        ui.keys("/perché<enter>", "<esc>", "v", "l" * 5, "y")
        chars = ui.until(lambda u: "yanked" in u.bar) and ui.stub("clipboard") == "perché"
        ui.keys("V", "j", "j", "y")
        return chars and ui.until(lambda u: "3 lines yanked" in u.bar) and ui.stub("clipboard") == "one perché two\n\nthree\n"


def new_note(t):
    with Tui(t, {}, "missing.md") as ui:
        before = ui.file() is None
        ui.keys("i", "hello")
        ui.until(lambda u: "hello" in u.body)
        return before and ui.file() is None and ui.keys("<c-s>").saved("hello")


def ctrl_c(t):
    with Tui(t, "note\n") as ui:
        clean = ui.keys("<c-c>").quits() == 0 and ui.left_on() == []
    refuses = True
    with Tui(t, "# Note\n\n[[n]]\n") as ui:
        for panel, bar in ((":", ":"), ("/", "/"), ("t", "READER"), ("T", "THEME"), ("<c-p>", "READER"), ("v", "VISUAL")):
            before = ui.lines
            ui.keys(panel).until(lambda u: u.lines != before)
            ui.keys("<c-c>")
            refuses = refuses and ui.synced() and ui.quit_status() is None
        for mode in "ie":
            ui.keys(mode, "X", "<c-c>")
            refuses = refuses and ui.until(lambda u: "unsaved changes" in u.bar) and ui.quit_status() is None
            ui.keys("<esc>", "<c-c>")
            refuses = refuses and ui.until(lambda u: "unsaved changes — :w" in u.bar) and ui.quit_status() is None
        return clean, refuses and ui.file() == "# Note\n\n[[n]]\n"


def resizing(t):
    """At every size, however small, the screen is what a fresh start at that size shows."""
    note = "# Title\n\n" + "some words that wrap " * 8 + "\n\n- item\n"
    good = True
    with Tui(t, note) as ui:
        for size in ((40, 10), (120, 30), (20, 5), (100, 12)):
            with Tui(t, note, size=size) as fresh:
                want = fresh.lines
            good = good and ui.resize(*size).until(lambda u: u.lines == want)
        for size in ((1, 1), (2, 2), (5, 2), (1, 30), (200, 1)):
            ui.resize(*size)
            ui.keys("t", "<esc>", "?", "<esc>", "<c-g>", "<esc>", "<c-p>", "<esc>", "T", "<esc>", "v", "j", "<esc>",
                    "/x<enter>", "<esc>", "i", "<down>", "<esc>", "e", "<down>", "<esc>")
        ui.resize(80, 24).until(lambda u: "Title" in u.lines[0])
        return good and ui.keys(":q<enter>").quits() == 0


def terminal_gone(t):
    """glance ends by itself when its terminal does; a glance left behind used a whole CPU."""
    with Tui(t, "note\n") as ui:
        os.kill(ui.s.pid, signal.SIGHUP)
        restored = ui.quits() == -signal.SIGHUP and ui.left_on() == []
    note = t.note("alone.md", "note\n")
    p = subprocess.Popen([str(bin_dir() / "glance"), str(note)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True, env=t.env(), start_new_session=True)
    try:
        err = p.communicate(timeout=PATIENCE)[1]
    except subprocess.TimeoutExpired:
        p.kill()
        p.communicate()
        return False
    return restored and p.returncode == 1 and "no terminal" in err


def clipboard_fails(t):
    """A pbcopy that ends without reading costs a message, not the unsaved text."""
    with Tui(t, "word " * 60000 + "\n") as ui:
        (ui.stubs.parent / "bin" / "pbcopy").write_text("#!/bin/sh\necho noise >&2\nexit 1\n")
        ui.keys("V", "G", "y")
        return ui.until(lambda u: u.bar == "clipboard unavailable") and "noise" not in ui.body


def picture_pipe(t):
    """A picture that is a pipe is left undrawn: reading it would never end."""
    with Tui(t, "start\n") as ui:
        os.mkfifo(ui.s.notes / "pipe.png")
        ui.write("n.md", "after\n\n![pic](pipe.png)\n")
        return ui.saw("pic") and ui.synced()


@scenario
def run(t):
    shown, moved = reader(t)
    t.check("RDR-MODES-1", shown)
    t.check("RDR-MODES-2", moved)
    opens, back = round_trip(t)
    t.check("RDR-MODES-3", opens)
    t.check("RDR-MODES-4", back)
    t.check("RDR-MODES-5", yanks(t))
    t.check("RDR-MODES-6", new_note(t))
    clean, refuses = ctrl_c(t)
    t.check("RDR-MODES-7", clean)
    t.check("RDR-MODES-8", refuses)
    t.check("RDR-MODES-9", resizing(t))
    t.check("RDR-MODES-10", selection_survives(t))
    t.check("RDR-MODES-11", resize_keeps_place(t))
    t.check("RDR-MODES-12", split_resize(t))
    t.check("RDR-MODES-13", terminal_gone(t))
    t.check("RDR-MODES-14", clipboard_fails(t))
    t.check("RDR-MODES-15", picture_pipe(t))
