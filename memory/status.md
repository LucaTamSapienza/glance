# Status

> Last updated: 2026-12-21 (`make check` and the TUI driver; the vision in STRATEGY.md; agent-first README, PR #32; Linux port and Linux `--ui` on main since PRs #30 and #31).
> What's done, what's in flight, what's open. Rules live in
> AGENTS.md and invariants in docs/ARCHITECTURE.md, not here.

## On main

Vision (2026-12-17): the Vision section of [STRATEGY.md](../STRATEGY.md) is the accept/resist test for any change; the why of its turns is in [[decisions]].

Tests (2026-12-17, MDR-3/MDR-4): the 30 C unit suites are gone. `make test` runs 11 end-to-end scenarios (`tests/e2e/`, Python stdlib only) against the built `glance`, `glance-render` and `glance mcp` in about 1 s (22 s before); `make test SAN=1` runs them on UBSan builds (ASan where it starts), and CI runs that. `feature/MAP.md` lists 20 features, each with a `review/ID.md` note whose checks the scenarios assert by ID; `tests/e2e/run.py` lints the trace. Eight TUI features (`RDR-*`) have manual checks only, by decision, and `PRV-UI` keeps `make test-ui`. All 20 review notes are `intent: agent-draft`, awaiting the owner's own words. Why: [[decisions]].

Docs (2026-11-18, PR #32): the README leads with the agent-memory layer: a reproducible `--context` demo on `memory/` with its receipt, a Mermaid retrieval diagram, and the Claude wiring (MCP, plugin, CLI). The reader/editor reference lives in `docs/READER.md`.

**User-side** is a complete reader/editor: Reader / Insert / Split modes;
search (`/ n N`); TOC (`t`); atomic save + kqueue (inotify on Linux) live-reload (clean buffers
adopt external edits, dirty ones get an `r`/`k` conflict prompt); charwise and
linewise selection with clipboard yank; `[[wikilinks]]` / backlinks (`b`) /
graph explorer (`Ctrl-G`) / fuzzy switcher (`Ctrl-P`); twelve themes with a
live picker (`T`) and `~/.config/glance/config`; syntax highlighting for 9
languages; bordered aligned tables; inline images with clipboard-image paste
(`Ctrl-V`); key-legend sidebar (`?`); trackpad scrolling + progress HUD; exact
offset-based reader↔editor cursor sync; piped stdin renders to stdout;
punctuation-aware word motion in editor **and** Reader; `keyboard = enhanced`
opt-in (kitty protocol) with a stack-clearing teardown ([[lessons]]); HTML
export (`glance-render --html`) and PDF via a detected converter
(`glance --export`).

**Native macOS preview** (2026-09-16, PR #27): `glance FILE --ui` /
`glance --ui FILE` launches a read-only AppKit/WebKit `Glance.app` and returns
the shell immediately. Reuses `md_to_html`, themes and highlighting; defaults
to `auto`, following macOS light/dark appearance at opening, independently of
the terminal theme. Explicit `--theme NAME` overrides it. Local images resolve
against the document directory; web/mail links open externally. No editing,
live reload or local note navigation. JavaScript is disabled and a preview
CSP blocks frames/forms. `make` builds the companion, `make install` includes
it under `libexec/glance`, and release archives carry it beside the CLI.
Decision: [[decisions]].

**Agent-side** (M1–M4 of docs/DESIGN.md) is shipped: bounded reads
(`--outline`, `--section`, `--neighbors`, `--backlinks`, `--since`,
`--links`, `--graph`), budgeted retrieval (`--context` — BM25 + link-graph
prior, diversity, coarse-to-fine, truncation manifest, token receipt),
surgical writes (`--edit`, `--set-frontmatter`), and the MCP server
(`glance mcp`, tools reusing the exact CLI exports). Hardened after an
adversarial review (docs/archive/REVIEW.md): JSON parser depth cap,
setext-aware edits, fence tracking, frontmatter escaping, surrogate-pair
decoding, UTF-8-validated output. M5 (2026-07-11, PRs #24/#25) mechanized
the memory protocol: `--doctor` / `vault_doctor` — the hygiene report with
dogfood-set semantics (colon/paren markers outside fences, dangling across
embeds/anchors/relative `.md` links, distinct-note degree, `unreadable`),
`summary.clean` and exit 0/2/1 (a CI gate) — and `--seed` / `vault_seed`,
the one-command brain scaffold (additive `memory/` skeleton, repo facts +
fill plan + `wire_snippet` as JSON, doctor exit 0 as the done-check), plus
`--edit before` for surgical dated-log backfills.

**Verified 2026-09-16** (then 30 unit suites, since replaced by the end-to-end scenarios): green locally under UBSan (ASan still
cannot initialize; [[lessons]]) and in CI (macos-latest, PR #27).
`make test-ui` passes locally against real WebKit: rendering, local images,
Unicode filenames, system appearance, explicit themes and unchanged source.
The TUI and clipboard still need hand verification. The release artefact is
darwin_arm64 only and includes the native companion.

Native app icon (2026-09-18, PR #28): the user-approved paper-eye logo with a mint cursor is preserved in `macos/Glance.png`. The build generates a transparent `.icns` with standard/Retina sizes and bundles it through `CFBundleIconFile`; install and release layouts carry it automatically. Installed under `~/.local`; all 30 UBSan suites and `make test-ui` pass, and all 10 icon representations decode correctly. Build/install refresh the outer bundle modification date so Launch Services notices icon changes; the installed app registration was refreshed and a fresh launch resolves the logo ([[lessons]]).

Finder integration (2026-10-26, PR #29): `Glance.app` declares `.md`/`.markdown` as a Markdown Viewer/Alternate and handles Finder open events at launch and while running. Documents use separate windows; reopening a canonical path focuses its existing preview, and a failed file leaves other windows intact. Direct launch offers the native Open panel and File > Open (Cmd-O). Finder instances stay available after the last window closes; CLI instances still quit then, preserving `open -n` lifecycle and explicit themes. Registration leaves the default app unchanged. See [[decisions]].

Verified 2026-10-26: build, expanded native WebKit tests and all 30 UBSan suites pass (the known ASan fallback applies). Installed under `~/.local`; refreshed Launch Services registration makes the app a candidate for Markdown. Opening a real Downloads document through the installed app's Open panel displays its content correctly; the user confirmed the fix.

Linux preview (2026-11-05, PR #31): `--ui` on Linux spawns `glance-preview` (beside the CLI or `../libexec/glance/`, detached via `posix_spawn` + setsid), a GTK4/WebKitGTK 6.0 `GtkApplication` (`dev.glance.Preview`, HANDLES_OPEN): one instance per session over D-Bus, the theme travels as the open hint, one window per canonical path, Ctrl-O/W/Q, JS off + the macOS CSP, ephemeral network session, `auto` from the settings portal `color-scheme`. Built only when the GTK/WebKit dev packages exist; `make install` adds `glance.desktop`. On Ubuntu's userns-restricted AppArmor it probes a user namespace and, failing that, disables WebKit's sandbox with a stderr note; `linux/glance-preview.apparmor` keeps it on (sudo). Verified on Ubuntu 24.04 (X11): make, 30 suites ASan+UBSan, install to `~/.local`, window opens with the prompt back at once, reopen reuses the instance and window, `--theme nord`, Ctrl-W/last-window exit, Ctrl-Q, Ctrl-O dialog appears (picking a file through it not automated). See [[decisions]].

## In flight (branches)

- **feat/semantic-minilm — complete on the branch, not merged; the encoder swap to EmbeddingGemma-300M decided on 2026-06-25 ([[decisions]]) is not done.** The real
  semantic tier: all-MiniLM-L6-v2 (fp16, via llama.cpp) behind the `Embedder`
  seam, persistent `.glance/` embedding cache, model download-on-first-use,
  k-hop graph-expansion retrieval. Supersedes DESIGN.md §11's "next two".
  Spike numbers and ship decisions: [[decisions]]. Open before merge: the
  llama.cpp dependency story on main (the branch tracks
  `third_party/llama.cpp` as a submodule).
- **feat/wysiwyg-inline — ON HOLD.** Inline WYSIWYG editing, collapsing
  Reader/Insert into one mode. The big user-side bet; parked, not abandoned.
- **feature/claim-store — Eddie's research spike, analyzed 2026-07-10.**
  Python-only and purely additive (spike/ + two specs; no C touched): a
  pre-registered test of knowledge-as-claims vs a flat document pile over
  Wikipedia edit streams. Gate 3 (consistency advantage) replicated 3×;
  Gate 1 (hot-node merge propagation) never measured — the frozen TCP stress
  test is still owed. Its own pre-registered verdict: NO-GO for building the
  C modules. Do not merge as-is; the verdict and what to salvage:
  [[decisions]].

## Open

- **Nested sections are emitted twice by `--context` (found 2026-11-18, PR #32 review):** a heading and its own subheading can both be picked, which spends budget on repeated text; with `--budget 0` a query on `memory/` returned 20,980 tokens against 10,521 raw. A query without a budget is capped at 4,000 since 2026-12-21; de-duplicating is open.
- **The receipt leaves out the `truncated` list (found 2026-12-21, AGT-CONTEXT-8):** at `--budget 400` it reports 396 tokens while the output is about 2,200, because the manifest of 59 sections is never counted. Against STRATEGY.md's "every number is honest".
- **Other gaps in the review notes** (`make test` lists every `[gap]` check): an edit under a duplicated heading changes the first one instead of refusing (AGT-EDIT-12); `vault_context` on a missing folder answers an empty success (AGT-MCP-10); a TOC jump lands on the last row (RDR-TOC-6).
- **Ctrl-S and Ctrl-C in the editor (MDR-5):** notcurses 3.0.17 leaves IXON and ISIG on, so on macOS Ctrl-S does nothing (`:w` works) and Ctrl-C kills glance with unsaved edits lost and no warning. `tty_keys_raw` already clears both, but only on old notcurses.
- **Live reload misses in-place writes on macOS (found 2026-12-21):** kqueue watches the folder, which changes on a rename but not when a program rewrites the file in place (`echo > note.md`, many agents); inotify on Linux sees both.
- **Bold around inline code loses spaces (found 2026-12-21):** ``**`-`** (or x) and **`b`**`` renders as `-(or x) and**b**`. preprocess.c tightens each code-free segment alone, so the closing `**` of one span pairs with the opening `**` of the next.
- **README screenshot:** the front page has the logo but no real TUI screenshot yet.
- **User-side residuals:** inline images decode on every frame (persistent
  planes are the right fix); flip enhanced keyboard on by default only after
  field testing; remote (`http`) images aren't fetched; wide tables overflow
  rather than wrap; wrapping and the editor cursor count one column
  per codepoint, so a wrapped line of CJK text is clipped at the pane edge
  (tables and Reader drawing use display width; MDR-9); task-list
  checkboxes render only in the HTML export (render.c ignores `is_task` —
  terminal sinks show a plain bullet); raw HTML is dropped by the terminal
  sinks but passes verbatim into the HTML export; selection/cursor/search-hit
  and graph-explorer colors are hardcoded outside the theme (`hit_fg` not
  settable from config); silent fixed caps (back-stack 64, backlinks/graph
  panels 256, 16 image planes).
- **Agent-side:** the token receipt is a heuristic (`max(bytes/4, words)`) —
  a real tokenizer or a calibration would make the saved-% exact; the MCP
  server advertises only `tools` (no `resources`/`prompts`); BM25 terms are
  ASCII-only, so non-ASCII text is invisible to the lexical tier (the
  `Embedder` seam is the planned way out); with `--semantic` nearly every
  section scores > 0, inflating the `truncated` manifest; `HL_TYPE` is never
  emitted (every `LangSpec.ty` is NULL) though every theme defines its color;
  brain-scaffold phase 2 is open — the plugin skill that executes seed's
  fill plan (seed → fill via `--edit` → doctor exit 0).
- **Doc rot (found by the 2026-07-10 re-read):** DESIGN.md §9/M3 still says
  "model pending the benchmark" (superseded by feat/semantic-minilm — update
  at merge); tui.c's header comment still describes the pre-vi two-mode UI;
  editor.c keeps a stale duplicate `ed_wordsep` comment and the dead
  `Editor.xoff` field.
- **Security residual** (from the review): relative `../` image/link targets
  aren't confined to the vault.
- **Product:** the `glance` name collides with the OpenStack CLI — decide
  (rename? Homebrew tap name?) before packaging.
- **Linux** (2026-11-05, Ubuntu 24.04, notcurses 3.0.7 from apt; PR #30):
  `make`, `make test` (ASan+UBSan), `make install`
  pass. Residuals: a lone Esc is swallowed by notcurses 3.0.7 (press Esc
  twice) — see [[lessons]]; clipboard/link opening/image paste are
  macOS-only (`pbcopy`/`open`/`osascript`); no Linux CI.
  Cross-platform bug found meanwhile: Ctrl-S in Insert, then Esc, leaves the
  buffer marked dirty (`save_file` doesn't clear `ed.dirty`).

- **Accepted by the vision, not built** (2026-12-17, [STRATEGY.md](../STRATEGY.md)): semantic fusion as the default when the model is on disk, with a background first-use download (needs feat/semantic-minilm merged); `glance serve` (MCP over HTTP); a plugin hook that pushes a budgeted bundle on every prompt; an editable native window (one note, atomic save); opt-in search across several vaults; a TUI-less build from the same code.
- **Product, parked: a hosted glance** (2026-12-17; Luca: "not for now, but could become something"): push a vault to a glance-run endpoint so remote agents query it by URL with no machine of yours left on. The vision keeps it out today; the in-scope step is a self-run `glance serve`.

