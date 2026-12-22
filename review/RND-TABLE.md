---
feature: RND-TABLE
intent: owner
---
# RND-TABLE review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open a note with a table I would really have, with accents, an emoji and maybe some Japanese in the cells, and look at the right-hand border. If it is a straight line all the way down, the table works. I check it in the Reader as well as in `glance-render`, because they can differ. Then I read the cells: every word must be there, and numbers I aligned right must sit on the right. I reject it at once if a border steps out of line or a cell is cut. A table wider than my window is a known limit, and I judge it separately. I don't care about cell padding, the box style, or how a terminal without modern emoji support draws a family emoji.

Basis: memory/decisions.md 2026-12-17 (display width); commits `3fd3730`, `b8083ab`, `b418eaf`; memory/status.md, Open (wide tables).

## Checks

- RND-TABLE-1  The table is drawn as a box: top `┌…┐`, header separator `├…┤`, bottom `└…┘`, and `│` around each row.
- RND-TABLE-2  Every row of the box has the same width and the following paragraph is not inside it.
- RND-TABLE-3  The cell texts of header and body rows are exactly those in the source. ("every word must be there")
- RND-TABLE-4  Left, right and centre alignment follow the separator row markers. ("numbers I aligned right must sit on the right")
- RND-TABLE-5  The header cell is bold and a body cell is plain.
- RND-TABLE-6  A table whose cells hold CJK text and emoji keeps its box aligned in a terminal: counting a wide character or emoji as two columns, every row spans the same columns and each `│` sits under a junction of the border above. ("If it is a straight line all the way down")
- RND-TABLE-8  A table of sixty columns keeps the text of every one, and a cell far longer than its neighbours keeps the box aligned. ("every word must be there")
- RND-TABLE-9  A cell with accents written as separate marks, or a zero-width character, keeps the box aligned. ("with accents")
- RND-TABLE-7 [manual]  The same table in the Reader has straight borders and whole cell texts, and the block cursor, a search hit and a `v` selection cover the wide characters they name. ("I check it in the Reader as well")
