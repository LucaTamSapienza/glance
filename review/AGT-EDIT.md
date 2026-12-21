---
feature: AGT-EDIT
intent: delegated
---
# AGT-EDIT review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high. Luca confirms or rewrites it, then sets `intent: owner`.

I let an agent change one section of a note I care about, then read the diff. The diff is the whole judgment: only the lines I asked for, in the section I named, and everything else untouched. Then I try to make it guess, with a heading that isn't there, a heading that appears twice, one inside a code block, or an operation it doesn't know. I reject it at once if it writes in the wrong place, loses a line, or picks for me when my request was ambiguous: refusing is always better than guessing. I don't care about exact blank-line style around the new text, or about vault-wide operations such as renaming a note everywhere. Those are the agent's job.

Basis: STRATEGY.md "glance writes structure, the agent writes knowledge" ("An unknown or ambiguous write is rejected rather than guessed"); commit `0f76c3f` (silent data loss, unknown operation treated as append); memory/decisions.md 2026-12-17.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- AGT-EDIT-1  `append` puts the new line last in the section body, after the existing items.
- AGT-EDIT-2  After an append, the file is byte-identical outside that section, blank lines included. ("everything else untouched")
- AGT-EDIT-3  A file with mode 600 is still 600 after an edit.
- AGT-EDIT-4  `insert` puts the new line first in the section body, before the existing items.
- AGT-EDIT-5  `replace` swaps the section body, keeps the heading and leaves the following sections intact byte for byte.
- AGT-EDIT-6  `before` adds a new section above the named heading and below the previous section's content.
- AGT-EDIT-7  `append` to a heading that exists only inside a fenced code block exits 1 and leaves the file byte-identical. ("one inside a code block")
- AGT-EDIT-8  A missing heading exits 1, prints `{"ok":false,"error":"heading not found"}` and leaves the file byte-identical. ("a heading that isn't there")
- AGT-EDIT-9  A dash-underlined heading ends the section above it: appended text lands before it.
- AGT-EDIT-10  `--set-frontmatter` creates a block when none exists, updates a key in place without duplicating it, and quotes a value containing a colon.
- AGT-EDIT-11  `--set-frontmatter` with a newline in the value exits 1 and leaves the file byte-identical.
- AGT-EDIT-12 [gap]  An edit naming a heading that appears twice is refused and leaves the file byte-identical. ("picks for me when my request was ambiguous")
- AGT-EDIT-13  An unknown operation exits non-zero and leaves the file byte-identical. ("an operation it doesn't know")
