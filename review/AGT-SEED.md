---
feature: AGT-SEED
intent: agent-draft
---
# AGT-SEED review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I point `glance --seed` at a fresh repository and look at what appears: a `memory/` folder with the index and the four notes, nothing outside it, and a JSON plan that tells an agent what to fill in and how to know it is done. I run it a second time on a vault I have already started: it must add nothing and overwrite nothing. Finally I follow the plan like an agent would, replacing the placeholder markers, and `glance --doctor memory` must go from flagging them to exiting 0. In a folder with no repository marker it seeds that folder and says it found no marker; pointed at a folder that does not exist it must fail rather than create one.

## Checks

- AGT-SEED-1  Seeding a repository creates `memory/` with `MEMORY.md`, `status.md`, `decisions.md`, `lessons.md` and `history.md`, reports them as created, and names the `.git` marker. ("the index and the four notes")
- AGT-SEED-2  The JSON carries a fill plan, a `wire_snippet`, a `done_when` that names the doctor, and repo facts.
- AGT-SEED-3  Seeding again creates nothing, skips all five notes and leaves every note, the hand-edited one included, byte-identical to its state before the second seed. ("add nothing and overwrite nothing")
- AGT-SEED-4  Right after seeding, `--doctor memory` exits 2 because the placeholders are flagged.
- AGT-SEED-5  After the placeholders are removed, `--doctor memory` exits 0. ("must go from flagging them to exiting 0")
- AGT-SEED-6  Seeding a folder with no repository marker seeds it in place and reports `marker: null`; seeding a missing folder exits 1 with `ok:false`. ("fail rather than create one")
