"""Helpers for glance's end-to-end scenarios.

A scenario drives a built binary as a subprocess and asserts only what a person
or agent can observe: stdout, exit status and files on disk. Each assertion is
tied to a check ID written in review/<FEATURE>.md.
"""
import json
import os
import re
import subprocess
import tempfile
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ANSI = re.compile(r"\x1b\[[0-9;]*m")
SANITIZER_REPORT = re.compile(r"^\S+:\d+:\d+: runtime error: |^==\d+==ERROR: \w*Sanitizer|^SUMMARY: \w*Sanitizer", re.M)


def bin_dir():
    """Directory holding the glance binaries under test (build/san/ for SAN=1)."""
    return Path(os.environ.get("GLANCE_BIN_DIR", ROOT))


def plain(text):
    """Strip SGR colour codes so a test can read what a terminal would show."""
    return ANSI.sub("", text)


class Result:
    def __init__(self, proc):
        self.code = proc.returncode
        self.out = proc.stdout
        self.err = proc.stderr

    def json(self):
        return json.loads(self.out)


class File:
    def __init__(self, path):
        self.path = Path(path)

    def __str__(self):
        return str(self.path)

    def read(self):
        return self.path.read_bytes().decode("utf-8")

    @property
    def mode(self):
        return self.path.stat().st_mode & 0o777


class Scenario:
    """One scenario's workspace and its recorded check results."""

    def __init__(self, feature):
        self.feature = feature
        self._tmp = tempfile.TemporaryDirectory(prefix="glance-e2e-%s-" % feature)
        self.dir = Path(self._tmp.name).resolve()
        self.home = self.dir / "home"
        self.home.mkdir()
        self.checks = {}

    def close(self):
        self._tmp.cleanup()

    def env(self):
        env = dict(os.environ)
        env.update(HOME=str(self.home), XDG_CONFIG_HOME=str(self.home / ".config"),
                   XDG_STATE_HOME=str(self.home / ".local/state"),
                   NO_COLOR="", TERM="xterm-256color")
        return env

    def note(self, name, text, mode=None):
        """Write a Markdown file under the scenario folder and return it."""
        path = self.dir / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        if mode is not None:
            path.chmod(mode)
        return File(path)

    def run(self, binary, *args, stdin=None, timeout=20, code=0, cwd=None):
        """Run a binary and return its Result. A child that prints a sanitizer
        report, or exits other than `code`, aborts the scenario, so partial output
        from a crashed child can never satisfy a check. `code=None` accepts any
        exit status for a check that asserts the exit code itself, by ID."""
        data = stdin.encode("utf-8") if isinstance(stdin, str) else stdin
        proc = subprocess.run([str(bin_dir() / binary), *map(str, args)], input=data, capture_output=True,
                              timeout=timeout, cwd=str(cwd or self.dir), env=self.env())
        # Decoded here: text mode would turn a stray carriage return into a newline and hide it.
        proc.stdout, proc.stderr = proc.stdout.decode("utf-8"), proc.stderr.decode("utf-8", "replace")
        label = "%s %s" % (binary, " ".join(map(str, args)))
        if SANITIZER_REPORT.search(proc.stderr):
            raise RuntimeError("sanitizer report from `%s`:\n%s" % (label, proc.stderr[-2000:]))
        if code is not None and proc.returncode != code:
            raise RuntimeError("`%s` exited %s, expected %s:\n%s"
                               % (label, proc.returncode, code, proc.stderr[-2000:]))
        return Result(proc)

    def glance(self, *args, stdin=None, code=0):
        return self.run("glance", *args, stdin=stdin, code=code)

    def render(self, *args, stdin=None, code=0):
        return self.run("glance-render", *args, stdin=stdin, code=code)

    def mcp(self, *requests, code=0, root=None):
        """Send raw lines (dicts are JSON-encoded) to `glance mcp`, with `--root` when it
        is given; return the parsed response lines and the process result."""
        lines = [r if isinstance(r, str) else json.dumps(r) for r in requests]
        res = self.glance("mcp", *(["--root", root] if root else []), stdin="\n".join(lines) + "\n", code=code)
        replies = []
        for line in res.out.splitlines():
            replies.append(json.loads(line))
        return replies, res

    def context(self, question, vault, *options, **run):
        """Ask --context for its JSON answer; without --json it prints the overview."""
        return self.glance("--context", question, vault, *options, "--json", **run)

    def overview(self, **arguments):
        """The text of one vault_context answer, and whether it is flagged as an error."""
        replies, _ = self.mcp({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                               "params": {"name": "vault_context", "arguments": arguments}})
        result = replies[0]["result"]
        return result["content"][0]["text"], result["isError"]

    def tool(self, name, **arguments):
        """Call one MCP tool and return its decoded JSON payload."""
        replies, _ = self.mcp({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                               "params": {"name": name, "arguments": arguments}})
        result = replies[0]["result"]
        return json.loads(result["content"][0]["text"]), result

    def check(self, check_id, condition, detail=""):
        """Record the outcome of one review check; the first report wins."""
        if check_id in self.checks:
            raise RuntimeError("check %s reported twice" % check_id)
        self.checks[check_id] = (bool(condition), detail)


SGR_SPAN = re.compile(r"\x1b\[([0-9;]*)m([^\x1b]*)")


def spans(text):
    """Split ANSI output into (sgr parameters, text) pairs, dropping empty text."""
    return [(p, s) for p, s in SGR_SPAN.findall(text) if s]


def style_of(text, word):
    """SGR parameters of the first span whose text is exactly `word`, else None."""
    for params, s in spans(text):
        if s == word:
            return params
    return None


def columns(text):
    """Terminal columns of a line without emoji sequences: two for a wide character, none for a mark."""
    return sum(0 if unicodedata.combining(c) else 2 if unicodedata.east_asian_width(c) in "WF" else 1 for c in text)


def png(width, height):
    """A valid all-black RGB PNG of the given pixel size."""
    import struct
    import zlib
    raw = b"".join(b"\0" + b"\0\0\0" * width for _ in range(height))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
