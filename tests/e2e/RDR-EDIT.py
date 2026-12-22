"""RDR-EDIT: typing in Insert and Split, saving, and what ends up in the file."""
import random

from tui import Tui, scenario


def edit(t, text, mode="i", **kw):
    """glance with an editor open on `text`."""
    ui = Tui(t, text, **kw)
    ui.keys(mode).until(lambda u: "Esc reader" in u.bar or "SPLIT" in u.bar or "INSERT" in u.bar)
    return ui


def result(t, text, *steps, **kw):
    """The file after these steps in Insert and Ctrl-S."""
    with edit(t, text, **kw) as ui:
        ui.keys(*steps, "<c-s>").until(lambda u: "written" in u.bar)
        return ui.file()


def wrapping(t):
    words = "lorem ipsum dolor sit amet consectetur adipiscing elit"
    with edit(t, "\n", size=(24, 12)) as ui:
        ui.keys(words)
        rows = [words[i:i + 24].rstrip() for i in range(0, len(words), 24)]
        return ui.until(lambda u: u.lines[:3] == rows and u.cursor == (len(words) % 24, 2))


def split_preview(t):
    with edit(t, "\n", "e") as ui:
        ui.keys("# He")
        first = ui.until(lambda u: " He" in u.lines[0].partition("│")[2])
        ui.keys("y")
        return first and ui.until(lambda u: " Hey" in u.lines[0].partition("│")[2])


def write_and_quit(t):
    with edit(t, "note\n") as ui:
        ui.keys("A ", "<esc>", ":w<enter>")
        written = ui.saved("A note\n") and ui.quit_status() is None
        ui.keys(":q<enter>")
        written = written and ui.quits() == 0
    for command, want in ((":wq", "B note\n"), (":x", "B note\n"), (":q!", "note\n")):
        with edit(t, "note\n") as ui:
            ui.keys("B ", "<esc>", command + "<enter>")
            written = written and ui.quits() == 0 and ui.file() == want
    return written


def refuses(t):
    with edit(t, "note\n") as ui:
        ui.keys("A", "<esc>", ":q<enter>")
        return ui.until(lambda u: "unsaved changes" in u.bar) and ui.quit_status() is None and ui.file() == "note\n"


def clean_save(t):
    with edit(t, "note\n") as ui:
        path = ui.s.notes / "n.md"
        path.chmod(0o640)
        ui.keys("A", "<c-s>")
        return (ui.saved("Anote\n") and path.stat().st_mode & 0o777 == 0o640
                and [p.name for p in ui.s.notes.iterdir() if p.is_file()] == ["n.md"])


def word_motion(t):
    line = "one two.three àéì_x\n"
    right = result(t, line, "<a-right>", "1", "<c-right>", "2", "<a-right>", "3", "<c-right>", "4")
    left = result(t, line, "<c-e>", "<a-left>", "1", "<c-left>", "<c-left>", "2", "<c-a>", "3")
    return right == "one1 two2.three3 àéì_x4\n" and left == "3one two.2three 1àéì_x\n"


def saves_in_both(t):
    good = True
    for mode in "ie":
        with edit(t, "note\n", mode) as ui:
            ui.keys("A", "<c-s>")
            good = good and ui.saved("Anote\n")
            ui.keys("<esc>", ":q<enter>")
            good = good and ui.quits() == 0
    return good


def pasted_whole(t, mode):
    """A paste several times larger than the terminal library's event queue arrives whole."""
    rnd = random.Random(7)
    text = "".join(rnd.choice("abcdefghij klmnop\n") for _ in range(40000))
    with edit(t, "end\n", mode) as ui:
        ui.paste(text).keys("<c-s>")
        return ui.saved(text + "end\n")


def crlf(t):
    typed = result(t, b"one\r\ntwo\r\n", "<c-e>", "X", "<enter>", "Y", "<down>", "<c-a>", "<bs>", "-")
    last = result(t, b"one\r\ntwo", "<down>", "<c-e>", "<enter>", "three")
    mixed = result(t, b"a\r\nb\nc\r\n", "Z")
    return typed == "oneX\r\nY-two\r\n" and last == "one\r\ntwo\r\nthree" and mixed == "Za\r\nb\nc\r\n"


def tall_line(t):
    good = True
    for mode in "ie":
        with edit(t, "word " * 500 + "\nafter\n", mode, size=(60, 12)) as ui:
            ui.keys("<c-e>", "THEEND")
            good = good and ui.until(lambda u: "THEEND" in u.body) and ui.cursor[1] < 11
            ui.keys("<down>")
            good = good and ui.until(lambda u: "after" in u.body)
            ui.keys("<up>", "<c-a>")
            good = good and ui.until(lambda u: u.cursor == (0, 0) and u.lines[0].startswith("word"))
    return good


def cursor_column(t):
    """Typing `|` at the end of each line puts it right after the text, cursor after it."""
    good = True
    for line, at in (("a\tb\tc", (17, 0)), ("漢字漢字x", (9, 0)), ("ok 👍🏽 y", (7, 0)),
                     ("e\u0301a\u0300", (2, 0)), ("字" * 15, (10, 1)), ("x" + "字" * 10, (2, 1))):
        with edit(t, line + "\n", size=(20, 8)) as ui:
            ui.keys("<c-e>")
            here = ui.until(lambda u: u.cursor == at)
            ui.keys("|")
            good = good and here and ui.until(lambda u: u.s.screen.grid[at[1]][at[0]][0] == "|"
                                              and u.cursor == (at[0] + 1, at[1]))
    return good


def odd_bytes(t):
    with edit(t, b"perch\xe9 no \xe8 bello\nab\0cd\n") as ui:
        shown = ui.until(lambda u: u.lines[0] == "perch\ufffd no \ufffd bello" and u.lines[1] == "ab\ufffdcd")
        ui.keys(*["<right>"] * 7, "X", "<c-s>").until(lambda u: "written" in u.bar)
        return shown and (ui.s.notes / "n.md").read_bytes() == b"perch\xe9 Xno \xe8 bello\nab\0cd\n"


def paste_image(t):
    """Ctrl-V: nothing to paste is said; an image lands beside the note, with its reference."""
    with edit(t, "note\n") as ui:
        none = ui.keys("<c-v>").until(lambda u: "no image in clipboard" in u.bar)
        stub = ui.stubs.parent / "bin" / "osascript"        # a clipboard holding a PNG
        stub.write_text('#!/bin/sh\ncase "$*" in *"clipboard info"*) echo "«class PNGf», 9";;\n'
                        '*) for last; do :; done; printf PNGDATA > "$last";; esac\n')
        ui.keys("<c-v>").until(lambda u: "pasted image" in u.bar)
        ui.keys("<c-s>")
        return (none and ui.saved("![](n_media/image-1.png)note\n")
                and ui.file("n_media/image-1.png") == "PNGDATA")


class Model:
    """What the editor's keys do to a list of lines, written from the documentation."""

    def __init__(self, text):
        self.lines, self.y, self.x, self.goal = text.split("\n"), 0, 0, None

    def key(self, k):
        line, vertical = self.lines[self.y], k in ("<up>", "<down>")
        if vertical and self.goal is None:
            self.goal = self.x
        if k == "<enter>":
            self.lines[self.y:self.y + 1] = [line[:self.x], line[self.x:]]
            self.y, self.x = self.y + 1, 0
        elif k in ("<bs>", "<left>") and self.x == 0:
            if self.y:
                self.y -= 1
                self.x = len(self.lines[self.y])
                if k == "<bs>":
                    self.lines[self.y] += self.lines.pop(self.y + 1)
        elif k == "<bs>":
            self.lines[self.y] = line[:self.x - 1] + line[self.x:]
            self.x -= 1
        elif k == "<left>":
            self.x -= 1
        elif k == "<right>":
            if self.x < len(line):
                self.x += 1
            elif self.y + 1 < len(self.lines):
                self.y, self.x = self.y + 1, 0
        elif vertical:
            y = self.y + (1 if k == "<down>" else -1)
            if 0 <= y < len(self.lines):
                self.y, self.x = y, min(self.goal, len(self.lines[y]))
        elif k == "<c-a>":
            self.x = 0
        elif k == "<c-e>":
            self.x = len(line)
        elif k in "])}" and line[self.x:self.x + 1] == k:
            self.x += 1
        else:
            text = "    " if k == "<tab>" else k
            self.lines[self.y] = line[:self.x] + text + {"[": "]", "(": ")", "{": "}"}.get(k, "") + line[self.x:]
            self.x += len(text)
        if not vertical:
            self.goal = None


def random_keys(t, seed, mode, size):
    rnd = random.Random(seed)
    start = "# Title\n\nsome text, àèì 漢字 👍 [link](x)\n\n" + "long words " * 30 + "\n- item\n"
    moves = ["<enter>", "<bs>", "<bs>", "<left>", "<right>", "<up>", "<down>", "<c-a>", "<c-e>", "<tab>"]
    model = Model(start)
    steps = [rnd.choice(moves) if rnd.random() < 0.5 else rnd.choice("abc xyz.#*`[](){}é漢👍") for _ in range(400)]
    for k in steps:
        model.key(k)
    with edit(t, start, mode, size=size) as ui:
        ui.keys("".join(steps), "<c-s>")
        want = "\n".join(model.lines)
        same = ui.saved(want)
        if mode == "e" or size[0] < 60:                    # the bar has no room for `Ln, Col`
            return same
        ui.keys("<c-t>")                                   # only clears the `written` message
        return same and ui.until(lambda u: "Ln %d, Col %d " % (model.y + 1, model.x + 1) in u.bar)


@scenario
def run(t):
    t.check("RDR-EDIT-1", wrapping(t))
    t.check("RDR-EDIT-2", result(t, "", "f(a[1]) {`x` ```") == "f(a[1]) {`x` ```}")
    t.check("RDR-EDIT-3", split_preview(t))
    t.check("RDR-EDIT-4", write_and_quit(t))
    t.check("RDR-EDIT-5", refuses(t))
    t.check("RDR-EDIT-6", clean_save(t))
    t.check("RDR-EDIT-7", word_motion(t))
    t.check("RDR-EDIT-8", saves_in_both(t))
    t.check("RDR-EDIT-9", pasted_whole(t, "i") and pasted_whole(t, "e"))
    t.check("RDR-EDIT-10", crlf(t))
    t.check("RDR-EDIT-11", tall_line(t))
    t.check("RDR-EDIT-12", cursor_column(t))
    t.check("RDR-EDIT-13", odd_bytes(t))
    t.check("RDR-EDIT-14", all(random_keys(t, *run) for run in
                               ((1, "i", (80, 24)), (2, "e", (100, 30)), (3, "i", (20, 5)), (4, "e", (13, 4)))))
    t.check("RDR-EDIT-15", paste_image(t))
