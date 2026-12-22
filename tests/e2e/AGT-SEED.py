"""AGT-SEED: scaffold a memory vault and finish it until the doctor is clean."""
import re


def run(t):
    repo = t.dir / "repo"
    t.note("repo/README.md", "# Proj\n")
    (repo / ".git").mkdir()
    r = t.glance("--seed", repo)
    out = r.json()
    names = ["MEMORY.md", "status.md", "decisions.md", "lessons.md", "history.md"]
    t.check("AGT-SEED-1", r.code == 0 and out["ok"] is True and out["marker"] == ".git"
            and all((repo / "memory" / n).is_file() for n in names)
            and sorted(out["created"]) == sorted("memory/" + n for n in names))

    t.check("AGT-SEED-2", len(out["plan"]) >= 4 and "wire_snippet" in out
            and "glance --doctor memory" in out.get("done_when", "")
            and out["facts"]["repo"] == "repo")

    status = repo / "memory" / "status.md"
    status.write_bytes(status.read_bytes() + b"\nmy own line\n")
    before = {n: (repo / "memory" / n).read_bytes() for n in names}
    r = t.glance("--seed", repo)
    again = r.json()
    t.check("AGT-SEED-3", again["created"] == [] and len(again["skipped"]) == 5
            and b"my own line" in before["status.md"]
            and all((repo / "memory" / n).read_bytes() == before[n] for n in names))

    # The seeded TODO(seed) markers are the fill checklist: the doctor flags them
    # until they are replaced, then exits 0.
    mem = repo / "memory"
    t.check("AGT-SEED-4", t.glance("--doctor", mem, code=None).code == 2)
    for n in names:
        p = mem / n
        text = p.read_text()
        p.write_text("\n".join(l for l in text.split("\n") if "TODO(seed)" not in l)
                     + "\n")
    t.check("AGT-SEED-5", t.glance("--doctor", mem, code=None).code == 0)

    bare = t.dir / "bare"
    bare.mkdir()
    out = t.glance("--seed", bare).json()
    r = t.glance("--seed", t.dir / "missing-folder", code=None)
    t.check("AGT-SEED-6", out["ok"] is True and out["marker"] is None
            and (bare / "memory" / "MEMORY.md").is_file()
            and r.code == 1 and r.json()["ok"] is False)

    linked = t.dir / "linked"
    (linked / "memory").mkdir(parents=True)
    (linked / "memory" / "status.md").symlink_to("../elsewhere/status.md")
    out = t.glance("--seed", linked).json()
    t.check("AGT-SEED-7", (linked / "memory" / "status.md").is_symlink() and out["skipped"] == ["memory/status.md"])
