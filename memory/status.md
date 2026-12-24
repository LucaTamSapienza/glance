# Status

> Last updated: 2026-12-24 (agents are not shown what `.gitignore` lists).
> What's done, what's in flight, what's open. Rules live in
> AGENTS.md and invariants in docs/ARCHITECTURE.md, not here.

## On main

Vision (2026-12-17): the Vision section of [STRATEGY.md](../STRATEGY.md) is the accept/resist test for any change; the why of its turns is in [[decisions]].

Tests (2026-12-22): end-to-end only, and a lint refuses anything else. `make test` runs 20 scenarios in about 19 s, the eight `RDR-*` ones by driving the TUI in a pseudo-terminal; `make test SAN=1` runs them on sanitizer builds. CI runs `make check` on macOS and the scenarios, plain and under ASan+UBSan, on Ubuntu 24.04. 374 checks run by themselves (98 before), eleven stay `[manual]` (66 before). `make test-ui` stays outside the gate. Luca confirmed the 20 review notes on 2026-12-21.

Audit (2026-12-22): four Opus agents read the whole tree (retrieval and edits, files and MCP, renderer, TUI). The worst finds lost text: long pastes, two agents editing one note, `replace` deleting its neighbours, a NUL byte, `--export` onto the note itself. What is left is under Open. Next in the agreed order: splitting `tui.c`. Done: MCP tools that keep to one folder (`glance mcp --root DIR`, `fence.c`), fuzzed with hostile paths; one reading of a note (`source.c`), and with it a title underlined with `===` is a heading everywhere while `---` is only a rule; and unsaved text that survives (undo and redo, drafts of unsaved text in `~/.local/state/glance/drafts`, saves under the same lock as `--edit`).

Folders (2026-12-24): what `.gitignore` lists is left out of every answer about a folder (`ignore.c`, git's own rules), unless the folder named is the one it lists; the Reader shows every note. `.git/info/exclude` and the global excludes are not read. The MCP server tells the agent to ask `vault_context` before it opens files. Why: [[decisions]].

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
export (`glance-render --html`), images embedded in the page, and PDF via a detected converter
(`glance --export`).

**Native macOS preview** (2026-09-16, PR #27): `glance FILE --ui` /
`glance --ui FILE` launches a read-only AppKit/WebKit `Glance.app` and returns
the shell immediately. Reuses `md_to_html`, themes and highlighting; defaults
to `auto`, following macOS light/dark appearance at opening, independently of
the terminal theme. Explicit `--theme NAME` overrides it. Local images resolve
against the document directory; web/mail links open externally. No editing,
live reload or local note navigation. JavaScript is disabled and a preview
CSP blocks frames/forms. `make` builds the companion, `make install` and the
Mac download put it under `libexec/glance`.
Decision: [[decisions]].

**Agent-side** (M1–M4 of docs/DESIGN.md) is shipped: bounded reads
(`--outline`, `--section`, `--neighbors`, `--backlinks`, `--since`,
`--links`, `--graph`), budgeted retrieval (`--context`, an overview in plain text — BM25 + link-graph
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

Since 2026-12-22, from what three agents asked after using it on large vaults: every
list stops at about 4,000 tokens (`limit`, 0 = all, `total` and `shown` when cut);
`vault_create`, typed frontmatter values, and `rev` / `if_rev` so that a second writer does
not undo the first; one rule for names (`names.c`, `heading.c`), which refuses an ambiguous
note or heading with the candidates and takes `Parent > Child`; sections are the file's own
lines; `--context` gives the lines of a long section that match (`extract.c`), filters with `in`, `where`, `since`, and marks replaced notes; embeds and
images are links, and the doctor names the missing ones.

**Verified 2026-09-16** (then 30 unit suites, since replaced by the end-to-end scenarios): green locally under UBSan (ASan still
cannot initialize; [[lessons]]) and in CI (macos-latest, PR #27).
`make test-ui` passes locally against real WebKit: rendering, local images,
Unicode filenames, system appearance, explicit themes and unchanged source.
The TUI and clipboard still need hand verification.

Releases (2026-12-23): a tag that matches `src/version.h` starts `.github/workflows/release.yml`: all the tests, `scripts/dist.sh` for Apple-chip Macs (macOS 11 or newer) and for Linux on x86-64 and ARM, the scenarios against each download on a machine without the libraries, then a draft release, which the owner publishes. The download is the tree `make install` makes. v0.2.0 is the first, published 2026-12-23. The two Go releases (v0.1.0, v0.1.1) are hidden as drafts. `main` takes only PRs whose two CI checks are green.

Plugin (2026-12-23): its files carry no version on purpose, although `claude plugin validate` suggests one. Claude Code then takes the commit as the version, so an update brings what is on `main`; the number 0.2.0, there since June, had kept everyone on June's commands.

Native app icon (2026-09-18, PR #28): the user-approved paper-eye logo with a mint cursor is preserved in `macos/Glance.png`. The build generates a transparent `.icns` with standard/Retina sizes and bundles it through `CFBundleIconFile`; install and release layouts carry it automatically. Installed under `~/.local`; all 30 UBSan suites and `make test-ui` pass, and all 10 icon representations decode correctly. Build/install refresh the outer bundle modification date so Launch Services notices icon changes; the installed app registration was refreshed and a fresh launch resolves the logo ([[lessons]]).

Finder integration (2026-10-26, PR #29): `Glance.app` declares `.md`/`.markdown` as a Markdown Viewer/Alternate and handles Finder open events at launch and while running. Documents use separate windows; reopening a canonical path focuses its existing preview, and a failed file leaves other windows intact. Direct launch offers the native Open panel and File > Open (Cmd-O). Finder instances stay available after the last window closes; CLI instances still quit then, preserving `open -n` lifecycle and explicit themes. Registration leaves the default app unchanged. See [[decisions]].

Verified 2026-10-26: build, expanded native WebKit tests and all 30 UBSan suites pass (the known ASan fallback applies). Installed under `~/.local`; refreshed Launch Services registration makes the app a candidate for Markdown. Opening a real Downloads document through the installed app's Open panel displays its content correctly; the user confirmed the fix.

Linux preview (2026-11-05, PR #31): `--ui` on Linux spawns `glance-preview` (beside the CLI or `../libexec/glance/`, detached via `posix_spawn` + setsid), a GTK4/WebKitGTK 6.0 `GtkApplication` (`dev.glance.Preview`, HANDLES_OPEN): one instance per session over D-Bus, the theme travels as the open hint, one window per canonical path, Ctrl-O/W/Q, JS off + the macOS CSP, ephemeral network session, `auto` from the settings portal `color-scheme`. Built only when the GTK/WebKit dev packages exist; `make install` adds `glance.desktop`. On Ubuntu's userns-restricted AppArmor it probes a user namespace and, failing that, disables WebKit's sandbox with a stderr note; `linux/glance-preview.apparmor` keeps it on (sudo). Verified on Ubuntu 24.04 (X11): make, 30 suites ASan+UBSan, install to `~/.local`, window opens with the prompt back at once, reopen reuses the instance and window, `--theme nord`, Ctrl-W/last-window exit, Ctrl-Q, Ctrl-O dialog appears (picking a file through it not automated). See [[decisions]].

## In flight (branches)

- **feat/semantic-minilm — dropped (PR #26 closed, 2026-12-23).** Ranking by meaning with
  MiniLM finds no more answers than words do, even for questions in other words than the
  notes, and needs a model and an index (figures in DESIGN.md §6). The branch is kept as a
  record; `--semantic`, which waited for a model on main, is removed.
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

- **MCP, what is left of what agents asked for (2026-12-22):** a question in one language does not find an answer in the other; `vault_context` names a chunk by its bare heading, which `vault_section` refuses when the note repeats it (`heads_name` would give the full one); MCP ignores argument names it does not know, so a mistyped `if_rev` is no guard; one huge entry (an abstract of 100 KB) is not cut; `check_args` tells whether a folder outside the root exists; files that are neither UTF-8 nor ASCII come back with U+FFFD; "superseded" is read from frontmatter only, and its 0.7 comes from ten invented pairs.

- **Nested sections are emitted twice by `--context` (found 2026-11-18, PR #32 review):** a heading and its own subheading can both be picked, which spends budget on repeated text; with `--budget 0` a query on `memory/` returned 20,980 tokens against 10,521 raw. A query without a budget is capped; de-duplicating is open; an extract is never given twice.
- **Measuring glance (2026-12-23):** the sealed exam lives outside the repo, in `~/.local/share/glance-testset`; whoever works on retrieval must not open it. It is too easy for Fable, Opus and Sonnet, so it shows cost and not correctness. With the overview Fable uses 52% fewer tokens than file search, Sonnet 40% and Opus 35%, as often right (table in the README); Haiku gains nothing sure and is plainly wrong more often (7 of 64, 4 with file search), which Luca does not need fixed: only Opus and Fable read these notes. The 46 development questions guide tuning and prove nothing.
- **From the audit, known and not fixed:** the doctor calls a vault `clean` with an unreadable subfolder in it; hard links break on save; `glance mcp` checks a path and then opens it, so a program that swaps a link in between could lead it out of its folder.
- **README screenshot:** the front page has the logo but no real TUI screenshot yet.
- **User-side residuals:** inline images decode on every frame (persistent
  planes are the right fix); flip enhanced keyboard on by default only after
  field testing; remote (`http`) images aren't fetched; wide tables and code lines overflow
  rather than wrap; the editor cursor counts one column per codepoint; task-list
  checkboxes render only in the HTML export (render.c ignores `is_task`);
  selection/cursor/search-hit
  and graph-explorer colors are hardcoded outside the theme (`hit_fg` not
  settable from config); silent fixed caps (back-stack 64, backlinks/graph
  panels 256, 16 image planes).
- **Agent-side:** the token receipt is a heuristic (`max(bytes/4, words)`) —
  a real tokenizer or a calibration would make the saved-% exact; the MCP
  server advertises only `tools` (no `resources`/`prompts`); a question in
  one language does not find an answer in the other; `HL_TYPE` is never
  emitted (every `LangSpec.ty` is NULL) though every theme defines its color;
  brain-scaffold phase 2 is open — the plugin skill that executes seed's
  fill plan (seed → fill via `--edit` → doctor exit 0).
- **Security residual** (from the review): relative `../` image/link targets
  aren't confined to the vault.
- **Product:** the `glance` name collides with the OpenStack CLI — decide
  (rename? Homebrew tap name?) before packaging.
- **Linux** (2026-12-22, Ubuntu 24.04, notcurses 3.0.7, md4c 0.4.8): `make`,
  `make test` and the ASan+UBSan run pass in a container. Residuals: clipboard, link
  opening and image paste are macOS-only (`pbcopy`/`open`/`osascript`); the GTK
  preview has no scenario.

- **Accepted by the vision, not built** (2026-12-17, [STRATEGY.md](../STRATEGY.md)): `glance serve` (MCP over HTTP); a plugin hook that pushes a budgeted bundle on every prompt; an editable native window (one note, atomic save); opt-in search across several vaults; a TUI-less build from the same code.
- **Product, parked: a hosted glance** (2026-12-17; Luca: "not for now, but could become something"): push a vault to a glance-run endpoint so remote agents query it by URL with no machine of yours left on. The vision keeps it out today; the in-scope step is a self-run `glance serve`.

