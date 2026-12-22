---
feature: RDR-NAV
intent: owner
---
# RDR-NAV review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open the index of a vault and move through it without going back to the shell. I put the cursor on a link, press Enter, read, press `-`, and I am back on the same line. That is what I look at first. Then `Ctrl-P` with a few letters of a name I half remember, and `b` to see who refers to this note. I reject it at once if a link opens the wrong note, if going back loses my place, or if moving away throws out unsaved text. A dead link should tell me it is dead. I don't care about a beautiful graph, tags, or a sidebar with all my files: I already have Obsidian for that.

Basis: STRATEGY.md (Obsidian covers the full GUI; the folder is the vault); memory/decisions.md 2026-12-17; commits `0962c5f`, `77a34f9`, `5a9fe2c`, `3c00c8f` (links with `#heading`).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-NAV-1 [manual]  Enter on a `[[wikilink]]` opens the note found by name anywhere in the vault.
- RDR-NAV-2 [manual]  `-` and `Ctrl-O` return to the previous note with the cursor where I left it, repeatedly. ("I am back on the same line")
- RDR-NAV-3 [manual]  Enter on a link to a missing note leaves me in the current note and says the link is dead. ("A dead link should tell me it is dead")
- RDR-NAV-4 [manual]  `b` lists the linking notes by file name and Enter opens one; with none, the status bar says there are no backlinks.
- RDR-NAV-5 [manual]  `Ctrl-G` shows inbound notes on the left and outbound on the right; `Space` re-centres.
- RDR-NAV-6 [manual]  `Ctrl-P` filters by a subsequence (typing `rdme` finds `README.md`), ranks the best match first, Enter opens it and `Esc` closes.
- RDR-NAV-7 [manual]  Enter on an `http` link hands it to the system browser.
- RDR-NAV-8 [manual]  Enter on a link with unsaved edits does not throw them away. ("moving away throws out unsaved text")
- RDR-NAV-9 [manual]  A note opened by a relative path (`cd sub; glance a.md`, or `glance sub/a.md` from the root) follows a `[[wikilink]]` to a note in another folder of the vault, as it does by its full path.
