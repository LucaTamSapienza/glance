# Decisions

> Dated, newest first, each with the why. The *rules* these produced live in
> AGENTS.md; this note records why they exist. One `##` per decision —
> headings are glance's retrieval unit. Drop an entry once it stops
> informing anything.

## 2026-12-24 — An agent is not shown what .gitignore lists

Luca's word. That file already says what is not part of the shared notes: a `private/`, downloaded packages, build output. So the scan leaves it out for everything an agent asks, and for nothing in the Reader, whose notes they are. A folder named on purpose is read, because then it is no accident, and a search that finds nothing says that something was left out. It is no lock: an agent has file tools of its own. glance reads the rules itself (`ignore.c`) instead of running git, which runs what a folder's config tells it to; on 1,560 random folders the two agreed but for two, over an escaped capital letter that git on a Mac never matches. In the same change the server tells the agent to ask `vault_context` before it opens files: on ten questions in two real vaults that took 77,621 tokens instead of 93,888, all ten answers right both times.

## 2026-12-23 — The download carries its libraries, and a person publishes it

Luca's word. Homebrew's notcurses drags in 23 libraries (41 MB), among them a GPL ffmpeg that a program under MIT should not ship. So `scripts/dist.sh` builds six pinned sources into glance itself, ffmpeg under the LGPL with only the picture decoders, and the sources go beside the download, as the LGPL asks. Left out: stb_image, which reads no WebP, and a download that asks for Homebrew first. A tag makes a draft and nothing public: the tests and a try on machines without the libraries come first, then the owner publishes. No Intel Macs and no Linux preview window until someone asks. The Go releases were hidden, because they were all a visitor could download.

## 2026-12-23 — A search answers with an overview, and the tools say little

Luca's aim: glance is born to be cheaper. A sealed exam (64 questions, two real vaults, blind graders; private, never in this repo) found glance and plain file search equally right with Opus (63 of 64) and glance 9% dearer; Sonnet used 29% fewer tokens with it, Haiku 21%. An agent pays again at every step for all it was given, so the default answer is now 1,200 tokens of plain text (best passages, then a line for each next match) and the tool descriptions went from 2,400 tokens to 1,150. On the 46 development questions Opus used 42% fewer tokens and Sonnet 28%, as often right. Stating the default budget in the schema made agents ask for twice as much, so it is not stated. Tried and left out: long sections in parts, several wordings in one call, asking for synonyms in the first search (easy questions cheaper, hard ones dearer: [DESIGN](../docs/DESIGN.md) §6), and meaning-based ranking (EmbeddingGemma beat words on the vault of mixed languages, 13 answers to 8 in 1,000 tokens, and lost on the other, 15 to 21; MiniLM lost on both), which costs 1.2 GB and half an hour of first reading. So PR #26 (MiniLM) was closed, its branch kept, and ranking by meaning dropped: Luca finds a model, an index and vectors to redo at every edit too heavy for glance, and the agent brings the meaning by searching again with other words (now in STRATEGY.md). The JSON answer stays behind `--json`, at 4,000 tokens.

## 2026-12-22 — What an agent reads is bounded, exact and unambiguous

Six changes from what three agents asked for (list in [[status]]). Lists stop at a size and not a count, because an entry goes from 10 tokens to 150; a cut `--links` or `--outline` becomes an object, so nobody takes it for the whole. A section goes out as the file's bytes, but the search reads the drawn text, where a link is its words and not its address. A `note` or heading that means several things is refused, while a link always leads somewhere: beside it first, then the nearest, and the doctor says so without a flag, since the link works. `if_rev` covers the whole note, is optional, is compared under the lock, and its refusal does not give the new revision, which a blind retry would use. A new note is linked into place, never renamed over one. A replaced note ranks lower (0.7) and is not hidden: it may be what was asked.

## 2026-12-22 — Search is measured with questions, and words are matched loosely

46 questions with one checkable answer each, written from random sections of two real vaults (824 and 439 notes; private, so not in this repo), showed glance no better than plain BM25: 27 answers at 2,000 tokens and 31 at 4,000. Matching words loosely made it 33 and 37; on the 22 questions kept apart from tuning, 14 became 17. Giving half of a tight budget to extracts of more sections made it 37 and 41, but all 46 had been seen by then, so they only guide development and no longer prove anything. An extract is the note's own lines and not a summary, because a reworded fact cannot be checked. Rewriting the vaults (note names in headings, one note per section) gained one or two, so notes keep their form and the search adapts. Endings are cut by a two-line rule and not a real stemmer: it needs no language detection.

## 2026-12-22 — MCP tools keep to one folder, by default the one glance starts in

Luca's word ("ok" to the default). An agent reads notes it did not write, and a note can talk it into opening something else, so the limit is the server's and not the agent's. `--root DIR` names the folder and relative paths start there. A path is followed through its links and then compared by the identity of its folders, not by its spelling, which `..`, case and `/tmp` would fool. `vault_seed` is refused when the repository starts above the folder, rather than seeded somewhere else. Started in `/`, as Claude Desktop does, it refuses to run without `--root` (Luca, same day), because that default would be no limit at all; `--root /` is a choice and stays possible. The cost: a server started in one project no longer reaches a vault elsewhere without `--root`. The command line has no such limit: there the person, or the agent's own shell permissions, decides.

## 2026-12-22 — Unsaved text survives, and is offered, never put back unasked

Luca's request. The draft of an unsaved note lies in the state folder and not beside the note, as vim's swap file does: agents read the vault and sync tools copy it. It is plain text with the note's name, so it can be read without glance. Restoring is a question, because the note may have changed since. A lock on the draft, not a pid, tells a live session's from one left behind: pids are used again. Undo works on whole lines swapped in and out, so a reload is a step like any other, and glance needs no merge or diff to give back the text that `r` drops.

## 2026-12-22 — One reading of a note (`source.c`)

Reader and export prepared the note each on their own, and `--edit` parsed the raw file a third time and matched the results by line, so `replace` deleted a quoted heading that `--section` had not shown. Now one module cleans, parses and lists the headings for all of them. A heading in a quote or a list item belongs to the section around it and cannot be edited by name. A title underlined with `===` is a heading everywhere, as nobody types that by accident; `---` under text is only ever a rule, because people and agents use it as a separator (Luca, 2026-12-22).

## 2026-12-22 — A write never loses text silently

From the audit. Edits to one note take turns on a lock (two agents both got "ok" while half the edits vanished); a save follows a symlink, refuses a read-only file and reports a failed write; MCP checks arguments against the schema it advertises, because a mistyped `vault_edit` erased a section, and refuses batches. glance now sits between the terminal and notcurses (`tty_feed.c`), as draining faster still lost pasted text. Raw HTML shows dimmed, as written: hiding it made words vanish.

## 2026-12-22 — Frontmatter shows as dimmed lines, one per field

Luca's answer to the other open question. Hidden would keep the person from auditing what agents write there; a table would need a YAML parser and could not show every value as written. Before, md4c read the block as Markdown: the fields ran together between two rules, and a `# comment` in it became a heading. `frontmatter.c` accepts only a closed block of key lines, so a note that opens with a rule stays Markdown.

## 2026-12-22 — An exported page carries its images

Luca's answer to one of the two questions the stand-in left open: one file must be enough to send. `html_images.c` rewrites the finished page instead of the Markdown sink, so raw `<img>` tags are covered and the native preview, which shares the sink, still loads files. The type comes from the content, never the name, so a note cannot carry a private file into a page someone shares. Remote images stay links: glance does not go online on its own.

## 2026-12-21 — The receipt bills everything printed; ambiguity and unsaved edits are refused

Luca's answers to the first gaps. (1) `used_tokens` now covers the whole `--context` line, JSON included, and the budget holds against that; before, 396 reported tokens cost about 2,200, nearly all of it the list of left-out sections. The list gets a fifth of the budget and names the best; `truncated_more` counts the rest, so nothing goes unmentioned. The price: a 400-token budget carries less text than it seemed to. (2) `Ctrl-C` with unsaved edits refuses like `:q`, and only closes an open prompt or panel; `tty_keys_raw` takes over line signals on every notcurses, so `Ctrl-Z` no longer suspends. (3) No match says `no results`, in the Reader and to the agent, distinct from a budget too small for any match. The packer renders, measures and packs again until the line fits, so no fixed allowance is wasted. An edit under a heading that appears twice is refused with the line numbers: the rendered document says which headings match, and the raw source also bounds a section, because the renderer shows neither dash-underlined nor empty headings and `replace` must not run past them; this follows STRATEGY.md's "rejected rather than guessed".

## 2026-12-21 — The review notes were drafted by a stand-in and confirmed by Luca

Luca asked that another Opus agent answer *How I judge it* in his place, then confirmed all 20 notes the same day (`intent: owner`). It worked from the repository's record only and gave a basis and a confidence per feature; `make test` lists any note that does not say `owner`. No existing check was dropped on its advice. Where the judgment asks for something glance does not do, the check is `[gap]`: listed on every run, asserted by none. A lint now fails when a check quotes a sentence its note no longer has.

## 2026-12-21 — The repo is built for agents: one gate, eyes on the TUI, a short guide

Luca named three pains: checking agents' work by hand, broken conventions, context cost. (1) Agents may now drive the TUI: `verify-glance` runs glance in a pty with its own small emulator and prints the screen. This reopens the 2026-12-17 choice of no PTY driver, as evidence for the `[manual]` checks, not as scenarios in `make test`; the gate only checks that the driver works. The case for it: a table fix passed CI while it misaligned the Reader. (2) `make check` runs every check without stopping at the first failure, and CI runs the same; conventions became lints that name the fix (7 old commits broke the no-trailer rule while it was prose), with known debt in ledgers that only shrink. (3) AGENTS.md went from 2,350 words to under 900, capped at 1,500; the module map and invariants moved to docs/ARCHITECTURE.md. Not adopted, as too much machinery for one 11k-line C program: a feature registry, a limits ledger, formal models, an architecture JSON.

## 2026-12-17 — Table columns are sized by terminal display width

A table cell holding 日本語 or an emoji drew its row wider than the box, because widths counted code points. `u8_display_width()` in util.c now sizes table columns with wcwidth-style tables generated from the Unicode database (`src/gen_width_table.py` → `src/width_table.h`: East Asian Wide/Fullwidth = 2, marks and format characters = 0) and counts an emoji sequence (VS16 ✔️, skin tone 👍🏽, ZWJ 👨‍👩‍👧) as the one two-column glyph current terminals draw; terminals without grapheme clustering may draw ZWJ sequences wider. The Reader must lay runs out with the same width: sizing the cells alone drew its borders out of line and cut the text, which only a screen capture showed because RND-TABLE-6 drives `glance-render`. Reader columns (cursor, hits, selection) stay codepoint counts and `line_screen_col()` maps them when painting. Wrapping and the editor still use `u8_width()` and must move together, because the editor's column conversions are a pair (MDR-9). RND-TABLE-6 asserts the CLI; RND-TABLE-7 is the Reader, by hand.

## 2026-12-17 — Tests are end-to-end only, tied to a feature map

Luca judged most of the 30 unit suites useless and the 22 s `make test` too slow (measured: 9 s starting 30 binaries, 7 s compiling them under UBSan, 5 s on the asan probe that times out on macOS 26). They are replaced by scenarios that drive the built binaries and assert only output, exit status and files, one per feature with automated checks (11 of the 20 in `feature/MAP.md`; the eight TUI features are by hand and `PRV-UI` keeps the WebKit suite), each asserting the checks of its `review/ID.md` note, where Luca writes how he judges the feature and the agent writes the checks. The suites went only after each of the 80 automated checks was seen failing on a build with its behaviour broken. Luca chose to keep the eight TUI features by hand (no PTY driver in the repo) and accepted losing the automated guard on saving, live-reload conflicts and cursor sync; the agent drafted all 20 notes, marked `agent-draft` until rewritten. Deliberately dropped: exact sidebar and HUD column arithmetic, BM25 tie order and hashing-embedder norms, which a person sees only as layout or ranking. STRATEGY.md's vision line lost its unit-test half and kept "green under sanitizers". AGENTS.md carries the rule.

## 2026-12-17 — The vision: STRATEGY.md is the accept/resist test

Written with the /vision skill (kunchenguid/vision): a draft mined from the merged PRs and this vault, stress-tested with 14 hypotheticals Luca answered on a review board, approved 2026-12-17. The Vision section of [STRATEGY.md](../STRATEGY.md) now decides whether a change belongs. Where it moves past earlier entries: reader features answer to an audit test (can a person read, audit and correct what the agents keep), not DESIGN.md §0's agent gate; semantic fusion becomes the default when the model is on disk, and the first query may fetch it in the background while lexical answers; `glance serve` over the network and a plugin hook that pushes a budgeted bundle on every prompt are in scope; the native window may edit one note (the read-only of 2026-09-16 describes what ships, not a limit) but never grows into a vault browser, because Obsidian covers that; the doctor never fixes, since the agent does that with a skill; writes stay inside one note, so there is no vault-wide rename; a condensing model stays opt-in, never the default; no source-code indexing; hosting vaults is out for now (the parked idea is in [[status]]). The board transcript was not kept, by design.

## 2026-11-18 — The README leads with the memory layer

The front page opens with what the 2026-06-17 pivot made the product: a reproducible `--context` demo on `memory/` with its receipt, the retrieval diagram and the Claude wiring; the reader/editor reference moved to `docs/READER.md` and the README keeps one short section on it. Savings are stated as a function of the budget, not as proof of retrieval quality (see the 2026-06-25 paper entry), and token counts as estimates. The PR #32 review found `--context` unbounded without `--budget`; the docs tell agents to always pass one until the default changes. See [[status]].

## 2026-11-05 — Linux preview: one GTK instance, sandbox fallback on Ubuntu

`glance-preview` is a GtkApplication with D-Bus single instance (unlike macOS `open -n`): reopening a file anywhere focuses its window; the theme rides the `open` hint, so each window keeps its own. Ubuntu 23.10+ AppArmor stops WebKit's bwrap sandbox (uid map denied, the web process aborts), and the fix needs root, so the user chose: probe a user namespace, disable the sandbox only when it fails (JS stays off, CSP + ephemeral session stay) and say so on stderr; `linux/glance-preview.apparmor` is the one-command sudo fix. See [[status]].

## 2026-10-26 — Finder Markdown viewer and independent document windows

Import `net.daringfireball.markdown` (plain text; `.md`/`.markdown`) and declare `Viewer`/`Alternate`: Glance is selectable in Finder without taking the default. Finder launches need no argv file; queue pre-launch open batches and acknowledge each with `replyToOpenOrPrint:` after attempting every file. Each canonical path owns a read-only window; reopening focuses it, while closing then reopening reads a fresh snapshot. A bad file leaves other documents intact. Direct launch uses the standard multi-file Open panel and File > Open (Cmd-O), without an empty document. Finder instances stay available after the last close; CLI file arguments set a last-window termination flag because `glance --ui` deliberately launches independent instances with `open -n`. Explicit CLI themes remain per instance. See [[status]].

## 2026-09-16 — Native preview is a small macOS companion

`glance FILE --ui` launches a separate read-only AppKit/WKWebView `Glance.app` through Launch Services, returning the shell immediately and keeping AppKit/WebKit out of the CLI. It reuses the HTML export renderer, reads the source once, resolves local resources beside it and opens explicit web/mail links externally; scripts and active embedded content are disabled. Build/install/releases include the companion; `make test-ui` verifies native rendering. See [[status]]. The preview defaults to `auto` (macOS appearance at opening), independently of the terminal default; explicit `--theme` selects a fixed/custom palette. Configured palettes still load. App icon (2026-09-18, user-approved): preserve the paper-eye/mint-cursor PNG in `macos/Glance.png`; build its multi-resolution `.icns` with `sips`/`iconutil` and declare `CFBundleIconFile` so install/releases carry it.

## 2026-07-11 — Doctor's contract set by dogfood: measure meaning, gate on clean

An adversarial-vault pass plus executing seed's fill plan settled doctor's semantics. A marker needs `:`/`(` and sits outside code fences (prose, quotes and samples don't flag — the third self-flag incarnation in two days). Dangling covers `#anchor` targets (stripped in vault_stem — also fixes the graph edge, backlinks and TUI follow), attachments by file existence, and dead relative `.md` Markdown links; URLs aren't ours. Degree counts distinct notes; unreadable notes get their own flag and no judgement. `summary.clean` + exit 0/2/1 turn doctor into a CI gate and seed's done-check. `--edit` gained `before` (insert above a heading): history's backfill was otherwise impossible surgically; decisions backfill appends under the seeded entry — both in chronological insertion order.

## 2026-07-10 — --seed: the brain scaffold is a command; structure ≠ knowledge

`glance --seed` (MCP: `vault_seed`) writes `memory/` at the repo root, only adding, and prints repo facts, a fill plan, a `wire_snippet` for the host AGENTS.md and the done-check. The split is deliberate: glance (no LLM) writes *structure*, the calling agent writes *knowledge*, and `--doctor` going clean means "brain ready". Named `--seed`, not `--init`, so "the vault is a folder" keeps its meaning: reading never needs setup.

## 2026-07-10 — The memory protocol got a mechanical half: --doctor

The protocol's rules (update triggers, the ~150-line cap, distill-don't-append) were prose only — nothing checked them. Now `./glance --doctor DIR` (MCP: `vault_doctor`) reports per-note lines, age, link degree, dangling `[[wikilinks]]` and TODO markers, and flags oversized (>150 lines), stale (>45 days) and orphaned notes. Facts live in doctor.c (pure, the 28th suite); the thresholds are judgements and live in agent.c, documented in `--help`. The update/fill/delete trigger table lives in memory/MEMORY.md; AGENTS.md tells every agent to lint the vault after touching it and fix what it flags.

## 2026-07-10 — Eddie's claim store: research to finish, not a brain swap

`feature/claim-store` (Eddie, 2026-06-27→07-02) tests a "claim store": knowledge as content-addressed scoped claims (assert/supersede/retract, conflict-flagging with provenance) instead of documents. Analyzed in full 2026-07-10 — verdict: **do not replace the vault with it.** (1) Its own pre-registered verdict is NO-GO: Gate 1 (hot-node merge propagation — exactly what an agent-memory vault is full of) was never measured; the frozen TCP stress test (40 articles, SHA-256-locked criterion) is unexecuted. (2) The replicated Gate 3 win (15–26pp fewer in-context contradictions at 0.62–0.76× tokens; 3 runs, 2 domains, p<0.02) beats a *stale flat pile* — a baseline glance never was: we read the current file, and "distill, don't append" is already a hand-operated claim store; the spec's own hard-skeptic baseline (flat RAG + query-time NLI) never ran. (3) The pipeline needs an extraction LLM + a PyTorch NLI oracle — against the local/lightweight ethos (the bge-m3 grounds). Salvage: Gate 3 as evidence *for* current-state reads; conflict-flagging as a future additive `--conflicts` lint; the pre-registration method as our benchmark template. If pursued: run the hot-node test, then demand the bolt-on baseline.

## 2026-07-01 — Enhanced keyboard is opt-in; legacy stays the default

`keyboard = enhanced` keeps the kitty protocol active so Option/Cmd chords carry real modifier bits. Legacy stays the default because the protocol once leaked onto the shell at exit (iTerm2 — mechanics and un-wedge recipe: [[lessons]]); teardown now clears the whole kitty stack in both modes. Flip the default only after field testing on real terminals.

## 2026-07-01 — Docs reorganized: one source per fact + this memory vault

Six root-level docs repeated the module map and status and drifted. Now: README = product, AGENTS.md = the one working guide (CLAUDE.md imports it), memory/ = living state, docs/ = DESIGN + MCP + READER + specs + archive.

## 2026-07-01 — spike/ and third_party/ are local-only on main

~620 MB of llama.cpp checkouts and gguf models are gitignored so `git status` stays honest and `git clean -fd` can't destroy them; feat/semantic-minilm tracks `third_party/llama.cpp` as a submodule, which the ignore doesn't affect. Revisit the line if `feature/claim-store` (which commits its own `spike/`) merges.

## 2026-06-25 — Paper direction: the contribution is accuracy-per-token

Luca is steering the agent layer toward a paper ("budget-aware agent memory over a plaintext vault"). The defensible claim is the token-cost/quality Pareto frontier plus relational (graph) retrieval — "markdown + embedder" alone reads as "just RAG" to reviewers. Decided with it: swap the embedder to **EmbeddingGemma-300M @ 256-dim** (Matryoshka truncation) because MiniLM-L6 is English-only and degrades silently on Italian/mixed vaults (bge-m3 rejected: 568M/1024-dim breaks the lightweight ethos); an opt-in `--rerank` using **jina-reranker-v2** (avoid qwen3-reranker — llama.cpp rerank bug); cache refresh = content-hash as truth, mtime as the fast gate. Order of work: app complete A→Z first, then the eval/benchmark. (Note 2026-07-10: Eddie's claim-store spec declares the compression thesis dead and pitches consistency instead — reconcile before either paper is written; they are complementary: consistency is *what you read*, the budget frontier *what it costs*.) The shipping shape still comes from the 2026-06-19 MiniLM spike (`spike/minilm`, local-only: ~150–180 ms model load, ~24 ms/chunk on CPU, no thermal throttle): **fp16**, a mandatory persistent `.glance/` vector cache, ~5 threads; built on feat/semantic-minilm. (Dropped on 2026-12-23, encoder swap included: see the first entry.)

## 2026-06-19 — WYSIWYG Live mode parked after trial

Luca tried slice 1 (`feat/wysiwyg-inline`) and wasn't convinced: the open UX problem is the layout "breathing" (the raw active line's height differs from its rendered height, shifting everything below). Parked, no PR — don't merge or resume unless he asks.

## 2026-06-19 — No in-TUI AI edit overlay

Built (feat/ai-edit), disliked, deleted and fully reverted. glance's AI story is the *agent layer* (CLI + MCP), not chat inside the editor. Do not rebuild it.

## 2026-06-17 — The pivot: the agent-native memory layer is the product

A terminal reader alone doesn't differentiate; the durable edge is serving the human and the agent over the same vault — bounded reads, budgeted retrieval with a receipt, surgical writes, MCP. Specced in docs/DESIGN.md; shipped as M1–M4 (PRs #9–#14), MCP tools reusing the exact CLI exports.

## 2026-06-16 — PR workflow on a protected main; sole-author commits

Direct pushes to main are blocked (ruleset `protect-main`); every change lands by PR. Commits credit Luca only — the history was once rewritten (filter-branch) to strip assistant co-author trailers; never add them.
