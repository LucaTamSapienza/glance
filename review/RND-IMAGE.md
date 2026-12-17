---
feature: RND-IMAGE
intent: agent-draft
---
# RND-IMAGE review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

In the terminal an image takes room on screen, so I judge whether the text around it stays where it should. I render a note with pictures of different shapes and one whose file is missing, each with a caption (alt text). Every image must show its alt text as a label, even the missing one. The space kept for a picture must follow its shape: a wide picture takes fewer rows than a squarer one, two pictures of the same shape take the same, read from the file's own header. On a narrower terminal a picture takes fewer rows, never more. A missing file must not eat the text that follows.

## Checks

- RND-IMAGE-1  Each image, including one whose file is missing, shows a `▦ alt` label. ("show its alt text")
- RND-IMAGE-2  The rows reserved grow from a 4:1 to a 2:1 to a square picture, and two pictures of the same shape reserve the same. ("follow its shape")
- RND-IMAGE-3  A missing image still reserves at least four rows and the text after it is present.
- RND-IMAGE-4  At a narrower width no picture reserves more rows and the wide one reserves fewer. ("fewer rows, never more")
