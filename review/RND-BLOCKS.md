---
feature: RND-BLOCKS
intent: owner
---
# RND-BLOCKS review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open a real note, one an agent wrote for me, and read it. I look first at whether I can read it without thinking about Markdown: titles stand out, lists nest, paragraphs wrap inside the window, and no stars or hashes are left over. Then I try the sloppy things I type, like a space before the closing stars or dashes under a line of text. I reject it at once if a word, a space or a line of my note disappears or changes, because then I am not reading what is in the file. Consecutive lines joining into one paragraph is normal Markdown. I don't care about matching every CommonMark corner case, or about the exact glyph used for a bullet.

> Added on 2026-12-22 at Luca's word:

The frontmatter shows as dimmed lines, one per field.

Basis: STRATEGY.md "The person audits what the agents keep" and "One renderer"; commits `027334e` and `49fe98c` (tolerant Markdown), `26f9ba6` (heading chip); memory/status.md, Open.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- RND-BLOCKS-1  A heading shows its text in bold, without the `#` marker. ("titles stand out")
- RND-BLOCKS-2  Bold, italic and strikethrough are drawn with bold, italic and strike styles, and the markers are gone.
- RND-BLOCKS-3  A link shows its text underlined and its address is not printed.
- RND-BLOCKS-4  Bullets, numbers and quotes get `•`, `1.` and `│` marks.
- RND-BLOCKS-5  A nested list is indented deeper than its parent.
- RND-BLOCKS-6  A rule spans exactly the requested width.
- RND-BLOCKS-7  A long paragraph wraps onto several lines and no output line is wider than the requested width. ("paragraphs wrap inside the window")
- RND-BLOCKS-8  A bold span closed after a space renders bold with its words joined, and text over a stray `---` stays a plain paragraph followed by a rule. ("the sloppy things I type")
- RND-BLOCKS-9  Piped input renders byte-for-byte like the same file, and `glance` with piped stdin renders like `glance-render`.
- RND-BLOCKS-10  Dark, light and `--theme nord` output differ in colour only: the visible text is identical.
- RND-BLOCKS-13  The YAML block at the top shows each of its lines as written and muted, indentation and `#` comments included, without its `---` fences; a line longer than the width wraps and loses nothing. ("dimmed lines, one per field")
- RND-BLOCKS-14  A note that opens with a rule, or whose `---` is never closed, is read as Markdown.
- RND-BLOCKS-11  Two bold spans on one line keep the spaces and words between them, also when they hold inline code, italics or an escaped star. ("a space or a line of my note disappears")
- RND-BLOCKS-15  A control character, a NUL or a byte that is not UTF-8 is drawn as a visible symbol, in prose, code and tables: it never reaches the terminal as a command and never hides the text after it; a byte order mark does not stop the first heading. ("a word, a space or a line of my note disappears or changes")
- RND-BLOCKS-16  A quote, heading, code block or rule right under the text of a list item starts on its own line below that text, and an item with no text keeps its bullet or number, so the numbers after it do not shift. ("lists nest")
- RND-BLOCKS-17  Raw HTML is shown as written, muted, in prose, in a block of its own and in a table cell: a placeholder such as `<name>` and the text inside a `<div>` are not lost. ("a word, a space or a line of my note disappears or changes")
- RND-BLOCKS-18  A character reference shows its character (`&amp;` is `&`, `&egrave;` is `è`), also in a table and in an image label, and one with an unknown name stays as typed. ("I can read it without thinking about Markdown")
- RND-BLOCKS-19  Nothing in prose is wider than the window, whatever the width: a long address, inline code, Japanese text, a title or a deeply nested item breaks onto the next line and loses no character. ("paragraphs wrap inside the window")
- RND-BLOCKS-20  A `**` right after a word and before a space opens no bold, so the words around it keep their spaces, and a note with Windows line endings reads like the same note without them. ("a space or a line of my note disappears")
- RND-BLOCKS-21  A numbered list starts at the number written, a hard line break breaks the line, a `[[note|label]]` link shows its label, `__ loose __` is bold too, and paragraphs and lists stay a blank line apart. ("I can read it without thinking about Markdown")
- RND-BLOCKS-22  A frontmatter field in Japanese or Chinese wraps inside the window whole.
- RND-BLOCKS-23  A title underlined with three or more `=` is a heading in the terminal, the outline and the HTML page; `---` under text is a rule, and one or two `=` are text.
- RND-BLOCKS-24  Inside a quote it is the same: `===` makes a heading, `---` a rule, and one or two `=` are text.
- RND-BLOCKS-12 [gap]  A done and an open task (`[x]`, `[ ]`) look different in the terminal.
