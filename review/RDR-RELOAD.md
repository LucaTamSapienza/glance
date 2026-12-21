---
feature: RDR-RELOAD
intent: delegated
---
# RDR-RELOAD review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high on data safety, medium on the everyday case. Luca confirms or rewrites it, then sets `intent: owner`.

I keep a note open while an agent works on it in another pane. When the agent saves, I should see the new text without touching anything, and still be roughly where I was reading. That is the everyday case and I look at it first. Then the dangerous one: I am halfway through a sentence and the file changes underneath me. glance must stop and ask, keep mine or take theirs, and do exactly what I choose. I reject it at once if either version disappears without my saying so, or if my own save triggers the question. I don't care about merging the two versions, showing a diff, or following changes over the network.

Basis: STRATEGY.md "The person audits what the agents keep"; commits `3e96ca0`, `0e2f997` (a live edit could be overwritten), `9c71ce4` (a resize dismissed the prompt).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-RELOAD-1 [gap]  A program rewriting the file in place updates a clean view without a keypress; on macOS only an atomic save does. ("I should see the new text without touching anything")
- RDR-RELOAD-2 [manual]  An atomic save (write a temp file, rename over the note) updates a clean view without a keypress. ("I should see the new text without touching anything")
- RDR-RELOAD-3 [manual]  With unsaved edits an outside change shows a conflict prompt and does not touch the buffer. ("glance must stop and ask")
- RDR-RELOAD-4 [manual]  `r` at the prompt replaces the buffer with the disk copy; `k` keeps the buffer, and a later `:w` overwrites the disk copy. ("do exactly what I choose")
- RDR-RELOAD-5 [manual]  A second glance session saving the same file updates the first.
- RDR-RELOAD-6 [manual]  My own `:w` raises no conflict prompt. ("my own save triggers the question")
- RDR-RELOAD-7 [manual]  After a reload the cursor is still about where I was reading. ("roughly where I was reading")
