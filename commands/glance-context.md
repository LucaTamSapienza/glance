---
description: Retrieve a token-cheap, budget-bounded context bundle from a markdown vault using glance (--context)
allowed-tools: Bash, Read
---

Answer a question *from a markdown vault* without reading whole files. Treat the
user's request in `$ARGUMENTS` as the query (and, if they named a vault folder,
the directory; otherwise use the current vault/working directory).

First make sure glance is installed, then retrieve the bundle:

```bash
command -v glance >/dev/null || { echo "glance not found — install it: clone https://github.com/LucaTamSapienza/glance and run 'make install' (needs 'brew install md4c notcurses pkg-config')"; exit 1; }
glance --context "$ARGUMENTS" .
```

The output is an overview in plain text:

- The **best passages in full**, each under `== NOTE:LINES > HEADING`, in the note's own words.
  Answer the user's question **from these**, and cite sources as `note#heading`.
- **Also, in one line each**: the next matches. If the answer needs one of those, or the rest of
  a passage marked `[part of a section …]`, open it with `glance --section "FILE#Heading"`.
- The **last line** says how many more sections match and what the answer cost. `no results`
  means no note has these words: try others, also in the other language of the notes, before
  saying that the notes do not cover it.

glance matches words, not meanings: search with the question's own words, then synonyms, in each
language the notes may use. Raise `--budget` (1,200 tokens by default) only when an answer was
cut too short, and pass an explicit vault directory if the notes live elsewhere.
