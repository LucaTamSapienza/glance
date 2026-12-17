---
feature: RDR-NAV
intent: agent-draft
---
# RDR-NAV review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

The folder is the vault. In `testdata/vault`, with the cursor on a `[[wikilink]]`, Enter opens that note, resolved by name from anywhere in the vault, and `-` or `Ctrl-O` takes me back to where I was, cursor included. A link to a note that does not exist must not crash. `b` lists the file names of the notes linking here (with no excerpt) and Enter opens one; with none it says `no backlinks to` the note. `Ctrl-G` shows the current note in the centre, notes linking to it on the left and notes it links to on the right, and `Space` re-centres on the selected note. `Ctrl-P` opens a switcher where typing filters every file in the vault by a fuzzy subsequence match, best match first, Enter opens, `Esc` closes. A web link opens in the browser.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-NAV-1 [manual]  Enter on a `[[wikilink]]` opens the note found by name anywhere in the vault.
- RDR-NAV-2 [manual]  `-` and `Ctrl-O` return to the previous note with the cursor where I left it, repeatedly.
- RDR-NAV-3 [manual]  Enter on a link to a missing note leaves me in the current note with no crash.
- RDR-NAV-4 [manual]  `b` lists the linking notes by file name and Enter opens one; with none, the status bar says there are no backlinks.
- RDR-NAV-5 [manual]  `Ctrl-G` shows inbound notes on the left and outbound on the right; `Space` re-centres.
- RDR-NAV-6 [manual]  `Ctrl-P` filters by a subsequence (typing `rdme` finds `README.md`), ranks the best match first, Enter opens it and `Esc` closes.
- RDR-NAV-7 [manual]  Enter on an `http` link hands it to the system browser.
