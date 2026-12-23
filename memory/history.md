# History

> How the project got here — the arc in milestones, distilled from the git
> log and the PRs. For the *why* behind each turn, see [[decisions]].
> Chronological, oldest first; one `##` per milestone.

## 2026-05-20 — Born as a Go TUI

bubbletea + glamour/goldmark. The first weeks were bug-fix batches
(code-fence completion, preserved blank lines, `:q` discipline, code-block
colors) and editor polish (word jumps, single-Esc exit, a 1:1
source↔rendered row map to sync reader and editor).

## 2026-06-14 — Tolerant Markdown + the Go releases

Setext neutralization, space-tolerant bold, the reader↔editor cursor-offset
fix; the module made installable; `v0.1.0`/`v0.1.1` tagged and released
(Go-era). Clipboard yank via vi-style visual select.

## 2026-06-15 — The C rewrite ("glance-c")

Own renderer: md4c → a structured `Doc` of styled runs → sinks (ANSI string,
notcurses cells). Every Go feature re-ported in slices (editor, search, TOC,
atomic save, kqueue reload, Split, help, yank, links, bracket pairing), plus
what Go never had: vault navigation (`[[wikilinks]]`, backlinks, the Ctrl-G
graph explorer) and the first agent JSON exports
(`--outline`/`--links`/`--graph`).

## 2026-06-16 — Migration + the four gaps

The C app promoted to the repo root; Go preserved at the `go-final` tag,
then removed. Same day: syntax highlighting, bordered aligned tables,
source-line cursor sync, inline images (pixel blit), clipboard-image paste
(Ctrl-V). Security/stability audit (AppleScript-injection fix,
symlink-cycle guard) → PR #1. Default branch renamed master → main; the
PR-based workflow starts.

## 2026-06-17 — Reader/editor maturity

Exact offset-based cursor sync (PR #4), heading chips (PR #5), editor
soft-wrap (PR #6), legend sidebar + trackpad scroll + the theme engine + the
Claude Code plugin (PRs #7–#8).

## 2026-06-18 — The agent-native memory layer (the pivot)

DESIGN.md, then four stacked milestones: M1 bounded reads + BM25 budgeted
retrieval (PR #9), M2 MCP server (PR #14 — the original #10 was killed by a
stacked-PR gotcha, see [[lessons]]), M3 semantic-fusion infrastructure
(PR #11), M4 surgical write API (PR #12). An adversarial review hardened the
untrusted-input boundary (PR #13 → docs/archive/REVIEW.md); all docs
rewritten around the two faces (PR #15).

## 2026-06-19 — Feature wave

NBSP TOC fix (PR #16); HTML/PDF export, cross-session live-sync, the Ctrl-P
fuzzy switcher, and four new themes — built on parallel branches, integrated
and senior-reviewed (PRs #17–#20).

## 2026-06-19 — Two bets branched

WYSIWYG Live mode slice 1 (`feat/wysiwyg-inline`, parked after Luca tried
it) and the MiniLM on-device spike (GO verdict) that became
`feat/semantic-minilm`.

## 2026-06-25 — The real semantic tier (on its branch)

llama.cpp as a submodule with a static link, the MiniLM embedder behind the
`Embedder` seam, the persistent `.glance/` cache, model
download-on-first-use, k-hop graph-expansion retrieval. Paper direction set
([[decisions]]).

## 2026-07-01 — Environment fixes + this memory

The `make test` asan probe and the SIGWINCH self-pipe resize fix (PR #21);
docs reorganized to one source per fact and this memory vault created
([[status]]).

## 2026-07-02 — Eddie's claim-store spike lands on a branch

`feature/claim-store`: a pre-registered research spike (Python, purely
additive) testing knowledge-as-claims against a flat document pile over real
Wikipedia edit streams. Gate 3 replicated (the store cuts in-context
contradictions 15–26pp under a stale pile, at 0.62–0.76× tokens); the
hot-node gate never produced a measurement. Analyzed end-to-end 2026-07-10 —
verdict in [[decisions]]: research to finish, not a brain replacement.

## 2026-07-10 — Full-code re-read + the vault doctor

All 34 modules re-read end to end (four parallel reviews: rendering, TUI,
agent layer, tests/docs/plugin) and the state distilled back into this
vault. `--doctor` / `vault_doctor` shipped as the memory protocol's
mechanical check (28th suite), and [[MEMORY]] gained the explicit
update/fill/delete trigger table.

## 2026-07-10 — feat/seed: the brain gets a birth command

Stacked on feat/doctor: `--seed` / `vault_seed` scaffolds a repo's `memory/`
vault additively and emits repo facts + a fill plan, with doctor-clean as
the done-check (DESIGN.md §9/M5, the 29th suite). Phase 2 — the plugin skill
that executes the fill — is next.

## 2026-07-11 — The dogfood pass

Doctor used in anger (adversarial vault + seed's own fill plan): five
false-positive/negative classes fixed, distinct-note degree, `unreadable`
flag, `summary.clean` + exit codes, and `--edit before`. The rehearsal now
runs seed → fill → doctor exit 0 end to end; the why: [[decisions]].
Landed on main via PRs #24 (doctor) and #25 (seed).

## 2026-09-16 — Native macOS preview

PR #27 brings the native preview to main: glance FILE --ui launches a read-only AppKit/WebKit companion, follows macOS appearance by default, and ships through the normal build/install/release path. Thirty unit suites pass locally and in CI; native WebKit tests pass locally and the user verified the window. Details: [[status]] and [[decisions]].

## 2026-09-18 — Native app identity

PR #28 brings the approved paper-eye logo to the native preview on main, including Retina sizes and bundle timestamp refreshes so macOS notices icon updates. Local build, unit/WebKit tests, installed-app checks and GitHub CI pass; details: [[status]] and [[lessons]].

## 2026-10-26 — Finder Markdown integration

PR #29 makes Glance selectable as a Markdown viewer in Finder and adds native document-open events, independent windows and the standard Open panel. CLI themes and last-window termination remain intact. All 30 UBSan suites and the expanded native tests pass; installed-app registration and opening a real document were verified, and the user confirmed the fix. Details: [[status]] and [[decisions]].

## 2026-11-05 — Linux

PRs #30 and #31 bring glance to Linux: an inotify watcher and notcurses 3.0.7 compatibility for the TUI, then a GTK4/WebKitGTK `glance-preview` behind the same `--ui`. Verified on Ubuntu 24.04. Details: [[status]], [[decisions]] and [[lessons]].

## 2026-11-18 — The README turns to the agent

PR #32 rewrites the front page around the memory layer and its token receipt, moves the reader reference to `docs/READER.md`, and through its review surfaces the unbounded `--context` default. Details: [[decisions]] and [[status]].

## 2026-12-17 — Unit tests give way to end-to-end scenarios

The 30 C suites are replaced by 11 end-to-end scenarios traced to a feature map and per-feature review notes; `make test` drops from 22 s to about 1 s. Details: [[decisions]] and [[status]].

## 2026-12-21 — The repo turns agent-native

`make check` becomes the one gate, `verify-glance` lets agents drive the TUI, and AGENTS.md shrinks to a guide that routes. Why: [[decisions]].

## 2026-12-23 — Cheaper, and measured

A search answers with a short overview (PR #55); a sealed exam puts it at 35 to 52% fewer tokens than file search, as often right (table in the README); ranking by meaning is measured and left out, so PR #26 closes unmerged. Why: [[decisions]].
