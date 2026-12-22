#!/usr/bin/env python3
"""Run glance's end-to-end scenarios and lint their trace to the review notes.

Usage: tests/e2e/run.py [FEATURE ...]     (no argument: every scenario)

Python 3.9+, standard library only. Each scenario file tests/e2e/<FEATURE>.py
defines run(t); it runs in its own temporary folder, in parallel with the rest.
Exit status is non-zero on any failed check, any lint error, or a crashed
scenario. Notes the owner has not confirmed (`intent:` other than `owner`) and
checks marked [gap] (wanted, not true yet) only print a warning.
"""
import faulthandler
import importlib.util
import re
import sys
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import e2e  # noqa: E402

ROOT = e2e.ROOT
STUCK = 300          # seconds after which a run that hangs ends, printing where each thread is
SECTION = re.compile(r"^## ([A-Z]+-[A-Z]+)\b", re.M)
CHECK = re.compile(r"^- ([A-Z]+-[A-Z]+-\d+)(?: \[(manual|ui|gap)\])?", re.M)
QUOTE = re.compile(r'^- ([A-Z]+-[A-Z]+-\d+)\b.*\("(.+)"\)[ \t]*$', re.M)


def prose(text):
    """Markdown with fenced code blocks removed, so examples never count as
    structure. A fence closes on the opener's character at least as long as the
    opener, or at the end of the file."""
    out, fence = [], None
    for line in text.split("\n"):
        m = re.match(r"^ {0,3}(`{3,}|~{3,})", line)
        if fence is None:
            if m:
                fence = m.group(1)
            else:
                out.append(line)
        elif m and m.group(1)[0] == fence[0] and len(m.group(1)) >= len(fence) \
                and not line.strip().strip(fence[0]):
            fence = None
    return "\n".join(out)


def read_map(errors):
    """Feature IDs declared as `## ID` sections in feature/MAP.md (each once)."""
    ids = SECTION.findall(prose((ROOT / "feature" / "MAP.md").read_text(encoding="utf-8")))
    for fid in sorted({i for i in ids if ids.count(i) > 1}):
        errors.append("%s: declared more than once in feature/MAP.md" % fid)
    return list(dict.fromkeys(ids))


def checks_section(text):
    """The body of a note's `## Checks` heading, up to the next `## ` heading."""
    m = re.search(r"^## Checks[ \t]*$(.*?)(?=^## |\Z)", prose(text), re.M | re.S)
    return m.group(1) if m else ""


def flat(text):
    """Text on one line and in lower case, to compare a quote with its source."""
    return " ".join(text.split()).lower()


def judgment(text):
    """The body of a note's `## How I judge it` heading, where check quotes come from."""
    m = re.search(r"^## How I judge it[ \t]*$(.*?)(?=^## |\Z)", prose(text), re.M | re.S)
    return m.group(1) if m else ""


def read_notes(features, errors):
    """Parse review/<ID>.md: its checks (id -> kind) and its intent marker."""
    notes = {}
    for fid in features:
        path = ROOT / "review" / (fid + ".md")
        if not path.exists():
            errors.append("%s: feature/MAP.md has a section but review/%s.md is missing" % (fid, fid))
            continue
        text = path.read_text(encoding="utf-8")
        intent = re.search(r"^intent:\s*(\S+)", text, re.M)
        checks = {}
        for cid, kind in CHECK.findall(checks_section(text)):
            if cid in checks:
                errors.append("%s: check %s is listed twice" % (fid, cid))
            if not cid.startswith(fid + "-"):
                errors.append("%s: check %s does not belong to this feature" % (fid, cid))
            checks[cid] = kind or "auto"
        listing = checks_section(text)
        first = CHECK.search(listing)
        for line in listing[first.start():].split("\n") if first else []:
            if line.strip() and not CHECK.match(line):
                errors.append("%s: \"%s\" follows a check but is not one; keep each check on one line, "
                              "or its quote is not verified" % (fid, line.strip()[:40]))
        for cid, quote in QUOTE.findall(checks_section(text)):
            if flat(quote) not in flat(judgment(text)):
                errors.append("%s: quotes \"%s\", which *How I judge it* no longer says; update the check" % (cid, quote))
        if not checks:
            errors.append("%s: review note lists no checks" % fid)
        notes[fid] = {"checks": checks, "intent": intent.group(1) if intent else "missing"}
    return notes


def run_scenario(fid):
    spec = importlib.util.spec_from_file_location("scenario_" + fid.replace("-", "_"), HERE / (fid + ".py"))
    mod = importlib.util.module_from_spec(spec)
    t = e2e.Scenario(fid)
    start = time.time()
    crash = None
    try:
        spec.loader.exec_module(mod)
        mod.run(t)
    except (Exception, SystemExit):     # a scenario that exits must not end the run as a success
        crash = traceback.format_exc()
    finally:
        t.close()
    return fid, t.checks, crash, time.time() - start


def main(argv):
    errors, warnings = [], []
    features = read_map(errors)
    notes = read_notes(features, errors)
    automated = {f: [c for c, k in n["checks"].items() if k == "auto"] for f, n in notes.items()}
    wanted = argv or [f for f in features if automated.get(f)]

    for fid in features:
        has_file = (HERE / (fid + ".py")).exists()
        if automated.get(fid) and not has_file:
            errors.append("%s: has automated checks but tests/e2e/%s.py is missing" % (fid, fid))
        if has_file and not automated.get(fid):
            errors.append("%s: tests/e2e/%s.py exists but the note lists no automated check" % (fid, fid))
    for path in HERE.glob("[A-Z]*-*.py"):
        if path.stem not in features:
            errors.append("%s: scenario file has no section in feature/MAP.md" % path.name)
    unconfirmed = [fid for fid, n in notes.items() if n["intent"] != "owner"]
    if unconfirmed:
        warnings.append("%d of %d review notes are not confirmed by the owner (intent: owner): %s"
                        % (len(unconfirmed), len(notes), " ".join(unconfirmed)))
    gaps = [cid for n in notes.values() for cid, kind in n["checks"].items() if kind == "gap"]
    if gaps:
        warnings.append("%d checks are gaps, wanted but not true yet: %s" % (len(gaps), " ".join(gaps)))

    for bad in [w for w in wanted if w not in features]:
        errors.append("%s: not a feature in feature/MAP.md" % bad)
    wanted = [w for w in wanted if w in features and (HERE / (w + ".py")).exists()]

    faulthandler.dump_traceback_later(STUCK, exit=True)
    start = time.time()
    failed = 0
    with ThreadPoolExecutor(max_workers=8) as pool:
        for fid, checks, crash, took in pool.map(run_scenario, wanted):
            declared = notes.get(fid, {"checks": {}})["checks"]
            bad = []
            if crash:
                bad.append("crashed:\n" + crash)
            for cid, (ok, detail) in sorted(checks.items()):
                if cid not in declared:
                    bad.append("%s: asserted but not listed in review/%s.md" % (cid, fid))
                elif declared[cid] != "auto":
                    bad.append("%s: is a [%s] check, so no scenario may assert it" % (cid, declared[cid]))
                elif not ok:
                    bad.append("%s: FAILED %s" % (cid, detail))
            if not crash:
                for cid, kind in declared.items():
                    if kind == "auto" and cid not in checks:
                        bad.append("%s: listed in review/%s.md but the scenario never asserts it" % (cid, fid))
            n = sum(1 for ok, _ in checks.values() if ok)
            print("%s %-12s %2d/%d checks  %.2fs" % ("FAIL" if bad else "ok  ", fid, n, len(checks), took))
            for line in bad:
                print("     " + line.replace("\n", "\n     "))
            failed += bool(bad)

    faulthandler.cancel_dump_traceback_later()
    for w in warnings:
        print("warning: " + w)
    for e in errors:
        print("lint error: " + e)
    print("e2e: %d scenario(s), %d failed, %d lint error(s), %.2fs"
          % (len(wanted), failed, len(errors), time.time() - start))
    return 1 if failed or errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
