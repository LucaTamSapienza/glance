# AGENTS.md

The canonical guide for working in this repository — human or agent, whatever
tool you drive. `CLAUDE.md` imports this file; nothing written here has a
second copy anywhere else.

**Start here:** the project's living state (what's done, what's in flight,
what's open, why past choices were made) is the memory vault at
[`memory/`](memory/MEMORY.md) — read its index before non-trivial work. This
file is the *rules*; the memory is the *state*.

## Looking things up? Use glance — and quote the receipt

glance is itself a tool for agents, and this repo eats its own cooking. When
you need project information — the current state, a past decision, the
design, the docs — **query it with glance instead of reading whole files**:

```sh
./glance --context "your question" memory/ --budget 2000   # state, decisions, lessons, history
./glance --context "your question" docs/ --budget 3000     # design, MCP wiring, specs
./glance --section "memory/status.md#Open"                 # exactly one section
./glance --outline docs/DESIGN.md --depth 2 --abstract     # structure before content
```

(`make` first if `./glance` isn't built; always run it synchronously — never
in the background, see the gotcha under *Build, test, run*.)

Every retrieval carries a **token receipt** — `{used_tokens, raw_tokens,
saved_pct}`. **When you report what you found, say what the lookup saved**
(e.g. "glance: 483 of 2,281 tokens — 78% saved"). The receipt is the
product's headline number, so every answer doubles as a live demo of the
agent-memory layer ([docs/DESIGN.md](docs/DESIGN.md)).

Fall back to reading files raw only where glance doesn't help: source code,
non-Markdown files, or when you genuinely need a whole file verbatim.

## What this project is

**glance** — a terminal Markdown reader/editor for macOS, written in **C**,
that doubles as an **agent-native memory layer** over a Markdown vault. Two
faces over the same files:

- **User-side** — a rendered TUI with three modes: Reader (rendered preview
  with a block cursor), Insert (full-screen raw editor), Split (editor + live
  preview); plus vault navigation (`[[wikilinks]]`, backlinks, a graph
  explorer, a fuzzy switcher), themes, search, and HTML/PDF export.
- **Agent-side** — token-cheap bounded reads, budget-aware retrieval with a
  token receipt, an MCP server (`glance mcp`), and a surgical write API, so an
  agent reads and maintains a vault for a fraction of the tokens.

The renderer is owned end-to-end: md4c parses Markdown into a structured `Doc`
(lines of styled runs), which every sink consumes — an ANSI serializer, a
notcurses cell blitter, an HTML emitter, and the agent layer's bounded
projections. No glamour, no black box.

> The repository was originally a Go program; that implementation now lives
> only in git history, at the `go-final` tag (`git checkout go-final`). All
> work happens in `src/`.

## Build, test, run

```sh
make                 # build ./glance (TUI) and ./glance-render (CLI)
make test            # every end-to-end scenario (tests/e2e) on the built binaries, ~1 s
make test SAN=1      # the same scenarios on UBSan (+ ASan where it can start) builds
make test-ui         # native-preview WebKit suite (macOS GUI session, not in CI)
make install         # copy both binaries to $(PREFIX)/bin (default /usr/local)
make clean           # remove binaries and build artifacts

./glance --help                         # full usage + every key binding (both sides)
./glance testdata/sample.md             # user-side: open in the TUI
./glance-render -w 80 testdata/sample.md   # render to ANSI on stdout (-l = light)
cat note.md | ./glance                  # piped stdin: render to stdout

# agent-side (JSON on stdout; retrieval carries a token receipt)
./glance --context "Q" ./testdata/vault --budget 4000   # budgeted retrieval bundle
./glance --section "file.md#Heading"    # one section + receipt
./glance --outline file.md --depth 2 --abstract
./glance --edit file.md append "Tasks" "- new"          # surgical write (atomic)
./glance --seed .                       # scaffold a memory vault (brain) + fill plan
./glance mcp                            # MCP server over stdio (Claude Desktop, etc.)
```

Requires `md4c`, `notcurses`, `pkg-config` (`brew install md4c notcurses pkg-config`),
and Python 3.9+ (standard library only) for `make test`.

- `make test SAN=1` builds both binaries under `build/san/` with
  `-fsanitize=address,undefined` — or `undefined` alone when
  `tests/e2e/sanitizers.sh` finds that an AddressSanitizer binary can't start
  (asan's runtime deadlocks at init on macOS 26; the story:
  [`memory/lessons.md`](memory/lessons.md)) — and runs the same scenarios
  with `-fno-sanitize-recover`, so undefined behaviour aborts. CI
  (macos-latest) runs `make test SAN=1`.
- **Tests are end-to-end only: do not write unit tests.** Every test drives a
  built binary (`glance-render`, the `glance` CLI, `glance mcp`) and checks
  only what a person or agent can observe: output, exit status and files on
  disk. Features with automated checks (11 today: the `RND-*` renderer and
  `AGT-*` agent features) have one scenario file each, `tests/e2e/<ID>.py`,
  asserting the automated checks of its `review/` note by ID; the eight
  `RDR-*` TUI features are by hand, and `PRV-UI` is the WebKit suite. `make test` stays green, and CI runs it
  under sanitizers.
- The TUI is not driven by tests: verify TUI changes by hand in a real
  terminal, against the `[manual]` checks in the `review/RDR-*.md` notes. The
  native preview keeps its WebKit suite (`make test-ui`, `PRV-UI`).

> **Gotcha:** never run `./glance …` as a background command or with `&` — a
> backgrounded glance spins at 100% CPU (no controlling tty). Run agent CLIs
> synchronously; each finishes in well under a second.

## Architecture

```
src/
  render.h/.c    md4c -> structured Doc (lines of styled runs); headings/links tagged
  doc_ansi.c     Doc -> ANSI string (render CLI + tests)
  doc_html.c     Markdown -> self-contained themed HTML (md4c SAX sink; reuses highlight.c)
  export.c       export a file to HTML, or PDF via a detected external converter
  preprocess.c   tolerant-Markdown fix-ups before parse (bold tighten, setext)
  search.c       case-insensitive full-text search over a Doc
  toc.c          table of contents from the tagged heading lines
  editor.c       rune-aware line-array text buffer
  completion.c   bracket auto-pairing (no backtick/fence pairing)
  fuzzy.c        subsequence fuzzy match + ranking (the Ctrl-P file switcher)
  legend.c       Reader key-sidebar layout (width split, aligned rows)
  progress.c     Reader scroll/progress HUD logic (percent, ride-along, spinner)
  theme.c        color themes: built-in palettes, chrome derivation, config parser
  highlight.c    spec-driven per-language code highlighter (token classes)
  image_size.c   pixel dimensions from an image header (aspect-ratio sizing)
  fs_save.c      atomic write (temp file + rename, preserve mode)
  fswatch.c      kqueue watch of the parent directory
  clipboard.c    pbcopy + open (system clipboard / opening links)
  vault.c        vault scan + wikilink resolution (the folder is the vault)
  graph.c        vault link graph (shared by --graph and the Ctrl-G explorer)
  # agent-memory layer:
  section.c      heading anchor -> subtree + abstract projection (bounded reads)
  receipt.c      token-cost estimate + saved-% receipt
  bm25.c         Okapi BM25 lexical ranking index (the retrieval core)
  embed.c        embedding seam: Embedder interface + a hashing default + cosine
  context.c      budget planner: score order, diversity, coarse-to-fine, manifest
  edit.c         surgical source edits: section append/insert/replace, frontmatter
  doctor.c       vault hygiene facts: note size/age, link degree, dangling links
  seed.c         brain scaffolding: vault note templates, repo facts, fill plan
  json.c         a small dependency-free JSON parser (for the MCP server)
  mcp.c          MCP server over stdio (JSON-RPC 2.0): the agent-memory tools
  agent.c        JSON exports + retrieval/write orchestration (all --… subcommands)
  util.c         shared UTF-8 + whole-file helpers; terminal display width
  width_table.h  Unicode width ranges, generated by gen_width_table.py
  tui.c          notcurses front-end: modes, input, drawing, event loop
  main.c         glance entry (TUI)    ·   main_render.c   glance-render entry (CLI)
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
- **MCP tools reuse the exact CLI exports.** `mcp.c` runs the same `agent.c`
  functions and captures their stdout, so the CLI and MCP surface never
  drift — change behaviour in `agent.c`, never in two places.
- **The untrusted-input boundary is the MCP server.** `json.c` caps parse
  depth and `mcp.c` validates UTF-8 on output; keep new MCP input paths
  defensive (the audit that shaped this: `docs/archive/REVIEW.md`).
- **The vault is a folder.** Reading never requires setup: no index file, no
  metadata. `vault.c` finds the root by walking up to a `.git`/`.obsidian`
  marker and scans it recursively; bare `[[names]]` resolve by stem across the
  whole tree. (`--seed` scaffolds plain notes for a new brain; it creates no
  index and changes nothing about how a vault is read.)
- **Cursor sync is offset-based and exact.** `render.c` records each visual
  line's source line during the parse (`src_line_at` → `Line.source_line`);
  `preprocess_map` recovers the original line across inserted blanks.
  Consecutive source lines md4c merges into one paragraph (soft break) share
  the first line's number — the inherent limit of a *rendered* preview, not a
  fixable bug.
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
- **`atomic_write` is never called with an empty path** (stdin input has no
  path; the UI prevents saving in that case).

## Conventions (non-negotiable)

- **Documentation style.** Every function is preceded by a `/* ... */` comment
  in **English** stating what it does. Inline comments only when strictly
  necessary; the code should read cleanly on its own.
- **vi-style keys:** `i` = Insert, `e` = Split, `Esc` = Reader. Do not swap.
- **No backtick / code-fence auto-pairing.** Brackets `[ ( {` auto-close;
  fences are typed by hand.
- **Commits credit the author only** — never add a `Co-Authored-By` or any
  assistant trailer in this repo.

## Features and reviews

`feature/MAP.md` lists every feature as a `## ID — name` section (IDs like
`AGT-EDIT`); the **owner writes** what it is for and how it is reached.
`review/ID.md` holds the owner's *How I judge it* — their thought process for
deciding the feature behaves correctly — and, below it, a `## Checks` list the
agent derives: stable IDs `ID-1`, `ID-2`…, each observable from outside and
quoting the sentence it comes from. A check line is `- ID-n  text`; add `[manual]`
(done by hand in a real terminal) or `[ui]` (`make test-ui`) after the ID when
no scenario can run it.

- Only the `RND-*` and `AGT-*` features are automated; `RDR-*` are by hand and
  `PRV-UI` is the WebKit suite. A feature with automated checks has `tests/e2e/ID.py` with a `run(t)` that
  asserts every automated check once: `t.check("ID-n", condition)`. Helpers are
  in `tests/e2e/e2e.py`; `tests/e2e/run.py` runs all scenarios in parallel.
- `run.py` lints the trace on every `make test`: a map section needs a note, an
  automated check needs an assertion and the reverse, a scenario needs a
  section. Notes with `intent: agent-draft` are listed as a warning.
- **The agent never edits the owner's sections** (the map entries and *How I
  judge it*). When the owner changes them, update `Checks` and the scenario in
  the same change. Before a scenario counts, show each of its checks failing
  once on a build with that behaviour broken, then passing.
- Adding a feature: a map section, a review note, a scenario. Changing behaviour:
  change the note's checks and the scenario with it.

## Memory protocol

The living state lives in `memory/` — a glance vault of small notes
(`status`, `decisions`, `lessons`, `history`) behind the index
`memory/MEMORY.md`. It replaced the old STATUS.md / context.md pair on
2026-07-01.

- **Before starting:** read the index, or ask the vault directly —
  `./glance --context "your question" memory/ --budget 2000`.
- **After any non-trivial change** (new behaviour, bug fix, refactor, new or
  retired files): update `memory/status.md` in the same change; add a dated
  entry to `memory/decisions.md` when you settled something a future session
  could second-guess; add to `memory/lessons.md` only what was empirically
  surprising. Agent-layer design shifts also update `docs/DESIGN.md`
  (milestones §9, open questions §11).
- **Distill, don't append.** Rewrite stale lines, merge duplicates, delete
  the superseded — git history is the archive. Keep each note under ~150
  lines, with absolute dates.
- **After touching the vault, lint it:** `./glance --doctor memory/` flags
  oversized (>150 lines) and stale (>45 days) notes, orphans, dangling
  `[[wikilinks]]` and leftover TODO markers — fix what it flags before you
  finish. The full trigger table (when to update, fill, or delete which note)
  lives in `memory/MEMORY.md` and is part of the protocol.
- Skip the update only for typo-level edits.

## Where everything else lives

- [`README.md`](README.md) — the product front page. It leads with the
  agent-memory layer (token savings, how retrieval works, wiring into Claude)
  and keeps the reader to a short section.
- [`STRATEGY.md`](STRATEGY.md) — the vision: the accept/resist test for whether
  a change belongs.
- [`docs/READER.md`](docs/READER.md) — the user-side reference: reader/editor,
  macOS preview, every key binding, themes, export.
- [`memory/`](memory/MEMORY.md) — living state: status · decisions · lessons.
- [`feature/MAP.md`](feature/MAP.md) and [`review/`](review/) — the feature map and
  how each feature is judged; the tests trace to them.
- [`docs/DESIGN.md`](docs/DESIGN.md) — the agent-memory north-star, milestones,
  open questions.
- [`docs/MCP.md`](docs/MCP.md) — wiring the MCP server + the tool reference.
- [`docs/specs/`](docs/specs/) — dated design specs for shipped user-side
  features (legend sidebar, themes, picker, scroll HUD, plugin).
- [`docs/archive/`](docs/archive/) — completed one-time reports: the M1–M4
  handoff and the adversarial review. Historical; their findings are folded
  into the code and this file.
- `commands/`, `skills/`, `.claude-plugin/` — the Claude Code plugin (wraps
  the *installed* `glance`; `make install` first).
