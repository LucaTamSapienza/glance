---
feature: RDR-EDIT
intent: owner
---
# RDR-EDIT review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I fix a note the way I would in vi: go in, type, `:w`, `:q`, then check the file from another shell. What I look at first is that the file holds exactly what I typed, and nothing I didn't. I type a code fence by hand and nothing must be added; I have asked for that more than once. I reject it at once if a save is lost or partial, if `:q` drops my changes without refusing, or if a key promised on screen does nothing. Brackets closing themselves is fine. I don't care about the rest of vi, such as macros, registers and counts, or about Option and arrow keys when my terminal hides them from the program.

Basis: feedback note on fence completion (asked twice); commits `565aadb`, `d0266c8`, `a9fce14`; memory/lessons.md on Ctrl-chords; memory/status.md, Open (MDR-5).

## Checks

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill.

- RDR-EDIT-1  Typed text appears at the cursor in Insert and long lines soft-wrap to the pane width.
- RDR-EDIT-2  Typing `[`, `(` or `{` inserts the pair; typing the closing character steps over it. Typing a backtick or fence inserts a single character. ("nothing must be added")
- RDR-EDIT-3  In Split the preview updates as I type.
- RDR-EDIT-4  `:w` writes the buffer to disk and the file contents equal the buffer; `:wq` and `:x` write then quit; `:q!` quits without writing. ("the file holds exactly what I typed")
- RDR-EDIT-5  `:q` with unsaved edits refuses and stays open. ("drops my changes without refusing")
- RDR-EDIT-6  After a save the file keeps its original permissions and no temporary file is left in the folder.
- RDR-EDIT-7  `Alt`/`Ctrl` + arrows jump by word and stop at punctuation; `Ctrl-A` and `Ctrl-E` go to line start and end.
- RDR-EDIT-8  `Ctrl-S` saves in Insert and Split on a default macOS terminal, as the status bar promises; then `Esc` and `:q` quit without a warning. ("a key promised on screen does nothing")
- RDR-EDIT-9  A long paste in Insert or Split reaches the file whole. ("the file holds exactly what I typed")
- RDR-EDIT-10  A note with CRLF line endings keeps them: text typed at the end of a line goes before the ending, and a new line gets the same one. ("nothing I didn't")
- RDR-EDIT-11  At the end of a paragraph taller than the screen the cursor and the text around it are visible, in Insert and in Split.
- RDR-EDIT-12  The cursor sits on the character it edits after tabs, CJK, emoji and combining marks, on the first row and on wrapped ones.
- RDR-EDIT-13  Bytes that are not UTF-8 (a Latin-1 note, a NUL) show as one mark each, the rest of the line stays visible, and a save keeps every byte I did not touch.
- RDR-EDIT-14  Random typing, splitting, joining, deleting and moving, at several sizes and in both editors, saves exactly what the same keys do to a plain text model. ("the file holds exactly what I typed")
- RDR-EDIT-15  `Ctrl-V` saves the clipboard image beside the note and inserts its reference; with no image it says so. ("a key promised on screen does nothing")
- RDR-EDIT-16  `Ctrl-Z` in Insert and Split takes back the last word typed, run of deletions, line break or whole paste, and `Ctrl-Y` does it again; after a new edit there is nothing to redo.
- RDR-EDIT-17  `u` and `Ctrl-R` do the same in the Reader, also for what was typed before `Esc`; back at the text of the file, `:q` quits without a warning.
- RDR-EDIT-18  After random edits, undoing everything gives the note exactly as it was, line endings included, and redoing everything what it became. ("nothing I didn't")
