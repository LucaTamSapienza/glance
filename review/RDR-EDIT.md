---
feature: RDR-EDIT
intent: agent-draft
---
# RDR-EDIT review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

In Insert mode I type text and it lands where the cursor is, long lines soft-wrap to the pane, and word jumps (`Alt`/`Ctrl` + arrows) stop at punctuation sensibly. Typing `[`, `(` or `{` adds the closing bracket and typing the closer steps over it; typing a backtick or a code fence adds nothing, because I type fences by hand. In Split the preview beside the editor updates as I type. `:w` writes the file, `:wq` and `:x` write and quit, `:q` quits, and `:q!` quits discarding edits; `:q` with unsaved edits must refuse. Saves are atomic: after a save the file on disk is complete and keeps its permissions. `Ctrl-S` also saves (known gap: it does not under default macOS terminal flow control, see MDR-5).

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-EDIT-1 [manual]  Typed text appears at the cursor in Insert and long lines soft-wrap to the pane width.
- RDR-EDIT-2 [manual]  Typing `[`, `(` or `{` inserts the pair; typing the closing character steps over it. Typing a backtick or fence inserts a single character. ("adds nothing")
- RDR-EDIT-3 [manual]  In Split the preview updates as I type.
- RDR-EDIT-4 [manual]  `:w` writes the buffer to disk and the file contents equal the buffer; `:wq` and `:x` write then quit; `:q!` quits without writing. ("`:w` writes the file")
- RDR-EDIT-5 [manual]  `:q` with unsaved edits refuses and stays open.
- RDR-EDIT-6 [manual]  After a save the file keeps its original permissions and no temporary file is left in the folder. ("atomic")
- RDR-EDIT-7 [manual]  `Alt`/`Ctrl` + arrows jump by word and stop at punctuation; `Ctrl-A` and `Ctrl-E` go to line start and end.
- RDR-EDIT-8 [manual]  `Ctrl-S` saves (expected to fail under default macOS terminal flow control until MDR-5 is fixed; `:w` is the reference).
