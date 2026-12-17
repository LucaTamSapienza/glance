---
feature: RDR-PANELS
intent: agent-draft
---
# RDR-PANELS review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

`?` slides a key legend in on the right and the document reflows into the remaining width instead of being covered; `?` again hides it and the text returns to full width. The legend lists the main Reader keys in groups (navigate, document, view, edit and files), a curated subset, and does not wrap mid-row on an 80-column terminal; `glance --help` has the full list. Scrolling with a trackpad or mouse wheel works in every mode and the cursor rides along with the view. A small readout in the top-right corner shows how far through the note I am, 0% at the top and 100% at the bottom, and it must not cover text.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-PANELS-1 [manual]  `?` shows the legend on the right and the document reflows beside it.
- RDR-PANELS-2 [manual]  `?` again hides the legend and the document returns to full width.
- RDR-PANELS-3 [manual]  The legend lists the curated groups of main Reader keys (the full list is in `glance --help`) and has no wrapped rows at 80 columns.
- RDR-PANELS-4 [manual]  Wheel scrolling moves the view in Reader, Insert and Split, and the cursor stays inside the view.
- RDR-PANELS-5 [manual]  The progress readout shows 0% at the top and 100% at the bottom and does not hide text.
