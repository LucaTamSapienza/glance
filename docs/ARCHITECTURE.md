# Architecture

How glance is put together now, and what must stay true. Read it before changing
anything in `src/`. The rules for working here are in [AGENTS.md](../AGENTS.md),
the design of the agent layer in [DESIGN.md](DESIGN.md).

## The renderer

glance owns its renderer end to end: md4c parses Markdown into a structured
`Doc` (lines of styled runs), which every sink consumes: an ANSI serializer, a
notcurses cell blitter, and the agent layer's bounded projections. The HTML
emitter is the one exception (see *One model, many sinks*).

## Module map

```
src/
  render.h/.c    md4c -> structured Doc (lines of styled runs); links tagged, headings located
  doc_ansi.c     Doc -> ANSI string (render CLI); a Doc's plain text and freeing
  doc_html.c     Markdown -> self-contained themed HTML (md4c SAX sink; reuses highlight.c)
  doc_cols.c     places in a Doc: character <-> screen column, Doc line <-> source line
  export.c       export a file to HTML, or PDF via a detected external converter
  source.c       the one reading of a note: clean, fix up, parse; its headings and the lines of their sections
  preprocess.c   tolerant-Markdown fix-ups before parse (bold tighten, `---` under text stays a rule), never in code
  search.c       case-insensitive full-text search over a Doc
  toc.c          table of contents from the headings of a Doc
  editor.c       rune-aware line-array text buffer and its history (undo, redo)
  fence.c        the one folder `glance mcp` lets its tools reach
  draft.c        unsaved text kept outside the vault until it is saved or thrown away
  completion.c   bracket auto-pairing (no backtick/fence pairing)
  fuzzy.c        subsequence fuzzy match + ranking (the Ctrl-P file switcher)
  legend.c       Reader key-sidebar layout (width split, aligned rows)
  progress.c     Reader scroll/progress HUD logic (percent, ride-along, spinner)
  preview.c      launches the native preview (glance FILE --ui)
  preview_macos.m   its macOS window (WebKit)  ·  preview_linux.c   its Linux window (WebKitGTK)
  theme.c        color themes: built-in palettes, chrome derivation, config parser
  user_config.c  load ~/.config/glance/config, pick the theme, set the default one
  highlight.c    spec-driven per-language code highlighter (token classes)
  frontmatter.c  recognise the YAML block at the top of a note
  html_images.c  put an exported page's images inside it as data: URIs
  image_size.c   pixel dimensions from an image header (aspect-ratio sizing)
  fs_save.c      the lock around a change of a note, and the atomic write (temp file + rename)
  fswatch.c      watch the open note: its folder, and on macOS (kqueue) the file too
  tty_feed.c     hands the terminal's input to notcurses no faster than glance reads it
  clipboard.c    pbcopy + open (system clipboard / opening links)
  vault.c        vault scan, the links and embeds in a note (the folder is the vault)
  ignore.c       what the .gitignore files leave out of a scan, by git's own rules
  names.c        which note a name means: the one rule for links and for names agents give
  graph.c        vault link graph (shared by --graph and the Ctrl-G explorer)
  # agent-memory layer:
  section.c      heading anchor -> subtree, in Doc and source lines, + abstract projection
  heading.c      which heading an anchor means: text, slug, `Parent > Child`, `Title @LINE`
  ambiguous.c    the answers that refuse to guess and list the candidates
  receipt.c      token-cost estimate + saved-% receipt
  bm25.c         Okapi BM25 lexical ranking index (the retrieval core)
  terms.c        what a word is in a question and a note: accents, endings, filler words
  extract.c      the passages of a section that answer a question: paragraph, list item, table row
  context.c      budget planner: score order, diversity, coarse-to-fine, manifest
  meta.c         what a note's frontmatter says of it: status, dates, the filters of --context
  edit.c         surgical source edits: section append/insert/replace, frontmatter values as YAML
  create.c       a new note: which names it may have, the folders on the way, nothing left on failure
  doctor.c       vault hygiene facts: note size/age, link degree, dangling links
  assets.c       the files that are not notes: whether the one a link or embed names is there
  seed.c         brain scaffolding: vault note templates, repo facts, fill plan
  json.c         a small dependency-free JSON parser (for the MCP server)
  mcp.c          MCP server over stdio (JSON-RPC 2.0): the agent-memory tools
  agent.c        JSON exports + write orchestration (all --… subcommands but --context)
  agent_context.c   --context: sections of a vault, ranked and printed under a budget
  agent_vault.c  the answers about a whole vault: --graph and --doctor
  agent_out.h    what the files that print answers share: JSON strings, common errors
  limit.c        the lists in an answer: what comes first, how much of it, what was cut
  graph_rank.c   the link graph as an agent is told it: most connected first, each pair once
  util.c         shared UTF-8 + whole-file helpers; display width, printable copy, character references
  width_table.h  Unicode width ranges, generated by gen_width_table.py
  tui.c          notcurses front-end: modes, input, drawing, event loop
  main.c         glance entry (TUI)    ·   main_render.c   glance-render entry (CLI)
  version.h      the version: what --version, MCP and the release tag say
scripts/check.py the one gate (make check): build, tests, sanitizers, lints
scripts/dist.sh  the download: glance with its libraries inside, from pinned sources
.agents/skills/  development skills; verify-glance drives the TUI
tests/e2e/       end-to-end scenarios (one per automated feature) + run.py, e2e.py (make test)
tests/preview_ui_test.m   native-preview WebKit suite (make test-ui)
feature/         MAP.md — every feature, one `## ID` section each
review/          one review note per feature: how it is judged + its checks
testdata/        sample.md showcase + an example vault/
```

## Invariants (do not break)

- **One model, many sinks.** The renderer emits a structured `Doc`;
  `doc_ansi.c`, `tui.c`, and the agent projections (`section.c`/`context.c`)
  consume it. Add rendering features in `render.c`, never in a sink, so the
  CLI, TUI, agent reads, and tests stay consistent. The one exception is
  `doc_html.c`: the `Doc` is width-wrapped into terminal lines, so the HTML
  export (and the native preview built on it) re-runs md4c with its own
  callbacks to emit semantic, reflowable HTML, sharing the theme palette and
  `highlight.c`. A rendering feature that should appear in HTML has to be
  added there as well.
- **MCP tools reuse the exact CLI exports.** `mcp.c` runs the same functions of
  `agent.h` (in `agent.c` and `agent_context.c`) and captures their stdout, so the CLI
  and MCP surface never drift — change behaviour there, never in two places.
- **A list an agent gets is built with `limit.c`.** `list_entry` / `list_done` bound it and
  `list_print` says what was cut, so a new command cannot flood its reader or cut in silence.
  Put the entries in order of use first.
- **The untrusted-input boundary is the MCP server.** `json.c` caps parse
  depth and `mcp.c` validates UTF-8 on output and keeps every tool inside one folder
  (`args_inside` and `fence.c`: a new path argument, or a path taken from a note, must pass it); keep new MCP input paths
  defensive (the audit that shaped this: `docs/archive/REVIEW.md`).
- **The vault is a folder.** Reading never requires setup: no index file, no
  metadata. `vault.c` finds the root by walking up to a `.git`/`.obsidian`
  marker and scans it recursively; bare `[[names]]` resolve across the
  whole tree, the note in the same folder first. An answer for an agent is made from
  `NOTES_SHARED`, without what `.gitignore` lists; the Reader reads `NOTES_ALL`, or a link
  could seem dead and a note missing to the person who wrote them. (`--seed` scaffolds plain notes for a new brain; it creates no
  index and changes nothing about how a vault is read.)
- **A name means one thing everywhere.** Every link goes through `graph_resolve` (the
  Reader's through `graph_follow`, which adds files the scan does not list), every note an
  agent names through `graph_named`, both on `name_rank`; every heading through
  `heads_match`. What means several things is refused by `ambiguous.c`, never picked; only
  a link gets the nearest note, and the doctor says so.
- **Cursor sync is offset-based and exact.** `render.c` records each visual
  line's source line during the parse (`source_line` → `Line.source_line`);
  `source.c` recovers the original line across inserted blanks.
  Consecutive source lines md4c merges into one paragraph (soft break) share
  the first line's number — the inherent limit of a *rendered* preview, not a
  fixable bug.
- **A note is read in one way.** Reader, outline, `--section`, `--context`, HTML export
  and `--edit` all go through `source_open` / `source_parse`, and headings come only
  from `Source.head`. Never call `md_parse` on a note elsewhere to find structure, and
  never decide from the bytes of a line what it is. Which
  lines a title takes comes from where its paragraph began (`Source.began`), never from
  where its visible text is: a picture shows none. A heading in a quote or a list item
  belongs to the section around it (`heads_next`). Links are the exception: `vault.c`
  reads them from the source as it is, but for the `!` of an `![[embed]]`, which md4c does
  not know: it is masked in a copy of the same length.
- **An agent gets the file's own bytes.** A section goes out as `source_lines` of
  `Head.line` to `Head.last`, never as drawn text, and JSON escapes its control characters
  (`json_text`). What is searched stays the drawn text. Line numbers in an answer are lines
  of the file, from 1.
- **The renderer draws only from a clean copy.** `source_open` first copies the
  note through `u8_clean`, so no control byte, NUL or broken UTF-8 reaches a sink.
  Text that enters a run any other way (a decoded character reference) goes through
  the same rule in `u8_entity`.
- **The file watcher watches the parent directory**, not the file — atomic
  saves use `rename`, which would break an inode-level watch.
- **The TUI owns SIGWINCH.** `NCOPTION_NO_WINCH_SIGHANDLER` + a self-pipe
  polled beside input; on wake it calls `notcurses_refresh` and reflows once.
  Don't hand resize back to notcurses — its `NCKEY_RESIZE` never reaches an
  external poll loop (see `memory/lessons.md`).
- **Legacy keyboard mode is the default; enhanced is opt-in.** `tui.c`
  disables the kitty keyboard protocol at init (`term_kbd_reset`) because some
  terminals leaked its sequences on exit. `keyboard = enhanced` in the config
  (or `GLANCE_KEYBOARD=enhanced`) keeps the protocol active so Option/Cmd
  chords carry real modifier bits; teardown always pops it either way. Don't
  flip the default without testing exit in real terminals (iTerm2 especially).
- **A note changes only under its lock.** `--edit` holds `note_lock` from reading the file
  to replacing it, and compares `--if-rev` in between, never before; the TUI saves through `note_save`, which also refuses a file that is not
  the version last seen (`App.seen`), that it cannot read, or that somebody else has just
  created. `--create` needs no lock because `atomic_create` puts the whole file where nothing
  is, or fails. Never write a note in another way.
- **The editor's text is the truth in every mode.** `App.ed` lives as long as the note is
  open; `App.src` is a copy of it for rendering. A new text enters through `editor_adopt`,
  so that undo covers it, and `editor_dirty` is the only answer to "is it saved?".
- **`atomic_write` is never called with an empty path** (stdin input has no
  path; the UI prevents saving in that case).
