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

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill.

- RDR-NAV-1  Enter on a `[[wikilink]]` opens the note found by name anywhere in the vault.
- RDR-NAV-2  `-` and `Ctrl-O` return to the previous note with the cursor where I left it, repeatedly. ("I am back on the same line")
- RDR-NAV-3  Enter on a link to a missing note leaves me in the current note and says the link is dead. ("A dead link should tell me it is dead")
- RDR-NAV-4  `b` lists the linking notes by file name and Enter opens one; with none, the status bar says there are no backlinks.
- RDR-NAV-5  `Ctrl-G` shows inbound notes on the left and outbound on the right; `Space` re-centres.
- RDR-NAV-6  `Ctrl-P` filters by a subsequence (typing `rdme` finds `README.md`), ranks the best match first, Enter opens it and `Esc` closes.
- RDR-NAV-7  Enter on an `http` link hands it to the system browser.
- RDR-NAV-8  Enter on a link with unsaved edits does not throw them away. ("moving away throws out unsaved text")
- RDR-NAV-9  A link with `#heading`, with `%20`, or written as `[[folder/note]]` from the vault root opens that very note, also when another folder has one with the same name. ("a link opens the wrong note")
- RDR-NAV-10  After more jumps than the history holds, going back still returns through the latest notes; one deleted meanwhile is skipped with a message. ("going back loses my place")
- RDR-NAV-11  With more backlinks than rows, the selected one stays visible in the panel and in the graph.
- RDR-NAV-12  A note opened by a relative path (`cd sub; glance a.md`, or `glance sub/a.md` from the root) follows a `[[wikilink]]` to a note in another folder of the vault, as it does by its full path.
- RDR-NAV-13  `b` lists the notes that link to this very note, not those that link to another note of the same name or to a web address that ends like it.
- RDR-NAV-14  `[[name]]` opens the note of that name in the same folder when others share it, and `b` there lists the link. ("a link opens the wrong note")
- RDR-NAV-15  When none is in the same folder, Enter opens the nearest and the status bar says how many share the name; a path that is wrong for all of them is a dead link. ("A dead link should tell me it is dead")
- RDR-NAV-16  A `[[note\|words]]` in a table cell opens the note. ("a link opens the wrong note")
- RDR-NAV-17  The Reader hides nothing for a `.gitignore`: `Ctrl-P`, `b` and Enter on a link still lead to the notes it lists.
