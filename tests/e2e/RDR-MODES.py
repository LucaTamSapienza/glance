"""RDR-MODES: Reader, Insert and Split, selection, resizing, and leaving glance."""
import os
import signal
import subprocess

from e2e import bin_dir
from tui import ANSWER_PAUSE, PATIENCE, Tui, scenario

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
        ui.keys("/para20<enter>", "<esc>", "j", "j").synced()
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
            ui.keys("/p25 first<enter>", "<esc>").synced()
            ui.keys("h").until(lambda u: u.line_number())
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


OFFER = "r: restore"


def close_terminal(ui):
    """The window is closed: nobody holds the other side of the terminal any more."""
    os.close(ui.s.fd)
    ui.s.fd = os.open(os.devnull, os.O_RDWR)
    ui.s.reap(PATIENCE)
    return ui.quit_status() is not None


def hang_up(ui):
    os.kill(ui.s.pid, signal.SIGHUP)
    return ui.quits() == -signal.SIGHUP


def crash(ui):
    """Killed outright, once a draft had the time to be written."""
    def kept():
        return any(ui.s.state.rglob("*.md"))
    ui.until(lambda u: kept(), patience=3)
    os.kill(ui.s.pid, signal.SIGKILL)
    return ui.quits() == -signal.SIGKILL


def left_unsaved(t, end, mode="i"):
    """A session that ended by `end` with `mine ` typed and not saved."""
    with Tui(t, "start\n") as ui:
        ui.keys(mode, "mine ").until(lambda u: "mine start" in u.body)
        assert end(ui), "glance did not end"
        assert ui.file() == "start\n", "the note was written"
        return ui


def answer(ui, key):
    """Answer the question about a draft, as somebody who has read it."""
    offered = ui.until(lambda u: OFFER in u.bar)
    ui.pump(ANSWER_PAUSE)
    ui.keys(key)
    return offered


def text_survives(t):
    good = True
    for end, mode in ((close_terminal, "i"), (hang_up, "e"), (crash, "i")):
        old = left_unsaved(t, end, mode)
        with Tui(t, {}, "n.md", beside=old) as ui:
            good = good and answer(ui, "r") and ui.until(lambda u: "mine start" in u.body and "restored" in u.bar)
            ui.keys("l")
            good = good and ui.until(lambda u: "n.md *" in u.bar) and ui.file() == "start\n"
            ui.keys("u")
            good = good and ui.until(lambda u: "mine" not in u.body)
            ui.keys("<c-r>").until(lambda u: "mine start" in u.body)
            ui.keys(":wq<enter>")
            good = good and ui.quits() == 0 and ui.file() == "mine start\n"
        with Tui(t, {}, "n.md", beside=old) as ui:             # and it is over
            good = good and ui.synced() and not any(ui.s.state.rglob("*.md"))
    return good


def reached_by_link(t):
    """The question comes for every note opened, not only the first."""
    with Tui(t, {"n.md": "start\n", "a.md": "[[n]]\n"}, "n.md") as old:
        old.keys("i", "mine ").until(lambda u: "mine start" in u.body)
        hang_up(old)
        with Tui(t, {}, "a.md", beside=old) as ui:
            quiet = ui.synced() and OFFER not in ui.bar
            ui.keys("<enter>")
            return quiet and answer(ui, "r") and ui.until(lambda u: "mine start" in u.body)


def never_saved(t):
    """A note that was not on disk yet."""
    with Tui(t, {}, "new.md") as old:
        old.keys("i", "first words").until(lambda u: "first words" in u.body)
        hang_up(old)
        with Tui(t, {}, "new.md", beside=old) as ui:
            back = answer(ui, "r") and ui.until(lambda u: "first words" in u.body) and ui.file() is None
            ui.keys(":w<enter>")
            return back and ui.saved("first words")


def drafts_end(t):
    """Discarded, put off, saved, and left on purpose."""
    old = left_unsaved(t, hang_up)
    with Tui(t, {}, "n.md", beside=old) as ui:                 # other keys and Esc decide nothing
        ui.until(lambda u: OFFER in u.bar)
        ui.keys("l").until(lambda u: OFFER in u.bar)
        ui.keys("i")
        later = ui.until(lambda u: "INSERT" in u.bar)
        ui.keys("<esc>", ":q<enter>")
        later = later and ui.quits() == 0
    with Tui(t, {}, "n.md", beside=old) as ui:
        ui.until(lambda u: OFFER in u.bar)
        ui.keys("<esc>")
        later = later and ui.until(lambda u: OFFER not in u.bar)
        ui.keys(":q<enter>")
        later = later and ui.quits() == 0
    with Tui(t, {}, "n.md", beside=old) as ui:
        later = later and answer(ui, "d") and ui.until(lambda u: "discarded" in u.bar) and "mine" not in ui.body
        ui.keys("<c-r>")
        later = later and ui.until(lambda u: "mine start" in u.body)
        ui.keys("u", ":q<enter>")
        later = later and ui.quits() == 0
    with Tui(t, {}, "n.md", beside=old) as ui:
        gone = ui.synced() and OFFER not in ui.bar and not any(ui.s.state.rglob("*.md"))
    for steps in (("<c-s>", "<esc>", ":q<enter>"), ("<esc>", ":q!<enter>"), ("<c-z>", "<esc>", ":q<enter>")):
        with Tui(t, "start\n") as ui:
            ui.keys("i", "mine ").until(lambda u: any(u.s.state.rglob("*.md")), patience=3)
            wrote = any(ui.s.state.rglob("*.md"))
            ui.keys(*steps)
            gone = gone and wrote and ui.quits() == 0 and not any(ui.s.state.rglob("*.md"))
    return later and gone


def draft_is_private(t):
    with Tui(t, "start\n") as ui:
        ui.keys("i", "mine ").until(lambda u: any(u.s.state.rglob("*.md")), patience=3)
        drafts = list(ui.s.state.rglob("*.md"))
        mine = (len(drafts) == 1 and drafts[0].read_text() == "mine start\n" and drafts[0].stat().st_mode & 0o077 == 0
                and drafts[0].parent.stat().st_mode & 0o077 == 0
                and [p.name for p in ui.s.notes.iterdir() if p.is_file()] == ["n.md"])
        with Tui(t, {}, "n.md", beside=ui) as other:           # it is not lost: its session is here
            return mine and other.synced() and OFFER not in other.bar


def draft_follows(t):
    """The draft is of the note on the screen, also after a fast save and a link, once a full
    or missing disk is back, and when the note was opened by a link whose file has gone."""
    def texts(ui):
        return [p.read_text() for p in ui.s.state.rglob("*.md")]
    with Tui(t, {"n.md": "[other](o.md)\n", "o.md": "other\n"}, "n.md") as ui:
        ui.keys("i", "X").until(lambda u: texts(u), patience=3)
        ui.keys("<esc>").until(lambda u: "READER" in u.bar)
        ui.keys(":w<enter><enter>iY").until(lambda u: "Yother" in u.body)
        good = ui.until(lambda u: texts(u) == ["Yother\n"], patience=3)
    with Tui(t, "start\n") as ui:
        ui.s.state.write_text("in the way")
        ui.keys("i", "mine ")
        good = good and ui.until(lambda u: "can't keep a draft" in u.bar, patience=3)
        ui.s.state.unlink()
        good = good and hang_up(ui) and texts(ui) == ["mine start\n"]
    with Tui(t, {"a.md": "start\n"}, "a.md") as host:
        (host.s.notes / "link.md").symlink_to("a.md")
        with Tui(t, {}, "link.md", beside=host) as old:
            old.keys("i", "mine ").until(lambda u: "mine start" in u.body)
            (host.s.notes / "a.md").unlink()
            old.until(lambda u: "deleted" in u.bar)
            hang_up(old)
        with Tui(t, {}, "link.md", beside=host) as ui:
            return good and ui.until(lambda u: OFFER in u.bar)


def last_moment(t):
    """What happened to the file just before the end, and to the note before the answer."""
    def end_after(ui, change):
        os.kill(ui.s.pid, signal.SIGSTOP)
        change()
        os.kill(ui.s.pid, signal.SIGHUP)
        os.kill(ui.s.pid, signal.SIGCONT)
        return ui.quits() == -signal.SIGHUP
    with Tui(t, "only copy\n") as old:
        good = end_after(old, (old.s.notes / "n.md").unlink)
    with Tui(t, {}, "n.md", beside=old) as ui:
        good = good and answer(ui, "r") and ui.until(lambda u: "only copy" in u.body)
    with Tui(t, {"a.md": "start\n", "b.md": "start\n"}, "a.md") as host:
        link = host.s.notes / "link.md"
        link.symlink_to("a.md")

        def move():
            link.unlink()
            link.symlink_to("b.md")
        with Tui(t, {}, "link.md", beside=host) as old:
            old.keys("i", "mine ").until(lambda u: any(u.s.state.rglob("*.md")), patience=3)
            good = good and end_after(old, move)
        with Tui(t, {}, "link.md", beside=host) as ui:
            good = good and ui.until(lambda u: OFFER in u.bar)
    old = left_unsaved(t, hang_up)
    with Tui(t, {}, "n.md", beside=old) as ui:
        ui.until(lambda u: OFFER in u.bar)
        ui.write("n.md", "mine start\n")
        ui.until(lambda u: "mine start" in u.body)
        ui.pump(ANSWER_PAUSE)
        ui.keys("d").until(lambda u: "the draft" in u.bar or "discarded" in u.bar)
        ui.keys(":q<enter>")
        return good and "mine start" in ui.body and ui.quits() == 0 and not any(ui.s.state.rglob("*.md"))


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
    t.check("RDR-MODES-16", text_survives(t) and reached_by_link(t) and never_saved(t))
    t.check("RDR-MODES-17", drafts_end(t))
    t.check("RDR-MODES-18", draft_is_private(t))
    t.check("RDR-MODES-19", draft_follows(t))
    t.check("RDR-MODES-20", last_moment(t))
