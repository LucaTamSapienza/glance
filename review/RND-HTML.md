---
feature: RND-HTML
intent: delegated
---
# RND-HTML review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: medium. Luca confirms or rewrites it, then sets `intent: owner`.

I export a note, open the page in a browser as if someone had sent it to me, and compare it with the Reader. It should be the same document: same headings, same tables, coloured code, my theme, and text that reflows when I resize. I reject it at once if a construct means one thing in the terminal and another in the page, if the command says it wrote a file that is not there, or if asking for a PDF hangs. If no PDF converter is installed I want the HTML and a clear message. I don't care which converter is used, about page breaks, or about the page's internal markup.

Basis: STRATEGY.md "One renderer" (the person and the agent cannot see different things); the `doc_html.c` invariant (in AGENTS.md at `f4cc94c`; being moved to docs/ARCHITECTURE.md); commits `e9f55a8`, `0e2f997` (PDF that hung or stayed HTML), `9c71ce4`.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- RND-HTML-1  `--html` outputs a complete page with a doctype, a title from the file name, a charset, an embedded `<style>` block and no `<link>` or `<script src>`; an image keeps its own URL.
- RND-HTML-2  Heading, wikilink, bold, table, task checkbox, highlighted code and image each come out as their own element.
- RND-HTML-3  A literal `<` and `&` in text are escaped.
- RND-HTML-4  The default, `-l` and `--theme github-light` give a page whose background follows the theme.
- RND-HTML-5  `glance --export F` writes `F` with an `.html` extension containing exactly the `--html` page.
- RND-HTML-6  `glance --export F OUT.html` writes the same page to OUT.
- RND-HTML-7  A missing note exits 1 for both commands and creates no file. ("says it wrote a file that is not there")
- RND-HTML-8 [manual]  `glance --export F OUT.pdf` writes a valid PDF when a converter (Chrome, wkhtmltopdf or weasyprint) is installed; it needs a converter and can take seconds.
- RND-HTML-9 [gap]  The sloppy Markdown the terminal repairs means the same in the page: text over `---` stays a paragraph and `**bold **` is bold. ("a construct means one thing in the terminal and another in the page")
