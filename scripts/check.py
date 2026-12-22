#!/usr/bin/env python3
"""The one gate: run every check, never stop at the first failure, list them all.

Usage: python3 scripts/check.py [NAME ...]     (`make check`; no name: every check)

Each lint message names the fix. Known debt is in the ledgers below and may only
shrink: fixing an entry means deleting it, and adding one needs the owner's yes.
Python 3.9+, standard library only. The WebKit suite (`make test-ui`) needs a
graphical session and is not part of the gate.
"""
import json
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
MAX_LINES = 1000            # of one source file
GUIDE_WORDS = 1500          # of AGENTS.md, which every session loads

# Files over MAX_LINES, with the length they may not exceed.
OVERSIZED = {"tui.c": 2310}
# Static functions without the comment the conventions ask for.
UNCOMMENTED = {
    "context.c": {"by_score"}, "embed.c": {"lower"}, "fuzzy.c": {"cmp_ranked"},
    "image_size.c": {"be32", "le32"},
    "json.c": {"node", "parse_array", "parse_number", "parse_object", "parse_string", "parse_value"},
    "mcp.c": {"handle_initialize", "handle_tools_call", "handle_tools_list", "respond_error"},
    "seed.c": {"name_cmp"}, "theme.c": {"hexval", "theme_init"},
    "vault.c": {"ignore_text", "vfiles_push"},
}
# Libraries only these files may include, and where the work belongs instead.
FENCES = {
    "notcurses/": ({"tui.c"}, "draw in tui.c; the renderer and the agent layer never touch the terminal"),
    "md4c.h": ({"source.c", "render.c", "doc_html.c", "vault.c"},
               "read the Doc that render.c builds; add rendering features in render.c"),
}
# Only source.c parses a note; vault.c reads links and to-dos from the source as it is.
PARSERS = {"source.c", "vault.c"}
# The one test built with the sources: it needs a real WebKit window (make test-ui).
GUI_TEST = "tests/preview_ui_test.m"
C_FAMILY = {".c", ".h", ".m", ".mm", ".cc", ".cpp", ".hpp"}
REACHES_IN = re.compile(r"#\s*include\b.*|\bsrc/|\$\(?SRC\)?|\bcffi\b|CDLL\((?!None\))|\bLoadLibrary\b")
# A line of a commit message that credits anyone but the author.
CREDIT = re.compile(r"^\s*(co-authored-by:|claude-session:|\W*generated (with|by) .*(claude|codex|gpt|copilot)).*$", re.I | re.M)
DRIVER = ".agents/skills/verify-glance/drive.py"
FUNCTION = re.compile(r"^(static )?[A-Za-z_][\w \t*]*?\b(\w+)\([^;{]*(\{.*)?$")


def run(*cmd):
    """Run a command in the repository; returns (ok, its combined output)."""
    p = subprocess.run(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, errors="replace")
    return p.returncode == 0, p.stdout


def tail(output, lines=40):
    return ["(last %d lines)" % lines] * (output.count("\n") > lines) + output.strip().split("\n")[-lines:]


def sources():
    return sorted(p for p in SRC.iterdir() if p.suffix in (".c", ".h", ".m"))


def check_build():
    ok, out = run("make")
    return [] if ok else tail(out)


def check_warnings():
    """No compiler warnings, checked apart from the build, which skips files it has already compiled."""
    ok, out = run("make", "-k", "warnings")
    return [] if ok else [line for line in out.split("\n") if "error:" in line] or tail(out)


def check_tests():
    ok, out = run("make", "test")
    return [] if ok else tail(out)


def check_sanitizers():
    ok, out = run("make", "test", "SAN=1")
    return [] if ok else tail(out)


def check_tui():
    """The driver agents verify with still opens a note, moves, quits cleanly, and protects real notes."""
    ok, out = run(sys.executable, DRIVER, "--size", "80x24",
                  "--vault", "testdata/vault", "index.md", "j", "@screen", ":q<enter>")
    good = ok and "READER  index.md" in out and "Ln 2/" in out and "quit with status 0; terminal left clean" in out
    bad = [] if good else ["the TUI driver did not see a working Reader:"] + tail(out)
    with tempfile.TemporaryDirectory() as tmp:      # a save through this link would reach the real note
        vault, note = Path(tmp, "vault"), Path(tmp, "real", "note.md")
        vault.mkdir()
        note.parent.mkdir()
        note.write_text("# Real\n")
        (vault / "linked").symlink_to(note.parent)
        ok, out = run(sys.executable, DRIVER, "--vault", str(vault), "linked/note.md", "i", "X", "<esc>", ":wq<enter>")
        if ok or "links outside itself" not in out or note.read_text() != "# Real\n":
            bad += ["the TUI driver accepted a vault that links outside itself:"] + tail(out)
    return bad


def check_memory():
    """memory/ passes glance's own doctor."""
    ok, out = run("./glance", "--doctor", "memory/")
    try:
        report = json.loads(out)
    except ValueError:
        return tail(out)
    if ok and report["summary"]["clean"]:
        return []
    return ["memory/%s: %s; distill or rewrite it (protocol: memory/MEMORY.md)"
            % (n["note"], ", ".join(n["flags"] + ["dangling [[%s]]" % d for d in n["dangling"]]))
            for n in report["notes"] if n["flags"] or n["dangling"]] or tail(out)


def check_guide():
    """AGENTS.md stays short, and what it and the architecture page name exists."""
    bad = []
    text = (ROOT / "AGENTS.md").read_text(encoding="utf-8")
    words = len(text.split())
    if words > GUIDE_WORDS:
        bad.append("AGENTS.md has %d words, over %d: every session pays for them. Move detail to docs/ "
                   "and leave a pointer." % (words, GUIDE_WORDS))
    arch = ROOT / "docs" / "ARCHITECTURE.md"
    for page in (ROOT / "AGENTS.md", arch):
        body = page.read_text(encoding="utf-8")
        named = re.findall(r"`([\w.-]+(?:/[\w.-]+)+/?)`", body)
        linked = [t.split("#")[0] for t in re.findall(r"\]\((?!https?:|#)([^)\s]+)\)", body)]
        for path, base in [(n, ROOT) for n in named] + [(t, page.parent) for t in linked]:
            if not (base / path).exists():
                bad.append("%s names %s, which does not exist; fix or remove it" % (page.relative_to(ROOT), path))
    listed = arch.read_text(encoding="utf-8")
    for p in sources():
        if p.suffix != ".h" and not re.search(r"\b%s\b" % re.escape(p.name), listed):
            bad.append("docs/ARCHITECTURE.md does not list src/%s; add its one-line purpose" % p.name)
    return bad


def check_fences():
    """Only the layer that owns a library includes it, and only one place parses notes."""
    bad = []
    for p in sources():
        for n, line in enumerate(p.read_text(encoding="utf-8").split("\n"), 1):
            for header, (allowed, instead) in FENCES.items():
                if re.match(r"\s*#\s*include\s*[<\"]%s" % re.escape(header), line) and p.name not in allowed:
                    bad.append("src/%s:%d includes %s; %s" % (p.name, n, header, instead))
            if re.search(r"\bmd_parse\s*\(", line) and p.name not in PARSERS:
                bad.append("src/%s:%d parses a note by itself; use source_parse, so it is read one way" % (p.name, n))
    return bad


def check_endtoend():
    """No test compiles, links or includes the code it tests: each drives a built binary."""
    ok, out = run("git", "ls-files", "--cached", "--others", "--exclude-standard")
    if not ok:
        return tail(out)
    why = "tests are end-to-end only; drive a built binary from tests/e2e instead"
    bad = []
    for name in sorted(n for n in out.splitlines() if n != GUI_TEST and (ROOT / n).is_file()):
        path = Path(name)
        if path.suffix in C_FAMILY and ("tests" in path.parts or re.search(r"(^|_)tests?(_|$)", path.stem)):
            bad.append("%s: %s" % (name, why))
        elif path.parts[0] == "tests":
            text = (ROOT / name).read_text(encoding="utf-8", errors="replace")
            bad += ["%s:%d reaches into src/ (%s); %s" % (name, n, m.group().strip(), why)
                    for n, line in enumerate(text.split("\n"), 1) for m in [REACHES_IN.search(line)] if m]
    recipes = (ROOT / "Makefile").read_text(encoding="utf-8").replace("\\\n", " ").split("\n")
    bad += ["Makefile builds a test from source (%s); %s" % (line.strip()[:60], why) for line in recipes
            if line.startswith("\t") and re.search(r"\btests/\S+\.\w+", line.replace(GUI_TEST, "")) and "$(CC)" in line]
    return bad


def check_sizes():
    bad = []
    lengths = {p.name: p.read_text(encoding="utf-8").count("\n") for p in sources()}
    for name, n in lengths.items():
        limit = OVERSIZED.get(name, MAX_LINES)
        if n > limit:
            bad.append("src/%s has %d lines, over %d; move a self-contained part to its own file" % (name, n, limit))
        elif name in OVERSIZED and n < limit:
            bad.append("src/%s shrank to %d lines; %s in scripts/check.py" % (
                name, n, "delete its OVERSIZED entry" if n <= MAX_LINES else "lower its OVERSIZED limit"))
    bad += ["OVERSIZED lists %s, which is gone; delete the entry" % n for n in OVERSIZED if n not in lengths]
    return bad


def uncommented(path):
    """Static functions of a C file that no comment precedes, as (line, name). A run
    of one-line functions shares the comment above it."""
    lines = path.read_text(encoding="utf-8").split("\n")
    for i, line in enumerate(lines):
        m = FUNCTION.match(line)
        if not m or not m.group(1):
            continue
        end = next((j for j in range(i, len(lines)) if "{" in lines[j] or ";" in lines[j]), i)
        prototype = "{" not in lines[end] or ";" in lines[end].split("{")[0]
        above = i - 1
        while line.rstrip().endswith("}") and FUNCTION.match(lines[above]) and lines[above].rstrip().endswith("}"):
            above -= 1
        if not prototype and not lines[above].rstrip().endswith("*/"):
            yield i + 1, m.group(2)


def check_comments():
    """Every static function carries its comment (exported ones have it in the header)."""
    bad = []
    for p in sources():
        if p.suffix != ".c":
            continue
        known, found = UNCOMMENTED.get(p.name, set()), dict((n, l) for l, n in uncommented(p))
        bad += ["src/%s:%d %s() has no comment; say in English what it does, just above it" % (p.name, found[n], n)
                for n in found if n not in known]
        bad += ["src/%s: %s() is commented or gone; delete it from UNCOMMENTED in scripts/check.py" % (p.name, n)
                for n in sorted(known) if n not in found]
    return bad


def check_commits():
    """Commits not yet on main credit the author only."""
    ok, out = run("git", "log", "--no-merges", "--format=%h%x09%s%n%b%x00", "origin/main..HEAD")
    if not ok:
        return ["cannot compare with origin/main; fetch it first: git fetch origin main"]
    return ["commit %s credits an assistant or a co-author (%s); amend it out"
            % (entry.strip().split("\n")[0].replace("\t", " "), m.group().strip())
            for entry in out.split("\0") for m in [CREDIT.search(entry)] if m]


FIRST = {"build": check_build}      # the others need its binaries
CHECKS = {"warnings": check_warnings, "tests": check_tests, "sanitizers": check_sanitizers, "tui": check_tui,
          "memory": check_memory, "guide": check_guide, "fences": check_fences, "endtoend": check_endtoend, "sizes": check_sizes,
          "comments": check_comments, "commits": check_commits}


def timed(item):
    name, fn = item
    start = time.time()
    try:
        bad = fn()
    except Exception as e:          # a broken check is a failure, not a crash of the gate
        bad = ["the check itself failed: %s: %s" % (type(e).__name__, e)]
    return name, bad, time.time() - start


def main(names):
    unknown = [n for n in names if n not in FIRST and n not in CHECKS]
    if unknown:
        print("unknown check %s; choose from: %s" % (", ".join(unknown), " ".join([*FIRST, *CHECKS])))
        return 2
    results = [timed(i) for i in FIRST.items() if not names or i[0] in names]
    with ThreadPoolExecutor(max_workers=4) as pool:
        results += pool.map(timed, [i for i in CHECKS.items() if not names or i[0] in names])
    for name, bad, took in results:
        print("%s %-11s %.1fs" % ("FAIL" if bad else "ok  ", name, took))
        for line in bad:
            print("     " + line)
    failed = [name for name, bad, _ in results if bad]
    print("check: %d of %d failed%s" % (len(failed), len(results), ": " + " ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
