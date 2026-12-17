---
feature: RND-CODE
intent: agent-draft
---
# RND-CODE review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I render a note with code blocks in two languages I use daily, one with a language the highlighter does not know, and a sentence with inline code. In each block I read the code exactly as I typed it: no fence markers, no changed characters. Keywords, strings, numbers, names and comments each get their own colour, and the same kind of token has the same colour in both languages. An unknown language is shown as plain code, not mangled. Inline code gets a background and the surrounding prose does not. The light theme changes the colours and nothing else.

## Checks

- RND-CODE-1  The code text appears unchanged in the output and the fence lines do not. ("exactly as I typed it")
- RND-CODE-2  In a C block a keyword, a function name, a number and a comment are four different styles.
- RND-CODE-3  In a Python block the keyword has the same style as a C keyword, and its string and comment have styles of their own. ("same colour in both languages")
- RND-CODE-4  A block in an unknown language comes out as a single unstyled-by-token span with its text intact. ("not mangled")
- RND-CODE-5  Inline code has a background; the prose around it has the plain style.
- RND-CODE-6  With `-l` the visible text is identical and the keyword style differs. ("nothing else")
