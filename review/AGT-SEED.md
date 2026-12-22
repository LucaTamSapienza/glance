---
feature: AGT-SEED
intent: owner
---
# AGT-SEED review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I run it in a repository that has no memory, then hand the output to an agent and say nothing else. What I judge is whether the agent can finish: it fills the notes from the plan, the doctor goes clean, and afterwards I can ask the new memory a question and get a useful answer. I look first at what appeared, which should be one `memory/` folder and nothing else touched. I reject it at once if it overwrites a line I wrote, or if it invents knowledge about my project instead of leaving a marker. I don't care about the exact template wording, a configuration step, or having more note types than the ones we use ourselves.

Basis: memory/decisions.md 2026-07-10 (structure is not knowledge) and 2026-07-11 (rehearsal: seed, fill, doctor exit 0); README "Give a repo a brain"; STRATEGY.md.

## Checks

- AGT-SEED-1  Seeding a repository creates `memory/` with `MEMORY.md`, `status.md`, `decisions.md`, `lessons.md` and `history.md`, reports them as created, and names the `.git` marker.
- AGT-SEED-2  The JSON carries a fill plan, a `wire_snippet`, a `done_when` that names the doctor, and repo facts.
- AGT-SEED-3  Seeding again creates nothing, skips all five notes and leaves every note, the hand-edited one included, byte-identical to its state before the second seed. ("it overwrites a line I wrote")
- AGT-SEED-4  Right after seeding, `--doctor memory` exits 2 because the placeholders are flagged.
- AGT-SEED-5  After the placeholders are removed, `--doctor memory` exits 0. ("the doctor goes clean")
- AGT-SEED-6  Seeding a folder with no repository marker seeds it in place and reports `marker: null`; seeding a missing folder exits 1 with `ok:false`.
- AGT-SEED-7  A note that is a symlink, even one whose target is missing at the moment, is skipped and stays a link.
