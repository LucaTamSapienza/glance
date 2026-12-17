---
feature: RDR-MODES
intent: agent-draft
---
# RDR-MODES review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I open `testdata/sample.md` with `./glance` and I am in the Reader: the note is rendered and a block cursor moves with `h j k l`, arrows, `g` and `G`. `i` takes me to a full-screen raw editor, `e` to editor and live preview side by side, and `Esc` always brings me back to the Reader. These keys must never swap. In each mode the cursor must be on the same line of the text I was looking at when I left the previous one, even when the Reader had wrapped a paragraph. `v` and `V` select characters or lines, `y` copies the selection to the clipboard, and `Ctrl-C` quits. A file that does not exist opens as an empty new note and is created on the first save.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-MODES-1 [manual]  `./glance FILE` opens in Reader mode with the rendered note and a block cursor.
- RDR-MODES-2 [manual]  `h j k l` and the arrow keys move the cursor; `g` jumps to the top and `G` to the bottom.
- RDR-MODES-3 [manual]  `i` opens the Insert editor, `e` opens Split, and `Esc` returns to the Reader from each. ("these keys must never swap")
- RDR-MODES-4 [manual]  After `i` from the Reader the editor cursor is on the source line of the line I was reading; after `Esc` the Reader cursor is back on that line, including inside a wrapped paragraph. ("the same line of the text")
- RDR-MODES-5 [manual]  `v` then movement then `y` puts exactly the selected characters on the clipboard; `V` puts whole lines.
- RDR-MODES-6 [manual]  `./glance missing.md` starts an empty note and creates the file only on the first save.
- RDR-MODES-7 [manual]  `Ctrl-C` quits and the terminal is restored with no stray characters.
