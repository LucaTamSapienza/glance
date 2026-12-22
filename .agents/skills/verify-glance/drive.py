#!/usr/bin/env python3
"""Drive glance's TUI in a pseudo-terminal and print what it paints.

  drive.py [options] FILE [STEP ...]

FILE is copied to a scratch folder (with --vault DIR, DIR is copied and FILE is
relative to it), HOME is empty, and pbcopy, open and osascript are stand-ins that
only record their input: a run never touches the real note, config, clipboard or
browser, unless it follows a link that leads out of the scratch folder and saves
there. Python standard library only.

Each STEP is sent, then the driver waits for the screen to go quiet:
  text            typed as is: j  /kiwi  ':w'
  <key>           <esc> <enter> <tab> <bs> <space> <up> <down> <left> <right>
                  <pgup> <pgdn> <del> <home> <end> <c-X> <a-X> (X also an arrow) <wheel-up> <wheel-down>
                  (keys and text mix in one step: '/kiwi<enter>')
  @screen         print the screen now (the final screen is always printed)
  @styles         print every span drawn on a background colour, with its columns
  @size:WxH       resize the terminal
  @sh:COMMAND     run COMMAND in the scratch folder, as another program would
  @wait:SECONDS   wait longer (at most 10)

After the last step it prints the screen, the files the run changed, anything
sent to the clipboard or browser, and, if glance quit, its exit status and the
state it left the terminal in. Exit status: 0 when every step ran and glance quit
with 0 (or is still running), 1 when it did not, 2 for a bad argument.
"""
import argparse
import codecs
import difflib
import fcntl
import os
import pty
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
KEYS = {"esc": "\x1b", "enter": "\r", "tab": "\t", "bs": "\x7f", "space": " ", "lt": "<",
        "up": "\x1b[A", "down": "\x1b[B", "right": "\x1b[C", "left": "\x1b[D",
        "del": "\x1b[3~", "home": "\x1b[H", "end": "\x1b[F", "pgup": "\x1b[5~", "pgdn": "\x1b[6~",
        "wheel-up": "\x1b[<64;5;5M", "wheel-down": "\x1b[<65;5;5M"}
# A step waits up to REACT seconds for the first output, then ends once QUIET
# seconds pass without more, or at LIMIT.
REACT, QUIET, LIMIT = 0.8, 0.15, 3.0
BLANK = (" ", None, None)
# Private modes that must be off once glance has quit.
MODES = {"1049": "alternate screen", "1000": "mouse", "1002": "mouse", "1003": "mouse",
         "1006": "mouse", "2004": "bracketed paste", "2026": "synchronized output"}


def usage_error(message):
    print("drive.py: %s (see --help)" % message, file=sys.stderr)
    sys.exit(2)


def encode(step):
    """Split one step into the byte strings to send, one per named key."""
    out = []
    for part in re.split(r"(<[a-zA-Z][^<>]*>)", step):
        name = part[1:-1].lower() if re.fullmatch(r"<[a-zA-Z][^<>]*>", part) else None
        if name is None:
            out += [part.encode()] if part else []
        elif name in KEYS:
            out.append(KEYS[name].encode())
        elif re.fullmatch(r"[ac]-(up|down|left|right)", name):
            out.append(b"\x1b[1;%c%c" % (b"3" if name[0] == "a" else b"5", ord(KEYS[name[2:]][-1])))
        elif re.fullmatch(r"c-[a-z]", name):
            out.append(bytes([ord(name[2]) & 0x1F]))
        elif re.fullmatch(r"a-.", name):
            out.append(b"\x1b" + name[2].encode())
        else:
            usage_error("unknown key %s" % part)
    return out


class Screen:
    """The part of an xterm that glance uses: a grid of (text, fg, bg) cells. Wide
    characters fill a cell and an empty stub, so a list index is a column. Widths
    come from Python's Unicode data, not from glance, so the two can disagree."""

    TOKEN = re.compile(
        r"\x1b\[(?P<args>[0-9;:?<>=!]*)(?P<inter>[ $'\"*]*)(?P<final>[@-~])"
        r"|\x1b\](?P<osc>[^\x07\x1b]*)(?:\x07|\x1b\\)"
        r"|\x1b[P_^X](?P<dcs>[^\x1b]*)\x1b\\"
        r"|\x1b[()*+].|\x1b[^\[\]P_^X()*+]"
        r"|(?P<char>[^\x1b])", re.S)

    def __init__(self, cols, rows, dark, reply):
        self.dark, self.reply = dark, reply
        self.pending, self.modes = "", {}
        self.kitty, self.modify_keys = [0], 0   # kitty flags, innermost last; xterm modifyOtherKeys
        self.fg = self.bg = None
        self.reverse, self.last = False, " "
        self.resize(cols, rows)

    def resize(self, cols, rows):
        self.cols, self.rows, self.x, self.y = cols, rows, 0, 0
        self.grid = [[BLANK] * cols for _ in range(rows)]

    def feed(self, text):
        self.pending += text
        pos = 0
        while pos < len(self.pending):
            m = self.TOKEN.match(self.pending, pos)
            if not m:
                break                     # an escape sequence still arriving
            pos = m.end()
            if m["char"]:
                self.put(m["char"])
            elif m["final"]:
                self.csi(m["args"], m["inter"], m["final"])
            elif m["osc"] in ("10;?", "11;?"):
                light = (m["osc"] == "11;?") != self.dark
                self.reply("\x1b]%s;rgb:%s\x1b\\" % (m["osc"][:2], "/".join(["ffff" if light else "0000"] * 3)))
        self.pending = self.pending[pos:]

    def put(self, ch):
        if ch == "\r":
            self.x = 0
        elif ch == "\n":
            self.y = min(self.y + 1, self.rows - 1)
        elif ch == "\b":
            self.x = max(self.x - 1, 0)
        elif ch >= " ":
            self.draw(ch)

    def draw(self, ch):
        prev = self.x - 1
        while prev > 0 and self.grid[self.y][prev][0] == "":
            prev -= 1
        before = self.grid[self.y][prev][0] if prev >= 0 else ""
        joins = (unicodedata.category(ch) in ("Mn", "Me", "Cf") or "\U0001F3FB" <= ch <= "\U0001F3FF"
                 or before.endswith("\u200d"))
        if joins and before.strip():
            _, fg, bg = self.grid[self.y][prev]
            self.grid[self.y][prev] = (before + ch, fg, bg)
            if ch == "\ufe0f" and self.x - prev == 1 and self.x < self.cols:
                self.grid[self.y][self.x] = ("", fg, bg)
                self.x += 1
            return
        width = 2 if unicodedata.east_asian_width(ch) in "WF" else 1
        if self.x + width > self.cols:
            return
        fg, bg = (self.bg, self.fg) if self.reverse else (self.fg, self.bg)
        row = self.grid[self.y]
        if row[self.x][0] == "" and self.x:
            row[self.x - 1] = (" ",) + row[self.x - 1][1:]     # overwrote half a wide glyph
        row[self.x] = (ch, fg, bg)
        if width == 2:
            row[self.x + 1] = ("", fg, bg)
        self.x += width
        if self.x < self.cols and row[self.x][0] == "":
            row[self.x] = (" ",) + row[self.x][1:]
        self.last = ch

    def csi(self, args, inter, final):
        nums = [int(n) if n.isdigit() else 0 for n in args.lstrip("?<>=!").split(";")]
        n = max(nums[0], 1)
        if final in "Hf":
            self.y = min(n, self.rows) - 1
            self.x = min(max(nums[1] if len(nums) > 1 else 1, 1), self.cols) - 1
        elif final == "G":
            self.x = min(n, self.cols) - 1
        elif final == "d":
            self.y = min(n, self.rows) - 1
        elif final == "A":
            self.y = max(self.y - n, 0)
        elif final == "B":
            self.y = min(self.y + n, self.rows - 1)
        elif final == "C":
            self.x = min(self.x + n, self.cols - 1)
        elif final == "D":
            self.x = max(self.x - n, 0)
        elif final == "b":
            for _ in range(n):
                self.draw(self.last)
        elif final in "XKJ":
            self.erase(final, n, nums[0])
        elif final == "m" and not args.startswith(">"):
            self.sgr(args)
        elif final in "hl" and args.startswith("?"):
            for mode in args[1:].split(";"):
                self.modes[mode] = final == "h"
        elif final == "m" and args.startswith(">4"):
            self.modify_keys = nums[1] if len(nums) > 1 else 0
        elif final == "u" and args == "?":
            self.reply("\x1b[?%du" % self.kitty[-1])
        elif final == "u" and args[:1] == ">":
            self.kitty.append(nums[0])
        elif final == "u" and args[:1] == "<":
            self.kitty = self.kitty[:-n] or [0]
        elif final == "u" and args[:1] == "=":
            how = nums[1] if len(nums) > 1 else 1
            self.kitty[-1] = {2: self.kitty[-1] | nums[0], 3: self.kitty[-1] & ~nums[0]}.get(how, nums[0])
        elif final == "c" and args in ("", "0"):
            self.reply("\x1b[?62;22c")
        elif final == "n" and args == "6":
            self.reply("\x1b[%d;%dR" % (self.y + 1, self.x + 1))

    def erase(self, final, n, mode):
        cell = (" ", None, self.bg)
        if final == "J" and mode in (2, 3):
            self.grid = [[cell] * self.cols for _ in range(self.rows)]
            return
        start, end = self.x, self.cols
        if final == "X":
            end = min(self.x + n, self.cols)
        elif mode == 1:
            start, end = 0, self.x + 1
        elif mode == 2:
            start = 0
        self.grid[self.y][start:end] = [cell] * (end - start)
        if final == "J":
            for y in (range(self.y) if mode == 1 else range(self.y + 1, self.rows)):
                self.grid[y] = [cell] * self.cols

    def sgr(self, args):
        p = [int(n) if n.isdigit() else 0 for n in re.split("[;:]", args)]
        i = 0
        while i < len(p):
            c = p[i]
            if c == 0:
                self.fg = self.bg = None
                self.reverse = False
            elif c in (7, 27):
                self.reverse = c == 7
            elif c in (38, 48):
                if p[i + 1:i + 2] == [2]:
                    color, i = "#%02x%02x%02x" % tuple((p[i + 2:i + 5] + [0, 0, 0])[:3]), i + 4
                else:
                    color, i = "color%d" % (p[i + 2] if i + 2 < len(p) else 0), i + 2
                self.fg, self.bg = (color, self.bg) if c == 38 else (self.fg, color)
            elif 30 <= c <= 37 or 90 <= c <= 97:
                self.fg = "color%d" % (c - 30 if c < 90 else c - 82)
            elif 40 <= c <= 47 or 100 <= c <= 107:
                self.bg = "color%d" % (c - 40 if c < 100 else c - 92)
            elif c == 39:
                self.fg = None
            elif c == 49:
                self.bg = None
            i += 1

    def text(self):
        return ["".join(c[0] for c in row).rstrip() for row in self.grid]

    def styles(self):
        """Spans on a background colour: (row, first column, last column, fg, bg, text)."""
        out = []
        for y, row in enumerate(self.grid):
            x = 0
            while x < self.cols:
                start, look = x, row[x][1:]
                while x < self.cols and row[x][1:] == look:
                    x += 1
                if look[1]:
                    out.append((y, start, x - 1, look[0], look[1], "".join(c[0] for c in row[start:x])))
        return out

    def left_on(self):
        """What a finished program failed to restore."""
        left = sorted({name for mode, name in MODES.items() if self.modes.get(mode)})
        if self.modes.get("25") is False:
            left.append("hidden cursor")
        if len(self.kitty) > 1 or self.kitty[0]:
            left.append("kitty keyboard protocol")
        if self.modify_keys:
            left.append("modifyOtherKeys")
        return left


def inside(path, folder):
    """Whether path, symlinks followed, stays in folder."""
    return folder.resolve() in (path.resolve(), *path.resolve().parents)


class Session:
    """glance running in a pty over a scratch copy of the note or vault."""

    def __init__(self, opts, scratch):
        self.scratch = scratch
        self.notes, self.stubs = scratch / "notes", scratch / "stubs"
        home, bins = scratch / "home", scratch / "bin"
        for d in (home / ".config" / "glance", bins, self.stubs):
            d.mkdir(parents=True)
        if getattr(opts, "beside", None):        # a second glance on another session's notes
            self.notes = opts.beside.notes
        elif opts.vault:
            shutil.copytree(opts.vault, self.notes, symlinks=True)
            for link in self.notes.rglob("*"):
                if link.is_symlink() and not inside(link, self.notes):
                    usage_error("the vault links outside itself (%s): a save there would reach the real file. "
                                "Copy the notes you need to a folder without that link"
                                % link.relative_to(self.notes))
            if not inside(self.notes / opts.file, self.notes):
                usage_error("%s is outside the vault; FILE is relative to --vault" % opts.file)
        else:
            self.notes.mkdir()
            if Path(opts.file).exists():
                shutil.copy(opts.file, self.notes)
        # Without a marker glance would look for the vault root above the scratch folder.
        (self.notes / ".obsidian").mkdir(exist_ok=True)
        if opts.config:
            (home / ".config" / "glance" / "config").write_text(opts.config.replace("\\n", "\n") + "\n")
        for name, body in (("pbcopy", 'cat > "$D/clipboard"'), ("open", 'echo "$*" >> "$D/opened"'),
                           ("xdg-open", 'echo "$*" >> "$D/opened"'), ("osascript", "exit 1")):
            stub = bins / name
            stub.write_text('#!/bin/sh\nD="%s"\n%s\n' % (self.stubs, body))
            stub.chmod(0o755)
        self.before = self.snapshot()
        self.state = opts.beside.state if getattr(opts, "beside", None) else scratch / "state"   # drafts
        self.env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
                        XDG_STATE_HOME=str(self.state),
                        PATH="%s:%s" % (bins, os.environ["PATH"]), TERM="xterm-256color",
                        COLORTERM="truecolor", LANG="en_US.UTF-8", LC_ALL="en_US.UTF-8")
        for name in ("GLANCE_KEYBOARD", "TERM_PROGRAM", "TERM_PROGRAM_VERSION", "COLUMNS", "LINES"):
            self.env.pop(name, None)
        name = opts.file if opts.vault else Path(opts.file).name
        argv = [str(Path(opts.bin).resolve())] + (["--theme", opts.theme] if opts.theme else []) + [name]
        cols, rows = opts.size
        self.status = None
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
            os.chdir(self.notes)
            # A background job starts with SIGINT ignored, and exec would pass that on.
            for sig in (signal.SIGINT, signal.SIGQUIT, signal.SIGTSTP, signal.SIGPIPE):
                signal.signal(sig, signal.SIG_DFL)
            os.execve(argv[0], argv, self.env)
        self.screen = Screen(cols, rows, opts.background == "dark", self.send)
        self.decoder = codecs.getincrementaldecoder("utf-8")("replace")

    def snapshot(self):
        return {str(p.relative_to(self.notes)): (p.read_bytes(), p.stat().st_mode & 0o777)
                for p in sorted(self.notes.rglob("*")) if p.is_file() and ".git" not in p.parts}

    def send(self, data):
        try:
            os.write(self.fd, data.encode() if isinstance(data, str) else data)
        except OSError:
            pass                          # glance has already quit

    def read(self, wait):
        """Paint whatever glance writes within `wait` seconds: True if it wrote, False
        if it stayed silent, None once it has closed the terminal."""
        if not select.select([self.fd], [], [], wait)[0]:
            return False
        try:
            data = os.read(self.fd, 65536)
        except OSError:
            data = b""
        self.screen.feed(self.decoder.decode(data))
        return True if data else None

    def settle(self, react=REACT, quiet=QUIET, limit=LIMIT):
        """Read output until glance has reacted and gone quiet (see REACT)."""
        start = last = time.time()
        closed = heard = False
        while time.time() - last < (quiet if heard else react) and time.time() - start < limit:
            wrote = self.read(0.02)
            if wrote is None:
                closed = True
                break
            if wrote:
                last, heard = time.time(), True
        self.reap(1.0 if closed else 0)

    def reap(self, limit):
        """Record the exit status if glance has quit, allowing `limit` seconds for it."""
        start = time.time()
        while self.status is None:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                self.status = os.waitstatus_to_exitcode(status)
            elif time.time() - start >= limit:
                break
            else:
                time.sleep(0.01)

    def resize(self, cols, rows):
        self.screen.resize(cols, rows)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))

    def close(self):
        """Stop glance: one left without a terminal would spin at 100% CPU."""
        if self.status is None:
            try:
                os.kill(self.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        os.close(self.fd)                 # first: glance may wait for its output to be read
        if self.status is None:
            try:
                os.waitpid(self.pid, 0)
            except ChildProcessError:
                pass


def print_screen(session, title):
    s = session.screen
    print("--- %s (%dx%d)" % (title, s.cols, s.rows))
    lines = s.text()
    while lines and not lines[-1]:
        lines.pop()
    for y, line in enumerate(lines):
        print("%3d %s" % (y, line))


def print_styles(session):
    print("--- styles (row, columns, colours, text)")
    for y, a, b, fg, bg, text in session.screen.styles():
        print("%3d %d-%d %s on %s %r" % (y, a, b, fg or "default", bg, text))


def print_effects(session):
    after = session.snapshot()
    print("--- files")
    changed = False
    for name in sorted(set(session.before) | set(after)):
        old, new = session.before.get(name), after.get(name)
        if old == new:
            continue
        changed = True
        what = "created" if old is None else "deleted" if new is None else "changed"
        print("%s %s%s" % (what, name, " (mode %o)" % new[1] if new else ""))
        a, b = ((v[0].decode("utf-8", "replace").splitlines() if v else []) for v in (old, new))
        for line in list(difflib.unified_diff(a, b, lineterm="", n=0))[2:42]:
            print("    " + line)
    if not changed:
        print("unchanged")
    for name in ("clipboard", "opened"):
        path = session.stubs / name
        if path.exists():
            print("--- %s\n%s" % (name, path.read_text(encoding="utf-8", errors="replace")))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--bin", default=str(ROOT / "glance"), help="glance binary (default: the one `make` built)")
    p.add_argument("--vault", help="copy this folder; FILE is relative to it")
    p.add_argument("--size", default="100x30", help="terminal size, COLSxROWS (default 100x30)")
    p.add_argument("--theme", help="passed to glance --theme")
    p.add_argument("--config", help="contents of ~/.config/glance/config (\\n separates lines)")
    p.add_argument("--background", choices=("dark", "light"), default="dark", help="what the terminal reports")
    p.add_argument("file", metavar="FILE")
    p.add_argument("steps", metavar="STEP", nargs="*")
    opts = p.parse_intermixed_args()

    def size(text):
        m = re.fullmatch(r"(\d+)x(\d+)", text)
        if not m or not (10 <= int(m[1]) <= 500 and 4 <= int(m[2]) <= 200):
            usage_error("bad size %r, expected COLSxROWS" % text)
        return int(m[1]), int(m[2])

    opts.size = size(opts.size)
    if not os.access(opts.bin, os.X_OK):
        usage_error("%s is not built; run make" % opts.bin)
    if opts.vault and not Path(opts.vault).is_dir():
        usage_error("no such vault folder: %s" % opts.vault)
    plan = []                             # parse every step before starting anything
    for step in opts.steps:
        kind, _, arg = step.partition(":")
        if step in ("@screen", "@styles"):
            plan.append((step, None))
        elif kind == "@size":
            plan.append((kind, size(arg)))
        elif kind == "@sh" and arg:
            plan.append((kind, arg))
        elif kind == "@wait" and re.fullmatch(r"\d+(\.\d+)?", arg):
            plan.append((kind, min(float(arg), 10.0)))
        elif re.match(r"@[a-z]", step):
            usage_error("unknown step %s" % step)
        else:
            plan.append(("keys", (step, encode(step))))

    with tempfile.TemporaryDirectory(prefix="glance-drive-") as tmp:
        session = Session(opts, Path(tmp).resolve())
        try:
            skipped = False
            session.settle(react=5, quiet=0.4, limit=6)
            if session.status is None and not any(session.screen.text()):
                print("drive.py: glance painted nothing within 5 seconds", file=sys.stderr)
                return 1
            for kind, arg in plan:
                if kind == "keys":
                    for data in arg[1]:
                        if session.status is not None:
                            print("drive.py: glance quit before the end of step %r" % arg[0], file=sys.stderr)
                            skipped = True
                            break
                        session.send(data)
                        session.settle()
                    if skipped:
                        break
                elif kind == "@screen":
                    print_screen(session, "screen")
                elif kind == "@styles":
                    print_styles(session)
                elif kind == "@size":
                    session.resize(*arg)
                    session.settle(quiet=0.3)
                elif kind == "@sh":
                    subprocess.run(arg, shell=True, cwd=str(session.notes), env=session.env, check=False)
                    session.settle(react=2, quiet=0.4)
                elif kind == "@wait":
                    session.settle(react=arg, quiet=arg, limit=arg)
            if session.status is None:
                print_screen(session, "final screen")
            print_effects(session)
            if session.status is None:
                print("--- glance still running (stopped by the driver)")
                return 0
            print("--- glance quit with status %d; terminal left %s"
                  % (session.status, ", ".join(session.screen.left_on()) + " on"
                     if session.screen.left_on() else "clean"))
            return 1 if skipped or session.status != 0 else 0
        finally:
            session.close()


if __name__ == "__main__":
    sys.exit(main())
