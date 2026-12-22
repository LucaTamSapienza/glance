---
feature: RND-IMAGE
intent: delegated
---
# RND-IMAGE review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: medium. Luca confirms or rewrites it, then sets `intent: owner`.

I open a note with a screenshot in the Reader and look at the picture and at the text around it. The picture must be recognisable and in proportion, and the paragraph below it must start below it. Then I scroll past it and back. I reject it at once if an image eats or covers text, if strange characters appear on screen, or if anything crashes. When a picture is missing, is on the web, or my terminal cannot draw it, I want a label with its description and then the rest of the note. I don't care about pixel-perfect sharpness, animated images, or the exact number of rows reserved.

Basis: commits `46fd430`, `cd18902`, `b425eb2`, `5aaa476` (four image fixes in one day: bleed-through, leaked escapes, erased text, sharpness); memory/lessons.md "NCBLIT_PIXEL".

## Checks

- RND-IMAGE-1  Each image, including one whose file is missing, shows a `▦ alt` label. ("I want a label with its description")
- RND-IMAGE-2  The rows reserved grow from a 4:1 to a 2:1 to a square picture, and two pictures of the same shape reserve the same. ("in proportion")
- RND-IMAGE-3  A missing image still reserves at least four rows and the text after it is present.
- RND-IMAGE-4  At a narrower width no picture reserves more rows and the wide one reserves fewer.
- RND-IMAGE-5 [manual]  In the Reader the text below a picture starts below it, and scrolling past the picture and back leaves no stray characters. ("the paragraph below it must start below it")
