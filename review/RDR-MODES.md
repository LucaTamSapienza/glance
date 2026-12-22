---
feature: RDR-MODES
intent: owner
---
# RDR-MODES review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open a long note, move to the middle of a paragraph, press `i`, fix a word, press `Esc`, and I should still be where I was reading. That round trip is what I look at first. The keys are vi's: `i` to insert, `e` for split, `Esc` back, and one press is enough. I reject it at once if the cursor lands on another line, if the preview flickers or jumps while I type, if a resize leaves garbage, or if any way of quitting loses text I haven't saved or leaves my shell broken. I don't care about more modes, about live WYSIWYG editing for now, or about an exact column inside a wrapped paragraph.

Basis: feedback note on vi keys; commits `589dd12`, `a6bbfca`, `3b22e1f`, `0c90c53`, `d5c722d`, `da44c05`; memory/decisions.md 2026-06-19 (WYSIWYG parked).

## Checks

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill.

- RDR-MODES-1  `./glance FILE` opens in Reader mode with the rendered note and a block cursor.
- RDR-MODES-2  `h j k l` and the arrow keys move the cursor; `g` jumps to the top and `G` to the bottom.
- RDR-MODES-3  `i` opens the Insert editor, `e` opens Split, and `Esc` returns to the Reader from each. ("`i` to insert, `e` for split, `Esc` back")
- RDR-MODES-4  After `i` from the Reader the editor cursor is on the source line of the line I was reading; after `Esc` the Reader cursor is back on that line, including inside a wrapped paragraph. ("I should still be where I was reading")
- RDR-MODES-5  `v` then movement then `y` puts exactly the selected characters on the clipboard; `V` puts whole lines.
- RDR-MODES-6  `./glance missing.md` starts an empty note and creates the file only on the first save.
- RDR-MODES-7  `Ctrl-C` quits and the terminal is restored with no stray characters. ("leaves my shell broken")
- RDR-MODES-8  `Ctrl-C` with unsaved edits, in Reader, Insert or Split, refuses like `:q` and stays open; in a prompt or panel it only closes that. ("any way of quitting loses text I haven't saved")
- RDR-MODES-9  Resizing the terminal reflows the note once and leaves nothing behind. ("a resize leaves garbage")
- RDR-MODES-10  A selection still open when the note shrinks (a reload) or reflows (a resize) yanks text that is there; glance does not crash.
- RDR-MODES-11  Resizing the terminal leaves the cursor in the paragraph I was reading. ("I should still be where I was reading")
- RDR-MODES-12  Resizing in Split wraps the preview at the new width at once, with no word cut at the edge.
- RDR-MODES-13  When its terminal goes away glance restores what it can and ends; started with no terminal it says so and exits 1. It never keeps running unseen. ("leaves my shell broken")
- RDR-MODES-14  When the clipboard program is missing or fails, `y` says so; glance stays open and its errors do not land on the screen.
- RDR-MODES-15  A note whose picture is a pipe opens and stays usable; the picture is not drawn.
- RDR-MODES-16  When glance ends with unsaved text because its window was closed or it was killed, the next time the note is opened, from the shell or by a link, it offers the text: `r` puts it back, marked `*` as unsaved, for undo or `:w` to decide. The note itself is not touched, and one never saved comes back too. ("any way of quitting loses text I haven't saved")
- RDR-MODES-17  `d` throws the offered text away, and only a redo while the note is open brings it back; `Esc`, or starting to edit, leaves the question for the next time and other keys answer nothing. After a save, an undo to the saved text or `:q!` there is nothing to offer.
- RDR-MODES-18  The text is kept outside the vault in a file only I can read, and another session on the same note is not offered what the first one still holds.
- RDR-MODES-19  The kept text is always that of the note on the screen: after a save and a link in one go, when the disk it goes to was not there for a while, and for a note opened through a link whose file is gone. ("any way of quitting loses text I haven't saved")
- RDR-MODES-20  The text is offered also when the file was deleted, or the link it was opened by moved, just before the window closed; and once the note on disk says the same as the offered text, `d` leaves the note as it is on disk. ("any way of quitting loses text I haven't saved")
