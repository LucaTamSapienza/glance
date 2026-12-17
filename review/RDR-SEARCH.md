---
feature: RDR-SEARCH
intent: agent-draft
---
# RDR-SEARCH review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

In the Reader I press `/`, type a word and press Enter. The cursor jumps to the first match after where I was, every match is highlighted, and `n` and `N` move to the next and previous match, wrapping at the ends. Search is case-insensitive and matches text I can see (inside a code block, a table cell or a heading), not the raw Markdown markers. A word that is not there must say so and leave the cursor where it was. `Esc` clears the highlight.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-SEARCH-1 [manual]  `/word` Enter moves the cursor to the first match after the cursor and highlights all matches.
- RDR-SEARCH-2 [manual]  `n` goes to the next match and `N` to the previous, wrapping around at the ends.
- RDR-SEARCH-3 [manual]  The search ignores case and finds text inside headings, code blocks and table cells.
- RDR-SEARCH-4 [manual]  A search for `**` or `#` does not match Markdown markers that are not shown.
- RDR-SEARCH-5 [manual]  A word that is not in the document reports no match and the cursor stays.
- RDR-SEARCH-6 [manual]  `Esc` clears the highlight.
