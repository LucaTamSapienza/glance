# Feature map

Every feature of glance, one section each. The section is yours: say what the feature is for and how a person or agent reaches it. For each `## ID` there is a note `review/ID.md` where you explain how you judge the feature, and the checks the agent derives from it. See AGENTS.md, *Features and reviews*.

Test column: **auto** = `tests/e2e/ID.py`, run by `make test`; **manual** = checked on screen, by hand or with the `verify-glance` skill; **ui** = `make test-ui` plus hand checks.

## RND-BLOCKS — Prose, lists, quotes, rules

Headings, emphasis, links, lists, quotes, rules and wrapping drawn for a terminal.

Reached by: `glance-render [-w N] [-l] [--theme T] [FILE]`, piped stdin, and the Reader.

Review: [[RND-BLOCKS]] · Test: `tests/e2e/RND-BLOCKS.py`

## RND-TABLE — Tables

Bordered, aligned tables.

Reached by: `glance-render` and the Reader.

Review: [[RND-TABLE]] · Test: `tests/e2e/RND-TABLE.py`

## RND-CODE — Code blocks and highlighting

Fenced code with per-language syntax colours, and inline code.

Reached by: `glance-render` and the Reader.

Review: [[RND-CODE]] · Test: `tests/e2e/RND-CODE.py`

## RND-IMAGE — Images

Inline images with rows reserved by aspect ratio, and an alt-text label when none can be shown.

Reached by: `glance-render` and the Reader.

Review: [[RND-IMAGE]] · Test: `tests/e2e/RND-IMAGE.py`

## RND-HTML — HTML and PDF export

A self-contained themed HTML page of a note, and PDF through an external converter.

Reached by: `glance-render --html`, `glance --export F [OUT]`.

Review: [[RND-HTML]] · Test: `tests/e2e/RND-HTML.py`

## AGT-READS — Bounded reads

Small JSON answers an agent reads instead of whole files: outline, section, links, backlinks, neighbours, graph, since.

Reached by: `glance --outline|--section|--links|--backlinks|--neighbors|--graph|--since` and the matching MCP tools.

Review: [[AGT-READS]] · Test: `tests/e2e/AGT-READS.py`

## AGT-CONTEXT — Budgeted retrieval

A token-bounded bundle of the passages that answer a question, with a receipt of what was saved.

Reached by: `glance --context "Q" DIR --budget N [--semantic]`, MCP `vault_context`.

Review: [[AGT-CONTEXT]] · Test: `tests/e2e/AGT-CONTEXT.py`

## AGT-EDIT — Surgical section edits

An agent changes one section or one frontmatter key of a note and nothing else.

Reached by: `glance --edit F OP "Heading" "text"`, `glance --set-frontmatter F K V`, MCP `vault_edit`, `vault_set_frontmatter`.

Review: [[AGT-EDIT]] · Test: `tests/e2e/AGT-EDIT.py`

## AGT-DOCTOR — Vault hygiene report

Flags oversized, stale, orphaned and dangling notes and unfinished markers, with an exit code a script can gate on.

Reached by: `glance --doctor [DIR]`, MCP `vault_doctor`.

Review: [[AGT-DOCTOR]] · Test: `tests/e2e/AGT-DOCTOR.py`

## AGT-SEED — Memory vault scaffold

Creates a `memory/` brain for a repository with a plan to fill it.

Reached by: `glance --seed [DIR]`, MCP `vault_seed`.

Review: [[AGT-SEED]] · Test: `tests/e2e/AGT-SEED.py`

## AGT-MCP — MCP server

The agent tools over stdio JSON-RPC, and the boundary where untrusted input arrives.

Reached by: `glance mcp`.

Review: [[AGT-MCP]] · Test: `tests/e2e/AGT-MCP.py`

## RDR-MODES — Reader, Insert and Split modes

Opening a file in the terminal reader, switching between Reader, Insert and Split, selecting and copying text.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-MODES]] · Test: on screen

## RDR-EDIT — Editing and saving

Typing in Insert and Split, bracket completion, word motion, vi-style writes and quits.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-EDIT]] · Test: on screen

## RDR-SEARCH — In-document search

The `/` search, `n` and `N`, and the match highlight in the Reader.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-SEARCH]] · Test: on screen

## RDR-TOC — Table of contents

The `t` table of contents overlay and jumping to a heading.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-TOC]] · Test: on screen

## RDR-NAV — Vault navigation

Following wikilinks and links, going back, backlinks, the graph explorer and the fuzzy switcher.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-NAV]] · Test: on screen

## RDR-PANELS — Legend and progress readout

The `?` key legend sidebar, trackpad scrolling and the reading-progress readout.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-PANELS]] · Test: on screen

## RDR-RELOAD — Live reload and conflicts

Following changes made to the open file by another process or another glance session.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-RELOAD]] · Test: on screen

## RDR-THEME — Themes and config

Colour themes, the live picker, the config file and keyboard mode.

Reached by: The `glance` TUI, run in a real terminal.

Review: [[RDR-THEME]] · Test: on screen

## PRV-UI — Native preview window

`glance FILE --ui`, the read-only macOS (WebKit) and Linux (GTK) preview.

Reached by: `glance FILE --ui`.

Review: [[PRV-UI]] · Test: `make test-ui` (tests/preview_ui_test.m) and by hand
