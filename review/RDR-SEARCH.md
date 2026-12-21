---
feature: RDR-SEARCH
intent: delegated
---
# RDR-SEARCH review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: low. Luca confirms or rewrites it, then sets `intent: owner`.

I press `/`, type a word I can see on the page, and press Enter. I look first at whether the cursor is on it and I can spot it straight away, then I go through the others with `n` and `N`. It has to find words with accents, because my notes have them, and words inside tables and code. I reject it at once if it misses a word that is on screen, or highlights the wrong characters. If the word isn't there I want to be told, otherwise I can't tell a miss from a key that did nothing. I don't care about regular expressions, search and replace, or searching the whole vault from here.

Basis: commits `0e5239d`, `b8083ab` (highlight on wide characters); docs/READER.md. Luca writes notes in Italian (`testdata/todo.md`), hence the accents. The sources say little about how he searches.

## Checks

Not in `make test`: run the ones a change could affect with the `verify-glance` skill (PRV-UI needs a graphical session: `make test-ui` for [ui], by hand for the rest). [gap] marks behaviour the judgment asks for and glance does not have yet.

- RDR-SEARCH-1 [manual]  `/word` Enter moves the cursor to the first match in the document, highlights all matches and shows `match 1/N` in the status bar.
- RDR-SEARCH-2 [manual]  `n` goes to the next match and `N` to the previous, wrapping around at the ends.
- RDR-SEARCH-3 [manual]  The search ignores case and finds text inside headings, code blocks and table cells.
- RDR-SEARCH-4 [manual]  A search for `**` or `#` does not match Markdown markers that are not shown.
- RDR-SEARCH-5 [gap]  A word that is not in the note leaves the cursor where it is and the status bar says it was not found (to confirm with Luca). ("If the word isn't there I want to be told")
- RDR-SEARCH-6 [manual]  `Esc` clears the highlight.
- RDR-SEARCH-7 [manual]  A word with accents (`perché`) is found and exactly its letters are highlighted. ("words with accents")
