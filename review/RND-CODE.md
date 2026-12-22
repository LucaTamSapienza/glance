---
feature: RND-CODE
intent: owner
---
# RND-CODE review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I open a note with code in the languages I use and look at one thing first: can I read it on my terminal's background? Then I check that it is my code, character for character, with its indentation, and that keywords, strings and comments are easy to tell apart. I reject it at once if a character changes, if a comment's colour runs on into the code after it, or if the text sinks into the background. A language glance does not know must simply come out plain. I don't care whether every token gets the class a real compiler would give it, whether the same colour is used across languages, or whether we support a long list of languages.

Basis: commits `259caeb` and `cb2cd09` (readability, then colours restored, a day apart), `97e9bbc` (languages, multi-line state); feedback note on code fences.

## Checks

- RND-CODE-1  The code text appears unchanged in the output and the fence lines do not. ("character for character")
- RND-CODE-2  In a C block a keyword, a function name, a number and a comment are four different styles.
- RND-CODE-3  In a Python block the keyword has the same style as a C keyword, and its string and comment have styles of their own.
- RND-CODE-4  A block in an unknown language comes out as a single unstyled-by-token span with its text intact. ("must simply come out plain")
- RND-CODE-5  Inline code has a background; the prose around it has the plain style.
- RND-CODE-6  With `-l` the visible text is identical and the keyword style differs.
- RND-CODE-7  A comment spanning two lines keeps its style on both, and the code after it on the next line has its own. ("a comment's colour runs on into the code after it")
- RND-CODE-9  A tab inside a code line moves to the next column of four, and the background of a line with tabs or Japanese text ends at the window's edge. ("with its indentation")
- RND-CODE-10  The sloppy-Markdown fix-ups never touch code, whatever holds it or stands right above it (a title underlined with `===`): a longer or `~~~` fence with a shorter one inside, a fence in a list item or a quote, indented code; and they still work on the text after it. ("I reject it at once if a character changes")
- RND-CODE-11  A palette in the config is used as written: its `code_fg` colours the plain text of a highlighted block, and a `[theme:NAME]` block named after a built-in theme takes its place.
- RND-CODE-12  Every language glance names is highlighted: its keyword looks like a C keyword, a YAML or JSON key and a shell variable have a style of their own, an escaped quote does not end a string, a triple-quoted string keeps its style over two lines, and a comment left open in one block does not colour the next. ("keywords, strings and comments are easy to tell apart")
- RND-CODE-8 [manual]  Code is readable on a dark and on a light terminal background. ("can I read it on my terminal's background?")
