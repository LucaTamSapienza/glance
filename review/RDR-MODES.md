---
feature: RDR-MODES
intent: delegated
---
# RDR-MODES review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high. Luca confirms or rewrites it, then sets `intent: owner`.

I open a long note, move to the middle of a paragraph, press `i`, fix a word, press `Esc`, and I should still be where I was reading. That round trip is what I look at first. The keys are vi's: `i` to insert, `e` for split, `Esc` back, and one press is enough. I reject it at once if the cursor lands on another line, if the preview flickers or jumps while I type, if a resize leaves garbage, or if any way of quitting loses text I haven't saved or leaves my shell broken. I don't care about more modes, about live WYSIWYG editing for now, or about an exact column inside a wrapped paragraph.

Basis: feedback note on vi keys; commits `589dd12`, `a6bbfca`, `3b22e1f`, `0c90c53`, `d5c722d`, `da44c05`; memory/decisions.md 2026-06-19 (WYSIWYG parked).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-MODES-1 [manual]  `./glance FILE` opens in Reader mode with the rendered note and a block cursor.
- RDR-MODES-2 [manual]  `h j k l` and the arrow keys move the cursor; `g` jumps to the top and `G` to the bottom.
- RDR-MODES-3 [manual]  `i` opens the Insert editor, `e` opens Split, and `Esc` returns to the Reader from each. ("`i` to insert, `e` for split, `Esc` back")
- RDR-MODES-4 [manual]  After `i` from the Reader the editor cursor is on the source line of the line I was reading; after `Esc` the Reader cursor is back on that line, including inside a wrapped paragraph. ("I should still be where I was reading")
- RDR-MODES-5 [manual]  `v` then movement then `y` puts exactly the selected characters on the clipboard; `V` puts whole lines.
- RDR-MODES-6 [manual]  `./glance missing.md` starts an empty note and creates the file only on the first save.
- RDR-MODES-7 [manual]  `Ctrl-C` quits and the terminal is restored with no stray characters. ("leaves my shell broken")
- RDR-MODES-8 [gap]  `Ctrl-C` with unsaved edits does not lose them silently (refuse or save: to be decided by Luca). ("any way of quitting loses text I haven't saved")
- RDR-MODES-9 [manual]  Resizing the terminal reflows the note once and leaves nothing behind. ("a resize leaves garbage")
