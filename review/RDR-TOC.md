---
feature: RDR-TOC
intent: agent-draft
---
# RDR-TOC review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

In the Reader I press `t` and a list of the note's headings appears, indented by level, in document order, with a heading inside a code block left out. Moving in the list and pressing Enter jumps the Reader to that heading with the heading at the top of the view; `Esc` closes the list and leaves me where I was. In a note with no headings `t` does nothing and nothing crashes.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-TOC-1 [manual]  `t` lists the headings in order, indented by level.
- RDR-TOC-2 [manual]  A `## heading` inside a fenced code block is not listed.
- RDR-TOC-3 [manual]  Enter on an entry moves the Reader cursor to that heading.
- RDR-TOC-4 [manual]  `Esc` closes the list and the cursor does not move.
- RDR-TOC-5 [manual]  A note with no headings does not open the panel and does not crash.
