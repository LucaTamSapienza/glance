# glance as an MCP server

`glance mcp` turns glance into an [MCP](https://modelcontextprotocol.io) server:
it speaks newline-delimited JSON-RPC 2.0 over stdio and exposes the agent-memory
reads as native tools, so any MCP client — Claude Desktop, Cursor, the Agent SDK
— can read a Markdown vault for a fraction of the tokens a raw file read costs.

This is the distribution wedge of the M2 milestone (see `DESIGN.md`). The tool
bodies are the exact same `glance --…` exports; the server just frames them as
JSON-RPC, so the CLI and the MCP surface never drift.

## Connect it

### Claude Desktop
Add glance to `claude_desktop_config.json` (macOS:
`~/Library/Application Support/Claude/claude_desktop_config.json`):

```json
{
  "mcpServers": {
    "glance": {
      "command": "glance",
      "args": ["mcp", "--root", "/Users/you/notes"]
    }
  }
}
```

Use the absolute path (`/usr/local/bin/glance` or `~/.local/bin/glance`) if
`glance` is not on the launcher's `PATH`. Restart Claude Desktop; the glance
tools then appear in any chat.

### Claude Code
```sh
claude mcp add -s user glance -- glance mcp   # every project; drop "-s user" for this project only
claude mcp add -s user notes -- glance mcp --root ~/notes   # one vault, from any project
```

### Cursor / other MCP clients
Point the client at the same command — `glance mcp` over stdio. Cursor:
Settings → MCP → add a server with command `glance`, args `["mcp"]`.

### The folder it keeps to
The tools read and write inside one folder and refuse everything else, also through `..`
or a symlink that leads out. It is the folder after `--root`, or without it the one glance
is started in: Claude Code starts it in the project, while Claude Desktop starts it in `/`,
where it refuses to run without `--root` (`--root /` still means the whole disk). Write the path in full there: `~` is
expanded by a shell, not by a JSON file. Relative paths in a tool call start from that
folder. `vault_seed` writes at the root of the repository, so it is refused when that lies
above the folder. The doctor does not say whether a link or an embed that leads out has a file
at its end. The folder is named in the answer to `initialize`. For several vaults add one server for each.

What a `.gitignore` lists is left out of every answer about a folder, by git's own rules: a
`private/` kept out of the repository, the notes inside `node_modules/`. To search it, name its
folder as `dir`; a search that finds nothing says when something was left out. This keeps a note
from being shown by accident and is no lock: an agent with file tools can still open it, and so
can `vault_section`. `initialize` tells the agent this, and to ask `vault_context` before it opens
files, so the rules of a vault need not say it.

### Try it by hand
The server is just stdio JSON-RPC, so you can drive it from a shell:

```sh
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05"}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' \
  '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"vault_context","arguments":{"dir":"./my-vault","query":"how do we deploy?"}}}' \
  | glance mcp
```

## Tools

Reads are projections (a section, an outline, a neighbourhood) rather than
whole files; `vault_section` also returns a token **receipt** (estimated tokens used vs a whole-file
read), and `vault_context` ends with the same two figures. `vault_context` defaults to a
`budget` of 1,200 tokens; an explicit 0 lifts the cap and returns every matching
section.

Everything a tool says is paid for again at every later step of the agent, the descriptions
of the tools first of all. So these are short, and the detail is here.

The tools that answer with a list (`vault_graph`, `vault_doctor`, `vault_backlinks`,
`vault_neighbors`, `vault_since`, `vault_links`, `vault_outline`) take a `limit`: N shows the
first N entries, 0 all of them, and without one the list stops at about 4,000 tokens. What
matters most comes first, so a cut list is the start of the whole one. A cut answer has `total`,
how many there are, and `shown`, how many are here; an answer without them is whole.
`vault_links` and `vault_outline` answer with a bare array when it is whole and with
`{total,shown,links}` or `{total,shown,headings}` when it is cut.

| Tool | Arguments | Returns |
|------|-----------|---------|
| `vault_context`   | `dir`, `query`, `budget?` (default 1200; 0 = no cap), `in?`, `where?`, `since?` | an overview in plain text (below): the best passages in full, the next matches in one line each, how many more there are |
| `vault_section`   | `file`, `heading?`        | one heading's subtree as the note's own lines, `start_line` to `end_line` of the file (from 1), + a token receipt and `rev`, the revision of the whole note; without `heading`, the whole file; `found` is false when the heading is missing, and one that appears several times is refused (see *Names that mean several things*). A heading's exact text wins over its slug |
| `vault_outline`   | `file`, `depth?`, `abstract?`, `limit?` | the heading tree, depth-bounded, each heading with its `line` in the file (from 1), optional per-heading abstract in plain text |
| `vault_neighbors` | `dir`, `note`, `depth?`, `limit?` | link-graph neighbourhood with direction (an embedded note is a link), the nearest notes first, then the most connected; `resolved` is the note the name led to |
| `vault_backlinks` | `dir`, `note`, `context?`, `limit?` | who links to or embeds this note, optionally with the citing line, the most connected notes first; `resolved` is the note the name led to; with a picture's name, who shows it (`found` is false: it is no note) |
| `vault_since`     | `dir`, `since`, `limit?`  | notes modified after a Unix timestamp, the newest first |
| `vault_links`     | `file`, `limit?`          | a file's outbound links, in its order; `embed` is true on an `![[embed]]` or an image, and a `data:` picture is left out |
| `vault_graph`     | `dir`, `limit?`           | the vault's link graph: the most connected notes first, and the links among the notes shown, one for each pair (`wiki` if any of its links is a `[[wikilink]]`, `embed` if any is an `![[embed]]`); other files are not in it. `limit` holds for `nodes` and for `edges`, and `total` and `shown` count both; a cut answer says in `message` that it is a map of the hubs and what finds the rest |
| `vault_doctor`    | `dir`, `limit?`           | vault hygiene report: per-note size, age, distinct link degree, dangling links (wikilinks, embeds, images, relative `.md` links; a file is looked for next to the note, from the root, then by name in the whole vault), TODO/FIXME markers, and maintenance flags (unreadable/oversized/stale/orphan); the summary carries `clean`. A link whose name several notes have is listed under `ambiguous`, with the note it leads to: a fact, no flag. The notes with the worst problems come first; the summary covers the whole vault whatever is shown. A note with more than 20 dead links lists 20 and has `dangling_total` (`ambiguous_total` for the other list), unless `limit` is 0 |
| `vault_seed`      | `dir?`                    | scaffold a memory vault ("brain") for the repo containing `dir`, additively; returns repo facts, a step-by-step fill plan, a `wire_snippet` for the host AGENTS.md, and the done-check (`vault_doctor` clean) |
| `vault_create`    | `file`, `text`            | a new note holding `text`, its last line ended, and the folders missing on the way; refuses a path where something is, a name that does not end in `.md`, and hidden names; returns its `rev` |
| `vault_edit`      | `file`, `heading`, `text`, `op?`, `if_rev?` | surgically edit a section (`op` = append (default)/insert/replace/before), saved atomically; echoes the new section and `rev`; `replace` keeps the heading, which `text` may bring along; refuses a heading that is missing or appears twice |
| `vault_set_frontmatter` | `file`, `key`, `value`, `if_rev?` | set a YAML frontmatter key, saved atomically; `value` is text, a number, true, false or a JSON list of these; returns the new `rev` |

### What `vault_context` answers

```
== decisions.md:101-109 > 2026-07-01 — Enhanced keyboard is opt-in; legacy stays the default
`keyboard = enhanced` keeps the kitty protocol active so Option/Cmd chords …

== status.md:91-92 > In flight (branches) [part of a section of 320 tokens]
- **feat/wysiwyg-inline — ON HOLD.** Inline WYSIWYG editing, collapsing …

Also, in one line each:
status.md:111 > Open: planes are the right fix); flip enhanced keyboard on by default only after

7 more sections match less well. Search again with other words if something is missing. (1057 of 13613 tokens)
```

- After `==` come the note, its lines and the heading, then the note's date if its frontmatter
  has one, and `(replaced by …)` or its status when it no longer holds.
- The text is the note's own. The heading is left out of it; a table row has its header above,
  a nested list item its parent. `[part of …]` is only the lines of a longer section that
  match, `[start of …]` its opening, `[cut]` a piece of a very long paragraph.
- A one-line match shows where it is and the words around what was asked. Open it with
  `vault_section`, which is also what gives a section back for an edit.
- The last line says what it cost against reading every note that was searched.
- With nothing to show it says why: `no results`, no note passes the filters, or the budget is
  too small.

A program that wants scores, sizes and every field asks the command line:
`glance --context "Q" DIR --json` prints `{query,budget_tokens,chunks,truncated,truncated_more,receipt}`
in at most 4,000 tokens unless `--budget` says otherwise. A `section` chunk is the note's own
lines; an `extract` only those of them that answer (`start_line` to `end_line`, `under`, `cut`,
`section_tokens`); an `abstract` is plain text without links. `truncated` names the best left out.

### Asking only some notes
`vault_context` takes three filters, and a note must pass all that are given. The command
line has the same ones (`--in`, `--where`, repeated for several, `--since`).

| Filter | Example | Keeps the notes |
|--------|---------|-----------------|
| `in` | `"clients/acme"` | in that folder of `dir` and its subfolders |
| `where` | `["status=accepted", "tags=api"]` | whose frontmatter has each value, alone or as an item of a list (`[a, b]` or `- a` lines). The whole value counts, case and accents do not; `[[Acme]]` is found as `Acme` |
| `since` | `"2026-11-01"` | dated that day or later: the later of `date` and `updated` in the frontmatter, or without either the day the file was last written. A copy or a clone writes files anew, so an old undated note can pass; one changed since is not hidden |

The answer then says how many notes passed (`filtered_notes` in JSON), and its cost is compared
with reading those notes only. When none passes, it says so and names a key that no note
has. A malformed filter, and a folder without notes, are errors.

In JSON a chunk carries what its note's frontmatter says of it, when it
does: `status` (or `stato`), `superseded_by`, `date` (or `data`) and `updated`. A note that
was replaced (see [DESIGN.md](DESIGN.md) §6) ranks lower, and is marked in `truncated` too.

Each tool's result is a text content block whose text is what the corresponding
`glance --…` command prints: JSON, except for the overview of `vault_context`. Errors are
JSON everywhere.

## Names that mean several things

glance does not pick one for you. The refusal is an error (`isError`, exit status 1)
that lists what to ask for instead, at most 20 of them, and `matches` counts them all:

```json
{"ok":false,"error":"several notes have this name","note":"status","matches":2,"candidates":["a/status.md","b/status.md"]}
{"ok":false,"error":"heading is ambiguous","matches":3,"lines":[5,11,19],"candidates":["1.2 > Added","1.1 > Added","Added @19"]}
```

- **A `note`** is a name (`status`), the end of a path (`a/status`) or a path. A name
  whose folder is wrong is not found.
- **A `heading`** is a heading's text, its slug, or a path in the outline,
  `Parent > Child`, each part right above the next. Two with the same text under the
  same parent are told apart by their line, `Added @19`; when the note has changed and
  the line is another, nothing matches. The exact text of a heading comes first, so one
  called "A > B" is found by that. `vault_section` and `vault_edit` read it alike.
- **A link** cannot be refused, so it follows one rule everywhere, the Reader included:
  the note at its path; else, for a bare name, the one in the same folder; else the only
  one with that name; else the nearest, which the doctor lists as `ambiguous`. A path that
  fits none of several notes with that name is dangling.

## Protocol notes

- **Transport:** stdio, one JSON-RPC message per line (no embedded newlines).
- **Methods:** `initialize`, `tools/list`, `tools/call`, `ping`, and
  `notifications/*` (notifications get no response). `initialize` echoes the
  client's `protocolVersion`.
- **Size:** a folder with more than 100,000 notes, or a million entries of any kind, is
  refused instead of answered in part: name a smaller one.
- **Errors:** standard JSON-RPC codes — `-32700` parse error, `-32600` not a
  request (a batch included), `-32601` method not found, `-32602` unknown tool,
  `-32603` no room for the answer. A tool that fails, or gets a missing or
  mistyped argument, answers with `isError: true` and the reason, and a mistyped
  write changes nothing.
- **Text comes back as it is in the file:** a section keeps its links, markers, tables and
  line endings, so what `vault_section` returns can be changed and given back to `vault_edit`
  with `op` = replace; given back unchanged it leaves the file byte-identical. Only a byte
  that is not UTF-8 cannot travel in JSON: it comes back as U+FFFD, so do not write such a
  section back. A byte order mark is left out.
- **Writes are surgical:** `vault_edit` / `vault_set_frontmatter` change a
  section or a frontmatter key in place (formatting preserved) and save
  atomically — the agent never rewrites a whole file. Writers of the same note take
  turns, a symlink is followed instead of replaced, and a read-only note is refused.
- **Lost updates:** `rev` names one version of a note's bytes. Send the one you read as
  `if_rev` (`--if-rev` in the shell) and the write is refused, changing nothing, when anybody
  has changed the note since, in any section; the check is made under the lock of the write.
  Read again then: the refusal does not give the new `rev`, because a retry with it would
  undo the change it warns about. Without `if_rev` a write goes through as before.
- **Frontmatter values:** a list must be a JSON list (in the shell `'["a","b"]' --json`); text
  that looks like one stays text. In a list, text that YAML would read as a number, a date or a
  boolean is quoted; on its own it is written as it is, so `"5"` and `5` give the same line.
