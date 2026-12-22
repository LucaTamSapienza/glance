---
feature: RND-HTML
intent: owner
---
# RND-HTML review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I export a note, open the page in a browser as if someone had sent it to me, and compare it with the Reader. It should be the same document: same headings, same tables, coloured code, my theme, and text that reflows when I resize. I reject it at once if a construct means one thing in the terminal and another in the page, if the command says it wrote a file that is not there, or if asking for a PDF hangs. If no PDF converter is installed I want the HTML and a clear message. I don't care which converter is used, about page breaks, or about the page's internal markup.

> Added on 2026-12-22 at Luca's word:

The page carries its images inside it, so I can send one file.

Basis: STRATEGY.md "One renderer" (the person and the agent cannot see different things); the `doc_html.c` invariant (in AGENTS.md at `f4cc94c`; being moved to docs/ARCHITECTURE.md); commits `e9f55a8`, `0e2f997` (PDF that hung or stayed HTML), `9c71ce4`.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- RND-HTML-1  `--html` outputs a complete page with a doctype, a title from the file name, a charset, an embedded `<style>` block and no `<link>` or `<script src>`.
- RND-HTML-2  Heading, wikilink, bold, table, task checkbox, highlighted code and image each come out as their own element.
- RND-HTML-3  A literal `<` and `&` in text are escaped.
- RND-HTML-4  The default, `-l` and `--theme github-light` give a page whose background follows the theme.
- RND-HTML-5  `glance --export F` writes `F` with an `.html` extension containing exactly the `--html` page.
- RND-HTML-6  `glance --export F OUT.html` writes the same page to OUT.
- RND-HTML-7  A missing note exits 1 for both commands and creates no file. ("says it wrote a file that is not there")
- RND-HTML-8 [manual]  `glance --export F OUT.pdf` writes a valid PDF when a converter (Chrome, wkhtmltopdf or weasyprint) is installed; it needs a converter and can take seconds.
- RND-HTML-10  A local image is inside the page as a `data:` URI holding the file's exact bytes, written as Markdown or as a raw `<img>`, with a space or `&` in its name, its path taken from the note's folder; its other attributes stay. ("The page carries its images inside it")
- RND-HTML-11  A remote or missing image, or a file that is not an image whatever its name says, keeps its URL, is named on stderr, and the export still succeeds.
- RND-HTML-12  The frontmatter comes first in the page, one line per field, escaped and muted, and the text below renders as it does without it. ("It should be the same document")
- RND-HTML-9  The sloppy Markdown the terminal repairs means the same in the page: text over `---` stays a paragraph and `**bold **` is bold. ("a construct means one thing in the terminal and another in the page")
- RND-HTML-13  A character reference in a link address, an image address or an alt text means its character, not its source text.
- RND-HTML-14  A NUL byte anywhere in the note becomes U+FFFD and the rest of the page follows it. ("It should be the same document")
- RND-HTML-15  With a `theme` in the config, `--export` and `--html` use it, custom palettes included. ("my theme")
- RND-HTML-16  An export whose output is the note itself, by default, by name or through a symlink, exits 1 and leaves the note as it was.
- RND-HTML-17  A folder as the note or as the output exits 1 and creates no file. ("says it wrote a file that is not there")
- RND-HTML-18  A PDF is delivered whole even when the converter writes it slowly, to a name that starts with a dash too, and replaces the old one leaving nothing beside it.
- RND-HTML-19 [manual]  When the converter fails, an older PDF of that name survives, the HTML is written as `OUT.pdf.html` and the exit status is 1; not in the suite because an installed Chrome would take over from the stand-in converter. ("I want the HTML and a clear message")
- RND-HTML-20  When the page cannot be written in full, `glance-render --html > FILE` exits 1 and says so. ("says it wrote a file that is not there")
- RND-HTML-21  A control character, a byte that is not UTF-8 or a byte order mark in the note shows in the page as it does in the terminal. ("It should be the same document")
