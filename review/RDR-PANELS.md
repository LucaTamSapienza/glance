---
feature: RDR-PANELS
intent: delegated
---
# RDR-PANELS review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: medium. Luca confirms or rewrites it, then sets `intent: owner`.

I press `?` when I forget a key. The panel must open beside my text, not over it, tell me the key I was looking for, and show me how to close it. Then I scroll with the trackpad, and it must follow my fingers in the Reader and in the editor. I reject it at once if the panel covers what I was reading, if a listed key does something else, or if scrolling jumps or leaves strange characters in my shell after I quit. The percentage in the corner is a small extra. I don't care about its exact arithmetic, its animation, or column widths.

Basis: docs/specs/2026-06-16-legend-sidebar-design.md and 2026-06-17-scroll-progress-design.md; commit `176e607` (scrolling in Insert and Split); memory/decisions.md 2026-12-17 (sidebar and readout arithmetic deliberately untested).

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-PANELS-1 [manual]  `?` shows the legend on the right and the document reflows beside it. ("open beside my text, not over it")
- RDR-PANELS-2 [manual]  `?` again hides the legend and the document returns to full width.
- RDR-PANELS-3 [manual]  The legend lists the curated groups of main Reader keys (the full list is in `glance --help`) and has no wrapped rows at 80 columns.
- RDR-PANELS-4 [manual]  Wheel scrolling moves the view in Reader, Insert and Split, and the cursor stays inside the view.
- RDR-PANELS-5 [manual]  The progress readout shows 0% at the top and 100% at the bottom and does not hide text.
- RDR-PANELS-6 [manual]  Each key the legend lists does what it says. ("a listed key does something else")
