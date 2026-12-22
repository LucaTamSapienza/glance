---
feature: RDR-TOC
intent: delegated
---
# RDR-TOC review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: medium on the list, low on where the heading should land. Luca confirms or rewrites it, then sets `intent: owner`.

I use this on long notes. I press `t`, see the shape of the document, pick a heading, press Enter, and start reading that section. So I look first at the list, where headings of the same level must line up and read cleanly, and then at where I land: I want to see the section, not only its title. I reject it at once if a heading is missing, if a comment in a code block shows up as one, or if the highlight smears onto the next row. `Esc` must put me back where I was. I don't care about folding, filtering or numbering the list, or about what `t` does in a note without headings, as long as nothing breaks.

Basis: commits `f46f73b` (misaligned entries), `3dbfb93` (stray spaces), `be1de2b` (highlight bleeding onto the next row).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-TOC-1 [manual]  `t` lists the headings in order, indented by level.
- RDR-TOC-2 [manual]  A `## heading` inside a fenced code block is not listed. ("a comment in a code block shows up as one")
- RDR-TOC-3 [manual]  Enter on an entry moves the Reader cursor to that heading.
- RDR-TOC-4 [manual]  `Esc` closes the list and the cursor does not move. ("must put me back where I was")
- RDR-TOC-5 [manual]  A note with no headings does not open the panel and does not crash.
- RDR-TOC-6 [gap]  Jumping to a heading shows the start of its section, not only the title on the last row (to confirm with Luca). ("I want to see the section, not only its title")
- RDR-TOC-7 [manual]  Entries of the same level line up and the highlight covers one row only. ("the highlight smears onto the next row")
