---
feature: RND-TABLE
intent: agent-draft
---
# RND-TABLE review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I render a small table with a left, a right and a centred column, and a following paragraph. It must look like a table: a box with a top, a header separator and a bottom, every row exactly as wide as the others, and the paragraph after it unaffected. The cell texts must all be there unchanged. Alignment follows the markers in the separator row (`:--`, `--:`, `:-:`). The header is bold and body cells are not.

## Checks

- RND-TABLE-1  The table is drawn as a box: top `┌…┐`, header separator `├…┤`, bottom `└…┘`, and `│` around each row. ("a top, a header separator and a bottom")
- RND-TABLE-2  Every row of the box has the same width and the following paragraph is not inside it. ("every row exactly as wide")
- RND-TABLE-3  The cell texts of header and body rows are exactly those in the source. ("all be there unchanged")
- RND-TABLE-4  Left, right and centre alignment follow the separator row markers.
- RND-TABLE-5  The header cell is bold and a body cell is plain. ("header is bold")
- RND-TABLE-6  A table whose cells hold CJK text and emoji keeps its box aligned in a terminal: counting a wide character or emoji as two columns, every row spans the same columns and each `│` sits under a junction of the border above. ("every row exactly as wide as the others")
- RND-TABLE-7 [manual]  The same table in the Reader has straight borders and whole cell texts, and the block cursor, a search hit and a `v` selection cover the wide characters they name. ("The cell texts must all be there unchanged")
