# AGENTS.md

How to work in this repository, human or agent, whatever tool you drive.
`CLAUDE.md` imports this file; nothing here has a second copy. Every session
loads it, so `make check` keeps it under 1,500 words: add a line only if no check
can hold the rule and it changes what a reader would do anyway.

**glance** is a terminal Markdown reader/editor in C that doubles as an
agent-native memory layer over a folder of notes: a TUI for the person, cheap
bounded reads and surgical writes (CLI and MCP) for the agent. The vision, and
the test for whether a change belongs, is [STRATEGY.md](STRATEGY.md).

## Read first

| When the work touches | Read first |
|---|---|
| anything non-trivial | `memory/`, by query (below): current state, past decisions, known traps |
| code in `src/` | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): module map and **invariants** |
| the TUI, or anything a terminal draws | the `verify-glance` skill: [.agents/skills/verify-glance/SKILL.md](.agents/skills/verify-glance/SKILL.md) |
| a feature's behaviour | its section in [feature/MAP.md](feature/MAP.md) and its note in `review/` |
| retrieval, receipts, the write API | [docs/DESIGN.md](docs/DESIGN.md) |
| MCP tools | [docs/MCP.md](docs/MCP.md) |
| key bindings, themes, export | [docs/READER.md](docs/READER.md) |
| `memory/` itself | [memory/MEMORY.md](memory/MEMORY.md): when to write, rewrite or delete |
| the Claude Code plugin | `commands/`, `skills/`, `.claude-plugin/`; they run the *installed* glance, so `make install` first |

## Ask glance, and quote the receipt

Query the notes with glance instead of reading whole files:

```sh
./glance --context "your question" memory/ --budget 2000   # state, decisions, lessons
./glance --section "memory/status.md#Open"                 # exactly one section
./glance --outline docs/DESIGN.md --depth 2 --abstract     # structure before content
```

Each retrieval carries a token receipt. When you report what you found, say what
the lookup saved ("glance: 483 of 2,281 tokens, 78% saved"). Read files raw for
source code, or when you need a whole file verbatim.

Never run `./glance` in the background or with `&`: without a controlling
terminal it spins at 100% CPU.

## Build and check

```sh
make            # ./glance (TUI + CLI) and ./glance-render
make check      # the gate: everything below plus lints; lists every failure at once
make test       # end-to-end scenarios, ~1 s   (SAN=1: the same on sanitizer builds)
make test-ui    # native-preview WebKit suite (macOS GUI session, not in the gate)
make install    # copy to $(PREFIX)/bin, default /usr/local
./glance --help # every command and key binding
```

Needs `brew install md4c notcurses pkg-config` and Python 3.9+ (standard library
only). `make check` must be green before you push; CI runs the same command.

## The loop

1. **Agree.** Before the first edit of a non-trivial change, write one line:
   `Success bar: <what must be true>. Check: <how it will be seen>.`
2. **Change** the code, and in the same change the review checks, the docs page
   and `memory/status.md` that describe it.
3. **Gate.** Run `make check` and fix every failure in one round.
4. **See it.** If a terminal shows it, drive it with `verify-glance` and quote the
   screen. A green suite says nothing about the Reader: it once passed while a
   table fix misaligned every wide row on screen.
5. **Land by PR.** Say what changed, the evidence, and what could break. Merging,
   releases and anything irreversible are the owner's call.

When the same mistake happens twice, first remove the example it was copied from,
then fix it as high as it holds: a design that cannot express it, a lint in
`scripts/check.py` whose message names the fix, a test, and prose here last.

## Features and reviews

`feature/MAP.md` has one `## ID — name` section per feature. `review/<ID>.md` says
how it is judged (*How I judge it*) and lists the `## Checks` derived from that:
stable IDs, each observable from outside and, when it comes from a sentence there,
quoting it. A check with no quote guards behaviour the note does not mention.

- A check line is `- ID-n  text`. Plain checks are asserted once by
  `tests/e2e/<ID>.py` with `t.check("ID-n", condition)`; `[ui]` ones by
  `make test-ui`; `[manual]` ones are not in the suite: run them with
  `verify-glance` after any change that could affect them. `[gap]` ones are wanted
  but not true yet: closing one means turning it into a plain or `[manual]` check.
- **Tests are end-to-end only: no unit tests.** They drive a built binary and
  check output, exit status and files. Helpers are in `tests/e2e/e2e.py`.
- Before a scenario counts, show each new check failing once on a build with
  that behaviour broken, then passing.
- **The map entries and *How I judge it* belong to the owner.** Change them only
  when the owner asks; then update the checks and the scenario with them. Notes
  marked `intent: delegated` were answered by an agent standing in for the owner:
  where one and the owner disagree, the owner is right.
- A new feature needs a map section, a review note and a scenario.

## Conventions

- Every function has an English `/* ... */` comment saying what it does: in the
  header when exported, above the definition when static. Inline comments only for
  what the code cannot show.
- vi-style keys: `i` Insert, `e` Split, `Esc` Reader. Do not swap them.
- `[ ( {` auto-close; backticks and code fences never do.
- Commits credit the author only: no `Co-Authored-By`, no assistant trailer.

## Memory

`memory/` is the project's living state, and glance eating its own cooking. After
any non-trivial change, update it in the same change: `status.md` for what is
true now, `decisions.md` for a choice someone could second-guess, `lessons.md`
only for real surprises. Rewrite stale lines instead of appending, with absolute
dates; git keeps the history. `make check` runs the doctor on it.
