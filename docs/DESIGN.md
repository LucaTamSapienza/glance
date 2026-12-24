# glance — Design & Vision: the agent-native memory layer for Markdown

> Status: north-star design doc. Captures *why* glance exists for the agent era,
> what we are building, and in what order. Decisions here are deliberate; open
> questions are flagged explicitly in §11. Last updated: 2026-06-17.

## 0. North Star

glance is the **protocol layer between an AI agent and a Markdown vault**. The
human gets a beautiful terminal reader/editor; the agent gets an API that hands
it *the right slice at the right cost*. Same files on disk, two consumers.

Every agent-side feature is judged by one acceptance test (whether any change
belongs, reader features included, is decided by the Vision section of
[STRATEGY.md](../STRATEGY.md)):

> **Would an agent, given the choice, pick glance — because it is cheaper *and*
> the output is better than not using it?**

If the answer is no, the feature does not ship. This is not a slogan: it is the
gate. The whole project succeeds only if an agent reaching for context or making
an edit is strictly better off routing through glance.

## 1. The problem: agent ↔ vault today

When an agent works against a folder of Markdown notes (an Obsidian-style "second
brain"), the state of the art is *read the raw files*. That is expensive and
blind:

1. **Whole-file reads waste tokens.** The agent loads a 2,000-word note to use
   one paragraph.
2. **Discovery is blind.** To find the right note it reads ten. Full-text search
   returns lines, not meaning.
3. **Structure is invisible.** To understand how the brain connects, the agent
   must crawl `[[wikilinks]]` one by one. (This is the exact Obsidian pain
   `--graph` already starts to solve.)
4. **Context goes stale.** The agent re-reads everything each session; it has no
   cheap way to ask "what changed?".
5. **Writing is terrifying.** To change a note the agent either rewrites the
   whole file (costly and risky) or avoids writing at all.
6. **No working memory.** Every session re-derives the vault map from scratch.

## 2. Why this is not "just a Skill"

A reasonable objection: *couldn't a Claude Skill (a prompt) do this?* No — and the
difference is the whole thesis.

- A **Skill is a prompt**. It tells the agent *how to behave*, but the agent still
  uses its own `Read`/`Grep`/`Glob` tools, **burning tokens inside its own
  context window**, with no graph and no structure.
- **glance is an engine**. It does retrieval *outside* the model — it indexes,
  ranks, and slices in native C, and returns one compact bundle. The cost of
  *finding and assembling* context is paid in the binary, not in the context
  window. The agent pays only for the final result.
- A Skill has **no persistent state/index**, cannot enforce a **deterministic
  token budget**, and works **only with Claude**. glance works with *any* agent
  — Claude, Cursor, Cline, GPT, the Agent SDK, cron jobs, CI. For open-source
  adoption, that is the entire addressable market, not a slice of it.

It is not glance *vs* a Skill. The best shape is a **thin Skill or MCP server that
routes the agent to glance**: the Skill is the steering wheel, glance is the
engine. The repo already ships a Claude Code plugin; the MCP server (§5, §9)
generalizes it to every agent.

## 3. Why an agent should use it

- **Tokens.** `glance context "X" --budget 4000` returns ~4k tokens of assembled,
  ranked context instead of the ~60–130k tokens of raw reads it would take to
  find the same thing. An order of magnitude cheaper.
- **Better recall.** Graph expansion + heading structure surface the *linked*
  notes a `grep` would miss.
- **Provenance.** Every returned span carries a stable `note#heading` anchor, so
  the agent's answer is grounded and verifiable.
- **Safe writes.** The agent can file knowledge back without fear of corrupting
  the vault (§5, write side).

## 4. Why a person should download it (to give to their agent)

- **Local, private, no cloud.** Your notes never leave your machine.
- **Zero migration.** Point it at your *existing* Obsidian vault — wikilinks,
  frontmatter, tags, daily notes — and it works.
- **Zero config.** The vault is just a folder; no `--init`, no index command.
- **The token receipt.** Every answer reports how much it saved versus a raw read
  — visible value, and a shareable screenshot (§6).
- **Agent-agnostic.** One tool for every assistant they already use.

## 5. Features

*The plan as it was written. What shipped, with its real names and flags, is in the
M1 table below, `glance --help` and [MCP.md](MCP.md). Not built: `--root`, an agent
`search`, link integrity on rename and de-duplication.*

### Read side — token-cheap context
Every read view is **bounded**: it takes `--depth N` (and optional scope such as
`--root <note>`) so that, in a large brain, the agent asks for exactly the depth
it needs instead of receiving a huge JSON full of irrelevant nodes. Low default
depth.

- `outline --abstract [--depth N]` — heading tree plus the first sentence of each
  section. Understand a note in ~80 tokens.
- `read_section "note#heading"` — return only that heading subtree.
- `context "query" --budget N` — the optimal bundle under N tokens (see §6).
- `neighbors --depth N` — the link-graph neighbourhood, one synthesized line each.
- `backlinks --context` — for each backlink, the *sentence around* the citation
  (why others reference it), not the whole referencing note.
- `search` — full-text search over the structured `Doc`.
- `--since <ts>` — delta: only what changed, so the agent re-reads diffs, not the
  vault.

### Write side — surgical and safe
The agent declares **intent + location**; glance performs the surgery. It never
hands the agent a blank cheque to "write anywhere."

- `glance --edit FILE append|insert|replace|before "Heading" "text"` — resolve the
  heading boundaries, insert at the correct point, preserve everything else.
- `glance --create FILE "text"` — a new note, never over a file that exists.
- `glance --set-frontmatter FILE KEY VALUE` — YAML frontmatter as a
  first-class, queryable/updatable surface; `--json` reads VALUE as a JSON string,
  number, boolean or list.
- `--if-rev REV` on both edits — the revision that `--section` and every write
  print; a write that knows an older one is refused, so two agents who read the same
  section cannot silently undo each other. A write without it is not checked.
- Wikilink integrity on rename, de-duplication, and **atomic** writes
  (temp file + rename — already implemented in `fs_save.c`).

**Honest note on the write side.** Today an agent like Claude Code already does
*read whole file → string-match Edit at a point*, and it works. glance's edit API
is still strictly better for three reasons: (a) it inserts **without reading the
whole file first** — the same token win as the read side; (b) it is
**structure-addressed** (`under "note#heading"`) instead of a raw string match
the agent must first read the surrounding text to construct; (c) it keeps the
**vault coherent** (links, frontmatter, dedup, section boundaries) — which no
generic Edit tool does — and it works for **any agent**, not only ones with a
good Edit tool. For Claude-Code-with-Edit specifically the marginal win is
smaller than on the read side, which is exactly why the write API is sequenced
last (§9, M4): the read primitives are the bigger immediate gain.

### Cross-cutting
- **Token receipt.** Every output reports `used X tok · raw read ≈ Y tok ·
  saved Z%`, on the CLI and in MCP tool metadata. Marketing built into the tool:
  every interaction advertises its own value and produces a shareable screenshot.
- **MCP server** (`glance mcp`). Exposes the primitives as native tools — the
  distribution channel (§9).
- **Versioned, documented schema.** Stable IDs, deterministic ordering, a small
  spec others can build on. Standards form when third parties implement *your*
  protocol.
- **Obsidian compatibility** is a requirement, not an extra.

## 6. The retrieval engine (the part that is meant to be new)

This is deliberately *not* the usual chunk-and-embed RAG pipeline. It is
**hybrid, structural, budget-constrained retrieval with provenance**, over a
personal Markdown corpus, fully local.

- **Words, not bytes.** A term has no case, accent or last vowel and plural `s`
  (`terms.c`), Italian and English filler words in a question are ignored, and a passage is
  indexed with its note's path and the headings above it.
- **The passage is ranked, not the section.** A passage is a paragraph, a list item, a table
  or one of its rows, a block of code, and every line of a note is in one. It is worth the BM25
  of its own words, plus half that of its whole note, so that a paragraph need not repeat the
  topic; and up to twice as much when it holds all that was asked, the rare words counting
  most. Before, a passage had the score of its section, and an answer deep in a long one was lost.
- **Signal fusion.** Lexical (**BM25**, default) + **structural** (the heading
  tree) + **relational** (the link graph as a relevance prior — 1-hop expansion /
  personalized-PageRank-style propagation) + **dense** (optional, behind a flag).
- **What was replaced comes second.** A note is replaced when its frontmatter has a
  `superseded_by`, or a `status` (or `stato`) that starts with superseded, archived,
  deprecated, obsolete or replaced, or in Italian superata, archiviata, sostituita,
  deprecata or obsoleta. Its sections keep 0.7 of their score: enough to come after an
  equal answer that still holds, little enough to come first when only they answer. They
  are never dropped, and every chunk carries the status and dates its note has, so the
  reader can judge (`meta.c`).
- **Filters come before ranking.** Folder, frontmatter values and date choose the notes;
  only those are read into the index, and the receipt's `raw_tokens` counts only them.
- **Knapsack-under-budget assembly.** Retrieval is not top-*k*. It is an
  optimization of *information per token under a ceiling*: return the maximum
  value that fits in N tokens.
- **Elastic projection.** The same note can be returned as outline / section / passage /
  full text, and the budget decides. This is possible *only* because glance reads the
  Markdown itself (`source.c`); a black-box renderer cannot do it.
- **Provenance-first.** Every returned span is citable (`note#heading`), so the
  agent's output is verifiable.

### The answer is an overview, not a dossier
An agent rereads everything it was given at each later step, so what it did not need is paid
for many times. The answer is therefore short and lets the agent choose: about 650 tokens of
the best passages, up to ten more matches in one line each, and how many are left. It has no
JSON, scores or sizes, which were a third of the old answer. Measured on whole sessions of an
agent (46 questions on two real vaults, 2026-12-23), with shorter tool descriptions: 28% fewer
tokens, 135 of 138 answers right against 91 of 92. Opening long sections in parts, and several
wordings in one call, were tried and gained nothing.

### Budget is a soft target, never a silent cut
A hard top-*k* cut at the token ceiling risks dropping the one span the agent
needed (the "it was at token 4001" problem). The budget therefore:

- covers **everything printed**, JSON and manifest included, and the receipt reports
  that same figure. The least it prints is an answer without sections (about 60
  tokens plus the query), which a smaller budget cannot shrink.
- returns what fits **plus a truncation manifest** — the best of what was left out
  (anchors + relevance scores, at most a twelfth of the budget unless no section fits)
  and a count of the rest — so the agent *knows* there is more and can
  follow up (`read_section` on a dropped item) or raise the budget. **Never a
  silent drop.**
- falls back **coarse-to-fine**: of a section that does not fit it gives the passages that
  answer, as **extracts**.
- is **shared in two halves** when not everything fits: whole sections, which carry the
  context, and extracts of others, so that more notes are heard. What one half leaves goes
  to the other. On 46 questions on two real vaults the answer was in the bundle 41 times at
  4,000 tokens against 37 with sections alone, and 37 against 34 at 2,000 (2026-12-22; tuned on the same questions).
- selects **diversity-aware**, not pure top-score: cover several relevant
  notes/sections instead of over-spending on one, lowering the chance the needed
  span is starved. Each section taken from a note lowers the worth of its others, so a
  note that answers much better than the rest can still give more than one.
- has a **default** of 1,200 tokens (4,000 with `--json`), so a forgotten budget is bounded instead of
  growing with the vault (on a vault smaller than that, reading the files can cost
  less); an explicit 0 lifts the cap. It is designed for an **iterative loop**
  (get the manifest → drill into the one that matters) — cheaper than reading
  everything and safer than a cutoff.

### Ranking passages: what it changed
How often the first answer (1,200 tokens) holds the answer, over two real vaults (2026-12-24).
The 392 practice questions were written from random paragraphs of them, and searched in an
agent's words; the last row is what agents had really searched for there, and the note they
opened next.

| Questions | sections ranked | passages ranked |
|---|---|---|
| practice, as asked | 276 of 392 (70%) | 329 of 392 (84%) |
| practice, in other words | 125 of 392 (32%) | 162 of 392 (41%) |
| 191 past searches: the note's text is shown | 28 | 42 |

The weights were chosen on half of the practice questions and checked on the other half. The
search is also faster (0.5 s for 830 notes, 0.8 before), as notes are no longer drawn for it.
What the questions could not show came from asking for every word of random odd notes, one by
one: headings with nothing under them, and text after a list item that is a heading, had
dropped out of the search, some of it since before.

### Semantic search: dropped
glance ranks by words and links, with no model and no index. The meaning comes from the agent,
which knows the synonyms and the other language and searches again with other words
(2026-12-23, [STRATEGY.md](../STRATEGY.md)).

How often the answer is in the first 1,000 tokens, for 46 questions over two real vaults
(11,671 passages; a simplified copy of this search, outside glance): as they were asked, and
rewritten in words the notes do not use.

| Ranking | As asked | In other words |
|---|---|---|
| words, the default | 29 | 4 |
| meaning only, multilingual MiniLM | 13 | 3 |
| the best mix of the two | 27 | 4 |
| words, in a search an agent wrote for the question | 21 | 21 |

- **MiniLM finds what is about the same thing, not what answers.** A vault is thousands of
  passages about the same few people and projects: in other words, about a hundred of them
  scored above the right one. Names, codes and dates tell them apart, and weigh little for it.
- **It is heavy.** A model of 220 MB, 11 minutes to read both vaults (9.6 MB of notes), an
  index nearly three times their size, and vectors to redo at every edit.
- **The question's own words come first.** Where they match, a search with more words finds
  less (21 against 29), so other words are for the second try.
- **Tried on 2026-12-23 and left out: synonyms in the first search.** A sentence asking for them
  (PR #60) took Fable's first search from 15 answers to 23, of the 46 questions in other words,
  but the total cost did not clearly change (−4%, between −16% and +12%, over all 92): the
  typical question cost 8% less, the 12 dearest 27% more. Sending the agent's words apart, to
  count less, was no way out: 39 answers as asked but 8 in other words, against 33 and 23 for
  one plain search with all the words, and 35 and 4 for the question alone (glance itself, in
  1,200 tokens).
- EmbeddingGemma-300M did better as asked (28 alone, 31 in the best mix), for 1.2 GB and 43
  minutes. It was not tried in other words.

The MiniLM branch is `feat/semantic-minilm` (PR #26, closed). `--semantic`, which waited for a
model behind it, was removed on 2026-12-23: with hashed words in its place it found as many
answers as the default (35 of 46 with either, in 1,200 tokens) and was slower.

## 7. How it maps onto the existing code (reuse, not green-field)

| Concern                     | Existing module        | Role in the agent layer                     |
|-----------------------------|------------------------|---------------------------------------------|
| Agent-facing JSON exports   | `agent.c`              | extend with the new bounded views           |
| Vault scan + wikilinks      | `vault.c`              | discovery, resolution                       |
| Link graph                  | `graph.c`              | neighbours, graph prior for retrieval       |
| Structured `Doc` + renderer | `render.c`             | coarse-to-fine projection (outline/section) |
| Full-text search            | `search.c`             | lexical/BM25 base                           |
| Atomic write                | `fs_save.c`            | the write API                               |
| Parent-dir watch            | `fswatch.c`            | index invalidation                          |
| **New**                     | `index/`, `mcp`, `edit`, `receipt` | BM25 (+optional dense), MCP server, surgical edits, token accounting |

## 8. The moat

- **Local graph + structure with no mandatory embeddings** — privacy, zero
  per-query cost, deterministic, reproducible.
- **Stable citations** (`note#heading`) — grounded, verifiable output.
- **Owned renderer** — multi-granularity projection a glamour-based tool cannot do.
- **Safe writes** — the retention feature: an agent that can *maintain* the brain.

## 9. Milestones (sequenced for adoption)

- **M1 — bounded reads + budgeted retrieval + token receipt. ✅ shipped.** See
  the CLI surface below.
- **M2 — `glance mcp`. ✅ shipped.** A stdio JSON-RPC 2.0 MCP server exposing the
  eight reads as native tools (`vault_context`, `vault_section`, `vault_outline`,
  `vault_neighbors`, `vault_backlinks`, `vault_since`, `vault_links`,
  `vault_graph`); the tool bodies are the same `agent.c` exports, captured and
  framed. Native in Claude Desktop / Cursor / the SDK — the distribution channel.
  Wiring + tool reference: `docs/MCP.md`. New modules: `json.c` (a small JSON
  parser) and `mcp.c` (the server). Covered by `tests/e2e/AGT-MCP.py`.
- **M3 — semantic search behind a flag. Dropped (§6).**
- **M4 — surgical write API. ✅ shipped.** Structure-addressed edits on the raw
  source (formatting preserved), written atomically: `--edit FILE
  append|insert|replace|before "Heading" "text"` and `--set-frontmatter FILE KEY VALUE`,
  plus the MCP tools `vault_edit` and `vault_set_frontmatter`. The agent declares
  intent + location; glance does the surgery (finds the section by anchor,
  ignores headings inside fenced code, splices cleanly, writes via
  `atomic_write`) and echoes the updated section back. New module: `edit.c`
  (pure; covered by `tests/e2e/AGT-EDIT.py`). Closes the loop; the moat.
- **M5 — the protocol, mechanized: `--doctor` + `--seed`. ✅ shipped.** The
  memory protocol stopped being prose. `--doctor DIR` (`vault_doctor`) measures
  every note — size, age, distinct link degree, dangling links (wikilinks,
  embeds, images, relative `.md` links), TODO/FIXME markers outside code fences — and
  flags unreadable/oversized/stale/orphaned notes. `--seed [DIR]` (`vault_seed`) gives
  any repo a brain in one command: it locates the root, additively scaffolds
  `memory/` (an index that doubles as the protocol, plus
  status/decisions/lessons/history with `TODO(seed)` markers where knowledge
  belongs) and prints repo facts, a step-by-step fill plan for the calling
  agent, a `wire_snippet` for the host AGENTS.md, and the done-check. glance
  writes structure, the calling agent writes knowledge, and doctor exiting 0
  (`summary.clean`) means "brain ready" — the one-shot instantiation of the
  LLM-wiki pattern (raw sources → wiki → schema; ingest/query/lint). New
  modules: `doctor.c`, `seed.c` (pure; covered by `tests/e2e/AGT-DOCTOR.py` and `AGT-SEED.py`); `--edit` gained the
  `before` op so the plan's dated-log backfills stay surgical.

### M1 — shipped command surface
All but `--context` print JSON to stdout; every read view is bounded so it stays token-cheap.

| Command | What it returns |
|---|---|
| `glance --outline FILE [--depth N] [--abstract] [--limit N]` | heading tree, depth-bounded, each heading's `line` in the file and first paragraph as `abstract` |
| `glance --section "FILE#Heading"` | one heading's subtree, the file's own lines `start_line` to `end_line`, + a token `receipt` (anchor matches the heading text, else its slug, else a path `Parent > Child`; `found` says whether it did; one that fits several headings is refused with the names to use) |
| `glance --context "QUERY" DIR [--budget N] [--in FOLDER] [--where KEY=VALUE]... [--since DATE]` | the overview: best passages in full, next matches in one line each ([MCP.md](MCP.md)); with `--json` the budgeted bundle `{query,budget_tokens,chunks,truncated,truncated_more,receipt}`, plus `message` when `chunks` is empty and `filtered_notes` with a filter |
| `glance --neighbors "Note" DIR [--depth H] [--limit N]` | link-graph neighbourhood to H hops, with `direction` (outbound/backlink/both/path); `resolved` names the note used, and a name several notes have is refused |
| `glance --backlinks "Note" DIR [--context] [--limit N]` | notes linking to Note, resolved the same way; `--context` adds the citing line |
| `glance --since TS DIR [--limit N]` | notes modified after Unix time TS, the newest first |

Every answer that is a list, `--links`, `--graph` and `--doctor` included, has one size rule
(`limit.c`): without `--limit` it stops at about 4,000 tokens; `--limit N`
shows the first N entries and `--limit 0` all. The default is a size and not a count because
entries differ by twenty times: a path costs 10 tokens, a backlink with its line up to 150.
Entries stand in order of use to the reader (worst notes, nearest notes, newest changes, most
connected notes), so a cut list is the start of the whole one, and `total` and `shown` say that
it was cut. Counts, the doctor's `summary` and its exit status always cover the whole vault.

Modules (all pure; exercised end to end through the binaries under UBSan, see `feature/MAP.md`): `section.c` (anchor →
subtree + abstract), `receipt.c` (token estimate + saved-% receipt), `extract.c` (the passages
of a note), `bm25.c` (Okapi BM25 lexical core), `context.c` (the budget planner: score order,
diversity, truncation manifest). The vault I/O, indexing, ranking and what is printed live in
`agent_context.c`.

**What is returned and what is searched are two texts.** An agent gets a section as the
bytes of the file (`source_lines`), because it may write it back, and a drawn copy loses link
targets and can cost more than the source. The search reads the same lines without the addresses
of links (`extract_words`): a link is its words.

**An extract is the note's own lines, never a summary** (`extract.c`): the paragraph, list item,
table row or code block that ranks best. It names its lines and what the whole section costs,
and it stands under what it cannot be read without: a row under the table's header, a nested
item under its parent. An agent that needs the exception in the next paragraph can see that
there is more, and at what price.

The read side + MCP + receipt is the adoption wedge (maximum perceived value,
low risk, mostly refinement of existing code). Write comes last because, for the
agents that already have a decent Edit tool, the read side is the bigger
immediate win.

## 10. The growth loop (why OSS adoption compounds)

1. Someone sees the **token-receipt screenshot** — *"I gave Claude my Obsidian
   vault; it answered in 4k tokens what would have cost 130k. Here's the receipt."*
2. `brew install glance` → `glance mcp` → paste three lines into the Claude
   Desktop / Cursor config. Two minutes, zero config.
3. They query their vault → see *their own* receipt → share it → back to step 1.

Everything we build either serves this loop or waits.

## 11. Open questions (decide later, together)

- ~~**Semantic model.**~~ **Dropped (2026-12-23, §6):** no model and no index; the agent
  brings the meaning.
- ~~**Index location.**~~ **No index.** A cache, if one is ever needed, lives in `.glance/`
  inside the vault, git-ignored.
- **Name.** Stays `glance` for now; discoverability handled via README / a
  Homebrew tap (note the OpenStack `glance` CLI name collision).

## 12. Success metrics

- **% tokens saved** (the receipt) versus raw reads — the headline number.
- **Answer quality / recall** versus reading raw files for the same question.
- **Adoption** — installs, GitHub stars, presence in MCP directories.

## 13. Sources

(the market/positioning research behind §§1–4; formerly in AGENT_FEATURES.md)

- [adamsdesk] https://www.adamsdesk.com/posts/linux-markdown-viewers/
- [dev.to] https://dev.to/dunkinfrunkin/i-built-a-markdown-pager-for-the-terminal-because-i-live-in-the-cli-and-nothing-else-worked-h95
- [techtimes] https://www.techtimes.com/articles/315717/20260407/why-use-obsidian-note-taking-graph-view-linked-notes-powerful-knowledge-management.htm
- [medium-graphmd] https://medium.com/@mail_36332/introducing-graphmd-turning-markdown-documents-into-executable-knowledge-graphs-6925d936423f
- [dev.to-kg] https://dev.to/gimalay/markdown-knowledge-graph-for-humans-and-agents-43c4
- [starmorph] https://blog.starmorph.com/blog/karpathy-llm-wiki-knowledge-base-guide
