"""Drive the built TUI in a pseudo-terminal from an end-to-end scenario.

The terminal emulator is the one agents verify with, .agents/skills/verify-glance/
drive.py. A scenario sends keys and waits for what the screen must show, never for a
fixed time, so it is as fast as glance and does not depend on the machine. A wait
that never comes true ends after PATIENCE seconds and reads as a failed check.
"""
import ctypes
import fcntl
import importlib.util
import os
import re
import struct
import subprocess
import termios
import time
from types import SimpleNamespace

from e2e import ROOT, bin_dir

PATIENCE = float(os.environ.get("GLANCE_TUI_PATIENCE", 6))
# glance takes a key as the answer to a conflict only after this long without typing.
ANSWER_PAUSE = 0.35

_spec = importlib.util.spec_from_file_location("drive", ROOT / ".agents/skills/verify-glance/drive.py")
drive = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(drive)

_ptsname = ctypes.CDLL(None).ptsname           # os.ptsname needs Python 3.13
_ptsname.argtypes, _ptsname.restype = [ctypes.c_int], ctypes.c_char_p


def no_terminal():
    """Why the system gives no pseudo-terminal, or None where it does."""
    try:
        for fd in os.openpty():
            os.close(fd)
    except OSError as e:
        return e


def scenario(run):
    """Wrap a scenario's run(t): where the system has no pseudo-terminal, say so and
    record its checks as skipped instead of failing."""
    def wrapped(t):
        missing = no_terminal()
        if missing:
            print("SKIPPED %s: no pseudo-terminal here (%s), nothing was checked" % (t.feature, missing))
            note = (ROOT / "review" / (t.feature + ".md")).read_text(encoding="utf-8")
            for cid in re.findall(r"^- (%s-\d+)  " % t.feature, note, re.M):
                t.check(cid, True, "skipped")
            return
        run(t)
    return wrapped


class Tui:
    """glance open on `start` in a scratch copy of `files` (name -> text or bytes), or in
    the folder of another session, `beside`. `at_first_paint(self)` runs as soon as glance
    has painted anything, while it is still starting."""

    def __init__(self, t, files, start=None, size=(80, 24), config=None, theme=None, background="dark",
                 beside=None, at_first_paint=None):
        if not isinstance(files, dict):
            files, start = {"n.md": files}, "n.md"
        self.start = start
        base = t.dir / ("tui%d" % len(list(t.dir.glob("tui*"))))
        for name, text in files.items():
            path = base / "vault" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode() if isinstance(text, str) else text)
        (base / "vault").mkdir(parents=True, exist_ok=True)
        self.s = drive.Session(SimpleNamespace(
            vault=str(base / "vault"), file=start, bin=str(bin_dir() / "glance"), size=size,
            config=config, theme=theme, background=background,
            beside=beside and beside.s), base / "run")
        self.home, self.stubs = base / "run" / "home", self.s.stubs
        end = time.time() + PATIENCE
        while at_first_paint and not "".join(self.lines).strip() and time.time() < end:
            self.s.read(0.01)
        if at_first_paint:
            at_first_paint(self)
        elif not self.until(lambda u: "READER" in u.bar or "r: restore" in u.bar):
            raise RuntimeError("glance painted no Reader:\n" + "\n".join(self.lines))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.s.close()

    # ---- what a person does ------------------------------------------------

    def keys(self, *steps):
        """Send drive.py steps (`j`, `<esc>`, `:w<enter>`) one after the other. After an
        Escape wait until glance has read it and seen nothing follow: glued to the next
        key it would mean Alt."""
        for step in steps:
            for data in drive.encode(step):
                self.s.send(data)
                if data == b"\x1b":
                    self.taken()
                    self.pump(0.005)
        return self

    def taken(self):
        """Wait until glance has read every byte sent to its terminal."""
        end = time.time() + PATIENCE
        while time.time() < end and self.quit_status() is None:
            self.s.read(0.005)
            tty = os.open(_ptsname(self.s.fd), os.O_RDWR | os.O_NOCTTY)
            unread = struct.unpack("i", fcntl.ioctl(tty, termios.FIONREAD, b"\0" * 4))[0]
            os.close(tty)
            if not unread:
                return

    def waiting(self):
        """Wait until glance has painted all it had to and sleeps until the next key. A pause
        that means something to glance is counted from here, however slow the machine is."""
        end = time.time() + PATIENCE
        while time.time() < end and self.quit_status() is None:
            state = subprocess.run(["ps", "-o", "stat=", "-p", str(self.s.pid)], capture_output=True).stdout
            if not self.s.read(0.005) and state.startswith(b"S"):
                return

    def paste(self, text):
        """Send text the way a terminal pastes it: as fast as glance takes it."""
        data = text.replace("\n", "\r").encode()
        os.set_blocking(self.s.fd, False)
        end = time.time() + PATIENCE
        while data and time.time() < end:
            try:
                data = data[os.write(self.s.fd, data[:4096]):]
            except BlockingIOError:
                self.pump(0.01)
        os.set_blocking(self.s.fd, True)
        return self

    def resize(self, cols, rows):
        self.s.resize(cols, rows)
        return self

    def write(self, name, text):
        """Another program replaces a file atomically."""
        path = self.s.notes / name
        tmp = path.with_name(path.name + ".tmp")
        tmp.write_bytes(text.encode() if isinstance(text, str) else text)
        tmp.replace(path)
        return self

    # ---- what a person sees ------------------------------------------------

    def pump(self, seconds):
        """Paint what glance writes during `seconds`."""
        end = time.time() + seconds
        while time.time() < end:
            if self.s.read(max(0.0, end - time.time())) is None:
                break

    def until(self, seen, patience=PATIENCE):
        """Wait until seen(self) is true of a finished frame; False if it never is."""
        end = time.time() + patience
        while True:
            while self.s.read(0.01):
                pass
            if seen(self):
                return True
            if time.time() > end or self.quit_status() is not None:
                return bool(seen(self))

    def synced(self):
        """Wait until glance, in the Reader, has handled every key sent so far."""
        self.sent = getattr(self, "sent", 0) + 1
        self.keys(":sync%d<enter>" % self.sent)
        return self.until(lambda u: "not a command: :sync%d" % self.sent in u.bar)

    @property
    def lines(self):
        return self.s.screen.text()

    @property
    def bar(self):
        return self.lines[-1]

    @property
    def body(self):
        return "\n".join(self.lines[:-1])

    def saw(self, text, **kw):
        """Wait for text anywhere on the screen."""
        return self.until(lambda u: text in "\n".join(u.lines), **kw)

    def spans(self, color=None):
        """Text drawn on a background colour, as (row, first column, last column, bg, text)."""
        return [(y, a, b, bg, text) for y, a, b, _, bg, text in self.s.screen.styles()
                if y < self.s.screen.rows - 1 and color in (None, bg)]

    @property
    def cursor(self):
        """The terminal cursor of Insert and Split, as (column, row)."""
        return self.s.screen.x, self.s.screen.y

    def line_number(self):
        """The Reader's `Ln N`, or None while the bar shows something else."""
        m = re.search(r"Ln (\d+)", self.bar)
        return int(m[1]) if m else None

    # ---- what is left afterwards -------------------------------------------

    def file(self, name=None):
        path = self.s.notes / (name or self.start)
        return path.read_bytes().decode("utf-8", "replace") if path.exists() else None

    def saved(self, text, name=None):
        """Wait until the file holds exactly `text`."""
        return self.until(lambda u: u.file(name) == text)

    def stub(self, name):
        """What reached a stand-in program: `clipboard` or `opened`; None if nothing did."""
        path = self.stubs / name
        return path.read_text(encoding="utf-8") if path.exists() else None

    def quit_status(self):
        """glance's exit status, or None while it runs (negative: killed by a signal)."""
        self.s.reap(0)
        return self.s.status

    def quits(self):
        """Wait for glance to end; its exit status, or None if it stays open."""
        end = time.time() + PATIENCE
        while time.time() < end and self.quit_status() is None:
            self.s.read(0.01)
        while self.s.read(0):
            pass
        return self.s.status

    def left_on(self):
        return self.s.screen.left_on()
