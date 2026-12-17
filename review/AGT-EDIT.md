---
feature: AGT-EDIT
intent: agent-draft
---
# AGT-EDIT review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I give the agent a note with a few sections and ask it to change one of them. I open the file afterwards: the change is in that section and nowhere else, the other sections read exactly as before, and the file keeps the permissions I gave it. Then I try to trick it. A `## Fake` heading inside a code block is not a section, a heading that does not exist fails loudly and leaves the file alone, and a section underlined with dashes still counts as the end of the one above it. Frontmatter edits must keep the file valid: a key set twice appears once, a value with a colon is quoted, and a value with a newline is refused.

## Checks

- AGT-EDIT-1  `append` puts the new line last in the section body, after the existing items. ("the change is in that section")
- AGT-EDIT-2  After an append, the file is byte-identical outside that section, blank lines included. ("nowhere else")
- AGT-EDIT-3  A file with mode 600 is still 600 after an edit. ("keeps the permissions I gave it")
- AGT-EDIT-4  `insert` puts the new line first in the section body, before the existing items.
- AGT-EDIT-5  `replace` swaps the section body, keeps the heading and leaves the following sections intact byte for byte.
- AGT-EDIT-6  `before` adds a new section above the named heading and below the previous section's content.
- AGT-EDIT-7  `append` to a heading that exists only inside a fenced code block exits 1 and leaves the file byte-identical. ("not a section")
- AGT-EDIT-8  A missing heading exits 1, prints `{"ok":false,"error":"heading not found"}` and leaves the file byte-identical. ("fails loudly")
- AGT-EDIT-9  A dash-underlined heading ends the section above it: appended text lands before it.
- AGT-EDIT-10 `--set-frontmatter` creates a block when none exists, updates a key in place without duplicating it, and quotes a value containing a colon.
- AGT-EDIT-11 `--set-frontmatter` with a newline in the value exits 1 and leaves the file byte-identical. ("a value with a newline is refused")
