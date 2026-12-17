---
feature: RND-HTML
intent: agent-draft
---
# RND-HTML review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I export a note that has a heading with a wikilink, bold text, a literal `<` and `&`, an image, a code block, a task item and a table, and judge the page as a stranger who receives only that file. It must be a complete page in one file with its styles embedded and no external stylesheet or script; an image is referenced by its own URL or relative path, not embedded. Every construct appears as its proper element (headings, links, tables, checkboxes, highlighted code spans), and a literal `<` in my text shows up as text, not as a tag. The theme options change the page's colours the same way they change the terminal. `glance --export` writes the same page next to the note by default or where I say, and a missing note is an error that leaves no file behind. Exporting to PDF needs an external converter and a real browser, so I check that by hand.

## Checks

- RND-HTML-1  `--html` outputs a complete page with a doctype, a title from the file name, a charset, an embedded `<style>` block and no `<link>` or `<script src>`; an image keeps its own URL. ("complete page in one file")
- RND-HTML-2  Heading, wikilink, bold, table, task checkbox, highlighted code and image each come out as their own element.
- RND-HTML-3  A literal `<` and `&` in text are escaped. ("as text, not as a tag")
- RND-HTML-4  The default, `-l` and `--theme github-light` give a page whose background follows the theme.
- RND-HTML-5  `glance --export F` writes `F` with an `.html` extension containing exactly the `--html` page.
- RND-HTML-6  `glance --export F OUT.html` writes the same page to OUT.
- RND-HTML-7  A missing note exits 1 for both commands and creates no file.
- RND-HTML-8 [manual]  `glance --export F OUT.pdf` writes a valid PDF when a converter (Chrome, wkhtmltopdf or weasyprint) is installed; it needs a converter and can take seconds. ("check that by hand")
