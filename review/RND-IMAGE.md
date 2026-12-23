---
feature: RND-IMAGE
intent: owner
---
# RND-IMAGE review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open a note with a screenshot in the Reader and look at the picture and at the text around it. The picture must be recognisable and in proportion, and the paragraph below it must start below it. Then I scroll past it and back. I reject it at once if an image eats or covers text, if strange characters appear on screen, or if anything crashes. When a picture is missing, is on the web, or my terminal cannot draw it, I want a label with its description and then the rest of the note. I don't care about pixel-perfect sharpness, animated images, or the exact number of rows reserved.

Basis: commits `46fd430`, `cd18902`, `b425eb2`, `5aaa476` (four image fixes in one day: bleed-through, leaked escapes, erased text, sharpness); memory/lessons.md "NCBLIT_PIXEL".

## Checks

- RND-IMAGE-1  Each image, including one whose file is missing, shows a `▦ alt` label. ("I want a label with its description")
- RND-IMAGE-2  The rows reserved grow from a 4:1 to a 2:1 to a square picture, and two pictures of the same shape reserve the same. ("in proportion")
- RND-IMAGE-3  A missing image still reserves at least four rows and the text after it is present.
- RND-IMAGE-4  At a narrower width no picture reserves more rows and the wide one reserves fewer.
- RND-IMAGE-6  A description longer than the window wraps, and one written over two source lines keeps its words apart. ("a label with its description")
- RND-IMAGE-7  An image in a table cell shows its label inside that cell. ("I want a label with its description")
- RND-IMAGE-8  A picture with a damaged header, or a pipe in its place, still gives a label and the rest of the note, and a photo with a lot of metadata reserves the rows of its shape. ("then the rest of the note")
- RND-IMAGE-9  GIF, BMP and WebP pictures reserve rows by their shape as PNG does, also through an absolute path, and the label looks like a link. ("in proportion")
- RND-IMAGE-10  The Reader draws a PNG, JPEG, GIF, BMP or WebP picture in its own colours, above the text that follows it. ("The picture must be recognisable")
- RND-IMAGE-5 [manual]  In the Reader the text below a picture starts below it, and scrolling past the picture and back leaves no stray characters. ("the paragraph below it must start below it")
