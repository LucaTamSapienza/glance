---
feature: RDR-RELOAD
intent: owner
---
# RDR-RELOAD review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I keep a note open while an agent works on it in another pane. When the agent saves, I should see the new text without touching anything, and still be roughly where I was reading. That is the everyday case and I look at it first. Then the dangerous one: I am halfway through a sentence and the file changes underneath me. glance must stop and ask, keep mine or take theirs, and do exactly what I choose. I reject it at once if either version disappears without my saying so, or if my own save triggers the question. I don't care about merging the two versions, showing a diff, or following changes over the network.

Basis: STRATEGY.md "The person audits what the agents keep"; commits `3e96ca0`, `0e2f997` (a live edit could be overwritten), `9c71ce4` (a resize dismissed the prompt).

## Checks

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill.

- RDR-RELOAD-1  A program rewriting the file in place, before or after an atomic save, updates a clean view without a keypress. ("I should see the new text without touching anything")
- RDR-RELOAD-2  An atomic save (write a temp file, rename over the note) updates a clean view without a keypress. ("I should see the new text without touching anything")
- RDR-RELOAD-3  With unsaved edits an outside change shows a conflict prompt and does not touch the buffer. ("glance must stop and ask")
- RDR-RELOAD-4  `r` at the prompt replaces the buffer with the disk copy; `k` keeps the buffer, and a later `:w` overwrites the disk copy. ("do exactly what I choose")
- RDR-RELOAD-5  A second glance session saving the same file updates the first.
- RDR-RELOAD-6  My own `:w` raises no conflict prompt. ("my own save triggers the question")
- RDR-RELOAD-7  After a reload the cursor is still about where I was reading, also when the program empties the file and writes it in two steps. ("roughly where I was reading")
- RDR-RELOAD-8  Typing on while the prompt appears goes into the note, letters `r` and `k` included, and the question stays until I answer it after a pause; until then a save writes nothing. ("either version disappears without my saying so")
- RDR-RELOAD-9  Scrolling does not answer the prompt, and after `k` the same disk version is not asked about again.
- RDR-RELOAD-10  When the note is deleted on disk glance says so, `:q` and following a link refuse, and `:w` writes the text back. ("either version disappears without my saying so")
- RDR-RELOAD-11  A change made while glance is still starting is noticed too.
- RDR-RELOAD-12  When a program takes its time between two steps of a write, the place is kept too, in the Reader and in Insert. ("roughly where I was reading")
- RDR-RELOAD-13  A save waits while another glance is changing the note, and asks instead of writing when the note is no longer the one I had; if the other never finishes it says so and writes nothing. ("either version disappears without my saying so")
- RDR-RELOAD-14  Undo after a reload brings back what was there before it, my own unsaved text included, without touching the file. ("either version disappears without my saying so")
- RDR-RELOAD-15  The question is always about the file as it is now: undoing my edits does not close it, a newer version takes the place of the older one, a link cannot be followed past it, and a change equal to an earlier state of my text is shown too. ("either version disappears without my saying so")
- RDR-RELOAD-16  When two windows save the same new note at the same moment, one writes it and the other asks; both texts are still there. ("either version disappears without my saying so")
- RDR-RELOAD-17  When glance cannot read what the file holds now it does not write over it, and a note reached by a link is written only where the lock is held.
- RDR-RELOAD-18  However typing, undo, saves and answers mix with a program that writes or deletes the note, glance never says that the text is saved while the file holds something else. ("either version disappears without my saying so")
- RDR-RELOAD-19  A note deleted on disk counts as unsaved until it is written back: the bar shows `*`, `:q` refuses also when the file went only just before, and when a program writes the note again with another text glance asks. ("either version disappears without my saying so")
