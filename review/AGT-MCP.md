---
feature: AGT-MCP
intent: owner
---
# AGT-MCP review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I add glance to Claude with the one line from the README, ask a question about my vault, and see whether it uses the tool and gets the same answer I get in the shell. That is the first test: same command, same answer, reads and writes. Then I treat the other end as hostile and send garbage. I reject it at once if the server dies, if it writes something the command line would refuse, or if a failure comes back looking like a success, because the agent will believe it. I don't care about protocol features no client of mine uses, such as resources or prompts, or about the exact number of tools.

Basis: STRATEGY.md "The MCP tools run the exact CLI exports" and "Everything an agent sends is untrusted input"; commit `0f76c3f`; docs/archive/REVIEW.md.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- AGT-MCP-1  `initialize` returns server name `glance` and echoes the protocol version; a notification gets no reply; a string id is echoed back.
- AGT-MCP-2  `tools/list` returns exactly the thirteen vault tools, each with an input schema.
- AGT-MCP-3  An unknown method answers -32601 and an unknown tool -32602.
- AGT-MCP-4  `vault_outline` returns the same JSON as `glance --outline` and is not flagged as an error. ("same command, same answer")
- AGT-MCP-5  `vault_context` returns the best passages first, the same text as `glance --context`. ("same command, same answer")
- AGT-MCP-6  `vault_edit` appends to the section on disk.
- AGT-MCP-7  Well-formed nesting 100000 deep, a lone high and a lone low surrogate, an interior NUL, `1e9999` and non-JSON each get -32700, and the following request is answered; the process exits 0. ("send garbage")
- AGT-MCP-8  Non-ASCII note titles come back intact in valid JSON.
- AGT-MCP-9  A tool called with missing arguments answers with a message, not a crash, and the server keeps serving.
- AGT-MCP-10  `vault_context` on a missing folder is flagged `isError`. ("a failure comes back looking like a success")
- AGT-MCP-11  Every tool flags its failure with `isError` and a reason: a missing folder, a missing file, a missing heading. A doctor that finds something is not a failure. ("a failure comes back looking like a success")
- AGT-MCP-12  A write with a missing, null or mistyped argument is flagged, names the argument and leaves the note byte-identical. ("a failure comes back looking like a success")
- AGT-MCP-13  A number that is negative, fractional, too large or sent as text is refused where the tool cannot use it; a null optional argument means the default.
- AGT-MCP-14  The id comes back exactly as it was sent, also a number too large for a double.
- AGT-MCP-15  A message without an id, whatever its method, gets no answer and runs nothing; a blank line is ignored.
- AGT-MCP-16  A batch, or JSON that is not a request, answers -32600 and a line with a NUL byte -32700, so the client is never left waiting.
- AGT-MCP-17  A `file` that is a pipe or a folder is refused at once instead of blocking the server. ("the server dies")
- AGT-MCP-18  When no temporary file can be made, the tool does not run, the call gets an error and nothing else reaches the protocol stream.
- AGT-MCP-19  With `--root DIR` no tool reads or writes outside `DIR`, through an absolute path, `..`, a linked note, a linked folder or a folder whose name only starts the same; the refusal is flagged, names `DIR` and does not tell whether the file exists. ("treat the other end as hostile")
- AGT-MCP-20  Inside `DIR` every path works as before and a relative one starts there; without `--root` the folder is the one glance was started in.
- AGT-MCP-21  `vault_seed` writes nothing when the repository around it starts above `DIR` or its `memory/` leads out. ("treat the other end as hostile")
- AGT-MCP-22  A `--root` that is not a folder, or an argument `glance mcp` does not know, ends it with status 2 and a message before it serves anything.
- AGT-MCP-23  With `--root` the doctor does not tell whether a file a link names outside `DIR` exists, while a missing one inside is still reported. ("treat the other end as hostile")
- AGT-MCP-24  `initialize` tells the client which folder the tools reach.
- AGT-MCP-25  Started in `/` without `--root`, as Claude Desktop does, it ends with status 2 and a message that asks for `--root`; `--root /` is taken at its word. ("treat the other end as hostile")
- AGT-MCP-50  `vault_context` with `in`, `where` and `since` gives the same answer as the command line. ("same command, same answer")
- AGT-MCP-51  A `where` that is not a list of strings, a `since` that is a number, and what the command line refuses are flagged; null and an empty `where` ask for nothing. ("a failure comes back looking like a success")
- AGT-MCP-52  `in` cannot lead out of the folder served, by `..`, an absolute path or a link, and the refusal does not tell whether that folder exists. ("treat the other end as hostile")
- AGT-MCP-35  `vault_create` gives the same answer and the same file as `glance --create`; a note that exists and a missing text are refused. ("same command, same answer")
- AGT-MCP-36  `vault_create` makes no file and no folder outside `DIR`, whether the way out is an absolute path, `..`, a linked folder, a link that leads nowhere or `..` after a folder that does not exist. ("treat the other end as hostile")
- AGT-MCP-37  `vault_set_frontmatter` writes a list, a number and a boolean as such; an object, a list in a list, a null or a line break in an item is refused and leaves the note byte-identical.
- AGT-MCP-38  `vault_edit` and `vault_set_frontmatter` with an `if_rev` the note no longer has are flagged and change nothing; the `rev` a write returns is good for the next. ("a failure comes back looking like a success")
- AGT-MCP-45  `vault_section` answers as `glance --section` does, and its text given back to `vault_edit` with `op` = replace leaves the note byte-identical, CRLF included. ("same command, same answer")
- AGT-MCP-30  The seven tools that answer with a list give the same bytes as their command, by default, with `limit: 3` and with `limit: 0`, and no default answer passes 4,000 tokens. ("same command, same answer")
- AGT-MCP-31  A `limit` that is negative, fractional or text is refused by each of them, and null means the default.
- AGT-MCP-40  A note or heading that means several things is refused through MCP with the answer of the command line, flagged `isError`, and the longer name works in both. ("same command, same answer")
- AGT-MCP-53  `glance --version` prints `glance` and a version like 1.2.3, and the server gives the same one.
- AGT-MCP-54  `initialize` tells the agent to ask `vault_context` before it opens files, and how to search what `.gitignore` leaves out, in under 600 characters.
