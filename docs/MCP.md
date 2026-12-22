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
above the folder. The doctor does not say whether a link that leads out has a file at its
end. The folder is named in the answer to `initialize`. For several vaults add one server for each.

### Try it by hand
The server is just stdio JSON-RPC, so you can drive it from a shell:

```sh
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05"}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' \
  '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"vault_context","arguments":{"dir":"./my-vault","query":"how do we deploy?","budget":4000}}}' \
  | glance mcp
```

## Tools

Reads are projections (a section, an outline, a neighbourhood) rather than
whole files; `vault_context` and `vault_section` also return a token **receipt**
(estimated tokens used vs a whole-file read). `vault_context` defaults to a
`budget` of 4,000 tokens; an explicit 0 lifts the cap and returns every matching
section.

| Tool | Arguments | Returns |
|------|-----------|---------|
| `vault_context`   | `dir`, `query`, `budget?` (default 4000; 0 = no cap), `semantic?` | budgeted retrieval bundle: ranked sections (BM25 + a link-graph prior), with diversity, coarse-to-fine projection, a truncation manifest (the best left out, plus a count of the rest), and a receipt; the budget and receipt cover the whole answer, and `message` says when there are no results |
| `vault_section`   | `file`, `heading?`        | one heading's subtree + a token receipt; `found` is false when the heading is missing, and one that appears several times is refused (see *Names that mean several things*). A heading's exact text wins over its slug |
| `vault_outline`   | `file`, `depth?`, `abstract?` | the heading tree, depth-bounded, optional per-heading abstract |
| `vault_neighbors` | `dir`, `note`, `depth?`   | link-graph neighbourhood with direction; `resolved` is the note the name led to |
| `vault_backlinks` | `dir`, `note`, `context?` | who links here, optionally with the citing line; `resolved` is the note the name led to |
| `vault_since`     | `dir`, `since`            | notes modified after a Unix timestamp |
| `vault_links`     | `file`                    | a file's outbound links |
| `vault_graph`     | `dir`                     | the whole vault's link graph |
| `vault_doctor`    | `dir`                     | vault hygiene report: per-note size, age, distinct link degree, dangling links (wikilinks, embeds, relative `.md` links), TODO/FIXME markers, and maintenance flags (unreadable/oversized/stale/orphan); the summary carries `clean`. A link whose name several notes have is listed under `ambiguous`, with the note it leads to: a fact, no flag |
| `vault_seed`      | `dir?`                    | scaffold a memory vault ("brain") for the repo containing `dir`, additively; returns repo facts, a step-by-step fill plan, a `wire_snippet` for the host AGENTS.md, and the done-check (`vault_doctor` clean) |
| `vault_edit`      | `file`, `heading`, `text`, `op?` | surgically edit a section (`op` = append (default)/insert/replace/before), saved atomically; echoes the new section; refuses a heading that is missing or appears twice |
| `vault_set_frontmatter` | `file`, `key`, `value` | set a YAML frontmatter key, saved atomically |

Each tool's result is a text content block whose text is the same JSON the
corresponding `glance --…` command prints, so an agent can parse it directly.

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
- **Writes are surgical:** `vault_edit` / `vault_set_frontmatter` change a
  section or a frontmatter key in place (formatting preserved) and save
  atomically — the agent never rewrites a whole file. Writers of the same note take
  turns, a symlink is followed instead of replaced, and a read-only note is refused.
