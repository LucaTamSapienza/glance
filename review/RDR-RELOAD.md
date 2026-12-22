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
- RDR-RELOAD-10  When the note is deleted on disk glance says so, `:q` refuses, and `:w` writes the text back. ("either version disappears without my saying so")
- RDR-RELOAD-11  A change made while glance is still starting is noticed too.
- RDR-RELOAD-12  When a program takes its time between two steps of a write, the place is kept too, in the Reader and in Insert. ("roughly where I was reading")
