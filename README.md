<p align="center">
  <img src="macos/Glance.png" alt="glance logo: a paper eye with a mint cursor" width="160">
</p>

<h1 align="center">glance</h1>

<p align="center">
  <b>A memory layer that lets your agent read a Markdown brain with a third fewer tokens.</b><br>
  Local, written in C, no index to build. It is also a terminal reader and editor for the same files.
</p>

---

You keep a brain in Markdown: an Obsidian vault, an LLM wiki, a `memory/`
folder in a repo. Notes are split by headings and connected by `[[wikilinks]]`,
so the folder is really a graph. When an agent such as Claude needs one fact
from it, it usually greps and then loads whole files. That costs thousands of
tokens per question, and the agent never sees how the notes connect.

glance sits between the agent and the folder. The agent asks a question and
gets an overview: the passages that answer it, each with its note and lines, the
next matches in one line each, and how many more there are.

## See it work

This repository keeps its own brain in [`memory/`](memory/MEMORY.md): five
notes, about 11,500 tokens. Ask it a question from a clone of the repo (with
glance [installed](#install), or after `make` as `./glance`):

```sh
glance --context "why is the default keyboard mode legacy?" memory/ --budget 800
```

```
== decisions.md:116-122 > 2026-07-01 — Enhanced keyboard is opt-in; legacy stays the default
`keyboard = enhanced` keeps the kitty protocol active so Option/Cmd chords
carry real modifier bits. Legacy stays the default because the protocol once
leaked onto the shell at exit (iTerm2 — mechanics and un-wedge recipe: …

== lessons.md:61-70 > The kitty keyboard stack can outlive the app (iTerm2)
Reproduced live 2026-07-01: after an enhanced-mode glance session on iTerm2, …

… 2 more passages …

Also, in one line each:
lessons.md:57 > Terminals encode Ctrl-chords three different ways: alt+Left/Right (in enhanced mode via kitty; …
status.md:111 > Open: planes are the right fix); flip enhanced keyboard on by default only after
… 7 more …

8 more sections match less well. Search again with other words if something is missing. (780 of 13613 tokens)
```

(Snapshot from 2026-12-23, shortened here where you see `…`.) The answer is an overview the
agent chooses from:

- **The best passages come in full**, in the note's own words, each under its file, lines and
  heading. Of a section too long to fit, only the lines that match.
- **The next matches take one line each.** The agent opens what it needs, with
  `glance --section "memory/lessons.md#Terminals encode Ctrl-chords three different ways"`.
- **The last line says what is missing**: how many more sections match, and what the answer cost
  against reading every note in the folder. An agent that searches by itself would not read
  them all, so take that figure as the size of the folder and not as what you save. Token
  counts are estimates from bytes and words, not a tokenizer.

An answer stops at 1,200 tokens unless `--budget` says otherwise. When nothing comes back it
says why: `no results`, or a budget too small for any match. A program that wants every field
asks for `--json`.

## Is it cheaper? Measured

The same agent answered the same 64 questions twice, once with glance and once with plain file
search (grep, glob and read), over two real vaults of about 900 and 470 notes, mostly in Italian
and English. The questions were made to be hard: rules with exceptions, facts spread over several
notes, complete lists, notes that disagree, things the notes do not say.

| Per question | Tokens | Cost | Time | Fully right |
|---|---|---|---|---|
| Claude Fable 5.2, file search | 75,000 | $0.33 | 19 s | 62 of 64 |
| **Claude Fable 5.2, glance** | **36,000 (−52%)** | **$0.18 (−45%)** | **15 s** | 63 of 64 |
| Claude Opus 5.6, file search | 82,000 | $0.22 | 18 s | 63 of 64 |
| **Claude Opus 5.6, glance** | **54,000 (−35%)** | **$0.16 (−28%)** | **14 s** | 63 of 64 |
| Claude Sonnet 5.6, file search | 104,000 | $0.10 | 18 s | 63 of 64 |
| **Claude Sonnet 5.6, glance** | **62,000 (−40%)** | **$0.07 (−29%)** | **14 s** | 62 of 64 |

Tokens are all that the model read and wrote in the whole session, tool descriptions included, and
cost is at API prices. With 95% confidence the token saving is 43 to 59% for Fable, 25 to 44% for
Opus and 28 to 52% for Sonnet. The answers were graded blind by two other agents, a third settling
what they disagreed on.

What this does not show: glance did not make these models more often right, as all three got nearly
everything right anyway. The smaller Haiku 5.5 used 19% fewer tokens on average, a difference that
may be chance, and was fully right 55 times against 53 but plainly wrong 7 times against 4. The
notes are private, so the questions cannot be published. (2026-12-23.)

## How it works

```mermaid
flowchart TB
    A["Agent<br/>Claude Code · Claude Desktop · Cursor"]
    H["You<br/>terminal reader and editor"]
    V[("Vault<br/>a folder of .md files<br/>headings + wikilinks")]

    subgraph G["glance"]
        S["1 · Scan<br/>split notes into heading sections,<br/>build the link graph"]
        R["2 · Rank<br/>BM25 + link-graph prior"]
        P["3 · Pack under the budget<br/>spread across notes,<br/>section, extract or abstract"]
        O["4 · Answer<br/>best passages in full,<br/>the next in one line each"]
        S --> R --> P --> O
        W["Write<br/>one section, atomic save"]
    end

    A -->|"question + token budget<br/>(MCP or CLI)"| S
    V -->|"read on every call,<br/>no index"| S
    O -->|"no more than the budget"| A
    A -.->|"operation + heading + text"| W
    W -.-> V
    H <-->|"read · edit"| V
```

1. **Scan.** The folder you pass is the vault. glance reads every `.md` file
   under it on each call, splits each note into sections at its headings, and
   resolves `[[wikilinks]]` into a graph. There is no index file and no setup
   step.
2. **Rank.** Sections are scored with BM25 and that score is fused with a
   prior from the link graph, so among the matching sections, those in notes
   linked to strong matches rank higher.
3. **Pack.** Retrieval is not top-k. glance fills the token budget, spreading
   it over several notes instead of spending it all on one. Of a section too
   long to fit it gives the lines that answer, before leaving it out.
4. **Answer.** The result is an overview in plain text: the best passages, the
   next matches in one line each, and how many more there are.

The same engine serves narrower reads (one section, an outline, a note's
neighbours in the graph) and a write path that changes one section at a time,
so the agent can keep the brain up to date as well as read it. Retrieval is
lexical and graph-based by default, which makes it deterministic and keeps it
on your machine. The rationale is in [docs/DESIGN.md](docs/DESIGN.md).

## Use it with Claude

Install glance first ([Install](#install)), then pick how the agent reaches it.

**MCP server.** `glance mcp` speaks JSON-RPC 2.0 over stdio and exposes every
read and write as a native tool.

```sh
claude mcp add -s user glance -- glance mcp     # Claude Code: the project it is opened in
claude mcp add -s user notes -- glance mcp --root ~/notes   # one vault, from any project
```

```json
{ "mcpServers": { "glance": { "command": "glance", "args": ["mcp", "--root", "/Users/you/notes"] } } }
```

The JSON form is for Claude Desktop, Cursor and other MCP clients. The tools
reach nothing outside the folder after `--root`, or without it the one glance is
started in. They are `vault_context`, `vault_section`, `vault_outline`, `vault_neighbors`,
`vault_backlinks`, `vault_since`, `vault_links`, `vault_graph`, `vault_doctor`,
`vault_seed`, `vault_create`, `vault_edit` and `vault_set_frontmatter`; the reference is
[docs/MCP.md](docs/MCP.md).

**Claude Code plugin.** This repository is also a plugin. It adds slash
commands for context, outline, links, graph and preview, and skills that
teach Claude to navigate a vault and preview Markdown through glance instead
of reading files raw. It calls your installed
`glance`.

```sh
claude plugin marketplace add LucaTamSapienza/glance
claude plugin install glance
claude plugin marketplace update glance && claude plugin update glance     # later: what is new
```

**Plain CLI.** Any agent with a shell can call `glance --context …` directly.
One line in the repo's agent instructions is enough:

```markdown
To look something up in `memory/`, run
`glance --context "your question" memory/ --budget 2000` instead of reading whole files.
```

### Give a repo a brain

```sh
glance --seed [DIR]      # scaffold memory/ at the repo root, additively (DIR defaults to .)
```

`--seed` finds the repo root and creates `memory/`: an index that doubles as
the maintenance protocol, plus `status`, `decisions`, `lessons` and `history`
notes. It prints repo facts, a step-by-step **fill plan** for the calling
agent, a `wire_snippet` for the repo's agent instructions, and the done-check.
glance writes the structure and the agent fills in the knowledge; the brain is
ready when `glance --doctor memory/` exits 0. Existing files are never
touched, so re-running is safe.

## Agent commands

Every command prints JSON to stdout, except `--context`, which answers in plain
text unless you add `--json`. `--context` and `--section` also say what the
answer cost.

### Reads

```sh
glance --context "QUERY" DIR [--budget N] [--json]   # the overview (above)
       [--in FOLDER] [--where KEY=VALUE]... [--since DATE]  #   only over some notes
glance --section "FILE#Heading"        # one heading's subtree, as in the file, + a receipt
glance --outline FILE [--depth N] [--abstract]           # heading tree, bounded
glance --neighbors "Note" DIR [--depth H]                # link-graph neighbourhood
glance --backlinks "Note" DIR [--context]                # who links here (+ the line)
glance --since TS DIR                  # notes changed after a Unix timestamp
glance --links FILE                    # a file's outbound links
glance --graph DIR                     # the vault's link graph, most connected first
glance --doctor DIR                    # vault hygiene: oversized/stale/orphan/
                                       #   unreadable notes, dangling links, TODO
                                       #   markers; exit 0 clean / 2 findings
```

A cheap way to explore an unfamiliar vault is coarse to fine: `--outline` with
`--abstract` to see a note's structure, then `--section` for the one part that
matters, then `--neighbors` to follow the graph from there.

A list (`--outline`, `--neighbors`, `--backlinks`, `--since`, `--links`, `--graph`,
`--doctor`) stops at about 4,000 tokens, what matters most first; when it was cut, `total`
and `shown` say so. `--limit N` shows the first N entries, `--limit 0` all of them.

`--context` stops at 1,200 tokens, or at 4,000 with `--json`; pass `--budget` to
fit the answer you need. `--budget 0` lifts the cap: glance then returns every matching
section, and because sections nest that can cost more than reading the files.

What `.gitignore` lists, such as a `private/` folder or `node_modules/`, is left out
of every answer about a folder, unless you name that very folder. The reader still
shows you all your notes.

glance matches words, not meanings, on purpose: ranking by meaning needs a model
to download and an index to redo at every edit. The agent already knows the
synonyms and the other language, so when an answer is missing it searches again
with other words.

### Writes

The agent states the operation and the heading; glance edits that section and
saves atomically (temp file + rename), preserving all other formatting. It
never rewrites a whole file.

```sh
glance --create FILE "text"                  # a new note; an existing file is refused
glance --edit FILE append|insert|replace|before "Heading" "text"
glance --set-frontmatter FILE KEY VALUE
glance --set-frontmatter FILE tags '["a","b"]' --json   # a list, a number, true or false
```

The heading is matched by text or slug, and headings inside fenced code are
ignored. A heading that appears twice is refused rather than guessed, with a name for
each one: `"1.2 > Added"` is the `Added` under `1.2`. `--section` takes the same names. `before` inserts the text immediately above the heading, which is how
to add a new entry to a dated, ordered log.

`--section` and every write print `rev`, the revision of the note. Pass it back as
`--if-rev REV` to `--edit` or `--set-frontmatter`: if somebody has changed the note
since, nothing is written.

## Also a reader for humans

The files your agent reads are the files you read. glance opens them in a
rendered terminal UI with syntax-highlighted code, aligned tables and inline
images, in three vi-style modes: Reader, Insert (`i`) and Split with a live
preview (`e`). It navigates the vault the way the agent does: `Enter` follows
a `[[wikilink]]`, `b` lists backlinks, `Ctrl-G` opens the graph explorer and
`Ctrl-P` a fuzzy file switcher.

```sh
glance notes.md                   # the terminal reader and editor
glance notes.md --ui              # a read-only native preview window (macOS, Linux)
glance --export notes.md out.pdf  # themed HTML or PDF
cat notes.md | glance             # render to stdout
```

Themes, the macOS and Linux preview, "Open With" integration and every key
binding are in
[docs/READER.md](docs/READER.md); `glance --help` prints the full usage.

## Install

For a Mac with an Apple chip, or Linux on x86-64 or ARM (Ubuntu 22.04, Debian 12 or newer).
Everything glance needs is inside the download:

```sh
mkdir -p ~/.local
curl -fL "https://github.com/LucaTamSapienza/glance/releases/latest/download/glance_$(uname -s)_$(uname -m).tar.gz" |
  tar -xz --strip-components=1 -C ~/.local
glance --version     # ~/.local/bin has to be on your PATH
```

On a Mac use this command and not the browser: macOS blocks what a browser downloads unless it
carries a paid Apple signature. Export to PDF goes through Chrome, WeasyPrint or wkhtmltopdf. On
Linux the clipboard and opening web links do not work yet, and the preview window (`--ui`) comes
only with a build from source.

### From source

Requires a C11 compiler, Python 3.9+ (only for `make test`), [md4c](https://github.com/mity/md4c),
[notcurses](https://github.com/dankamongmen/notcurses), and `pkg-config`:

```sh
brew install md4c notcurses pkg-config
git clone https://github.com/LucaTamSapienza/glance
cd glance
make                 # builds both CLIs and build/Glance.app on macOS
make test            # end-to-end scenarios against the built binaries, Reader included (~7 s)
make test SAN=1      # the same on sanitizer builds (UBSan, + ASan where it can start)
make test-ui         # native preview integration test (macOS graphical session)
make install         # copy onto your PATH (/usr/local/bin; honours PREFIX/DESTDIR)
```

For a no-sudo install: `make install PREFIX=~/.local` (with `~/.local/bin` on your
`PATH`). On Ubuntu 24.04 the libraries come from `sudo apt install libmd4c-dev
libnotcurses-dev libncurses-dev pkg-config`. The preview app is installed under `PREFIX/libexec/glance/Glance.app`
(`PREFIX/libexec/glance/glance-preview` on Linux).
`make uninstall` removes both binaries and the app, downloaded or built. Building the app also
requires the macOS SDK / Command Line Tools (`xcode-select --install`).

## Why C, and why own the renderer

glance began as a Go program on the Charmbracelet stack (bubbletea + glamour),
and most of that code existed to work around glamour's opacity. It was
rewritten in C to own the whole pipeline:

```
Markdown ──▶ md4c (CommonMark/GFM) ─┬─▶ Doc ──────▶ ┌─ ANSI string      (CLI, tests)
                                    │   (lines of   ├─ notcurses cells  (TUI)
                                    │   styled runs)└─ projections      (agent reads)
                                    └─▶ HTML        (export, native preview)
```

Because glance builds the document model itself, the agent layer can project
the same note at any granularity (full text, one section, an abstract). That
is what makes packing under a budget possible, and a black-box renderer could
not do it. The human and the agent read through one parser, so what you see in
the reader is what the agent is given.

> The original Go implementation lives only in git history, at the
> **`go-final`** tag (`git checkout go-final`).

## Repository layout

```
src/            the C app: renderer + TUI (user-side) + the agent-memory layer
tests/e2e/      end-to-end scenarios for the renderer and agent features (make test)
feature/ review/  the feature map and how each feature is judged
testdata/       sample.md showcase + a small example vault/
memory/         the repo's own agent-curated memory (status · decisions · lessons · history)
docs/           DESIGN.md (agent-memory design) · MCP.md · READER.md · specs/ · archive/
.claude-plugin/ commands/ skills/   the Claude Code plugin
AGENTS.md       how to work in this repo, for humans and agents (CLAUDE.md imports it);
                docs/ARCHITECTURE.md has the module map and invariants
```

## Roadmap and known limitations

Agent-side: a search finds nothing when it shares no words with the note, or is in another
language, so the agent has to think of the other words and search again. User-side: sharper inline images, the enhanced
keyboard protocol on by default (today `keyboard = enhanced` is opt-in),
remote-image fetch, wide-table wrapping. The living list is
[memory/status.md](memory/status.md).

## License

MIT. Part of the glance project by Luca Tamburrano.
