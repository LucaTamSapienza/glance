---
feature: RDR-TOC
intent: owner
---
# RDR-TOC review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I use this on long notes. I press `t`, see the shape of the document, pick a heading, press Enter, and start reading that section. So I look first at the list, where headings of the same level must line up and read cleanly, and then at where I land: I want to see the section, not only its title. I reject it at once if a heading is missing, if a comment in a code block shows up as one, or if the highlight smears onto the next row. `Esc` must put me back where I was. I don't care about folding, filtering or numbering the list, or about what `t` does in a note without headings, as long as nothing breaks.

Basis: commits `f46f73b` (misaligned entries), `3dbfb93` (stray spaces), `be1de2b` (highlight bleeding onto the next row).

## Checks

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill.

- RDR-TOC-1  `t` lists the headings in order, indented by level.
- RDR-TOC-2  A `## heading` inside a fenced code block is not listed. ("a comment in a code block shows up as one")
- RDR-TOC-3  Enter on an entry moves the Reader cursor to that heading.
- RDR-TOC-4  `Esc` closes the list and the cursor does not move. ("must put me back where I was")
- RDR-TOC-5  A note with no headings does not open the panel and does not crash.
- RDR-TOC-6  Jumping to a heading shows the start of its section, not only the title on the last row. ("I want to see the section, not only its title")
- RDR-TOC-7  Entries of the same level line up and the highlight covers one row only. ("the highlight smears onto the next row")
- RDR-TOC-8  If the note is reloaded while the list is open, Enter still goes to the heading I chose.
