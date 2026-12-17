---
feature: RDR-RELOAD
intent: agent-draft
---
# RDR-RELOAD review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I open a note and, from another terminal, change the file on disk. If I have not edited, the new text appears in my view on its own and my cursor stays on a sensible line. If I have unsaved edits, glance must not overwrite them: it shows a conflict prompt where `r` takes the disk copy and `k` keeps mine, and each does exactly that. An atomic save by another editor (write to a temp file, rename) must be noticed as well, as must deleting and recreating the file. Two glance sessions on the same file should sync through saves.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-RELOAD-1 [manual]  Changing the file on disk with a clean buffer updates the view without a keypress.
- RDR-RELOAD-2 [manual]  An atomic save (write a temp file, rename over the note) is noticed the same way.
- RDR-RELOAD-3 [manual]  With unsaved edits an outside change shows a conflict prompt and does not touch the buffer.
- RDR-RELOAD-4 [manual]  `r` at the prompt replaces the buffer with the disk copy; `k` keeps the buffer, and a later `:w` overwrites the disk copy.
- RDR-RELOAD-5 [manual]  A second glance session saving the same file updates the first.
