---
feature: RDR-EDIT
intent: delegated
---
# RDR-EDIT review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high. Luca confirms or rewrites it, then sets `intent: owner`.

I fix a note the way I would in vi: go in, type, `:w`, `:q`, then check the file from another shell. What I look at first is that the file holds exactly what I typed, and nothing I didn't. I type a code fence by hand and nothing must be added; I have asked for that more than once. I reject it at once if a save is lost or partial, if `:q` drops my changes without refusing, or if a key promised on screen does nothing. Brackets closing themselves is fine. I don't care about the rest of vi, such as macros, registers and counts, or about Option and arrow keys when my terminal hides them from the program.

Basis: feedback note on fence completion (asked twice); commits `565aadb`, `d0266c8`, `a9fce14`; memory/lessons.md on Ctrl-chords; memory/status.md, Open (MDR-5).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-EDIT-1 [manual]  Typed text appears at the cursor in Insert and long lines soft-wrap to the pane width.
- RDR-EDIT-2 [manual]  Typing `[`, `(` or `{` inserts the pair; typing the closing character steps over it. Typing a backtick or fence inserts a single character. ("nothing must be added")
- RDR-EDIT-3 [manual]  In Split the preview updates as I type.
- RDR-EDIT-4 [manual]  `:w` writes the buffer to disk and the file contents equal the buffer; `:wq` and `:x` write then quit; `:q!` quits without writing. ("the file holds exactly what I typed")
- RDR-EDIT-5 [manual]  `:q` with unsaved edits refuses and stays open. ("drops my changes without refusing")
- RDR-EDIT-6 [manual]  After a save the file keeps its original permissions and no temporary file is left in the folder.
- RDR-EDIT-7 [manual]  `Alt`/`Ctrl` + arrows jump by word and stop at punctuation; `Ctrl-A` and `Ctrl-E` go to line start and end.
- RDR-EDIT-8 [gap]  `Ctrl-S` saves in Insert and Split on a default macOS terminal, as the status bar promises (MDR-5). ("a key promised on screen does nothing")
