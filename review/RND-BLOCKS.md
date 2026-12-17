---
feature: RND-BLOCKS
intent: agent-draft
---
# RND-BLOCKS review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I render a note that uses every basic block, with `glance-render` at forty columns, and read it as I would in a terminal. The heading is a title, not `# Title`. Bold, italic and strikethrough are drawn as bold, italic and struck text without their markers, and a link shows its text, underlined, without its address. Bullets, numbers and quotes have their own marks, a nested list sits deeper than its parent, a rule spans the width, and a long paragraph wraps inside the width I gave without breaking a word. Sloppy Markdown that editors tolerate must still render: a bold span with a space before its closing stars shows as bold, and a stray `---` under a line of text is a rule, not a heading, so the line keeps its plain style. The same note piped in must look the same as when read from a file, and a theme changes only colours, never the words or the layout.

## Checks

- RND-BLOCKS-1  A heading shows its text in bold, without the `#` marker. ("a title, not `# Title`")
- RND-BLOCKS-2  Bold, italic and strikethrough are drawn with bold, italic and strike styles, and the markers are gone.
- RND-BLOCKS-3  A link shows its text underlined and its address is not printed. ("without its address")
- RND-BLOCKS-4  Bullets, numbers and quotes get `•`, `1.` and `│` marks.
- RND-BLOCKS-5  A nested list is indented deeper than its parent.
- RND-BLOCKS-6  A rule spans exactly the requested width.
- RND-BLOCKS-7  A long paragraph wraps onto several lines and no output line is wider than the requested width. ("inside the width I gave")
- RND-BLOCKS-8  A bold span closed after a space renders bold with its words joined, and text over a stray `---` stays a plain paragraph followed by a rule. ("sloppy Markdown")
- RND-BLOCKS-9  Piped input renders byte-for-byte like the same file, and `glance` with piped stdin renders like `glance-render`. ("looks the same")
- RND-BLOCKS-10 Dark, light and `--theme nord` output differ in colour only: the visible text is identical. ("only colours")
