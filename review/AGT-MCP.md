---
feature: AGT-MCP
intent: delegated
---
# AGT-MCP review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high. Luca confirms or rewrites it, then sets `intent: owner`.

I add glance to Claude with the one line from the README, ask a question about my vault, and see whether it uses the tool and gets the same answer I get in the shell. That is the first test: same command, same answer, reads and writes. Then I treat the other end as hostile and send garbage. I reject it at once if the server dies, if it writes something the command line would refuse, or if a failure comes back looking like a success, because the agent will believe it. I don't care about protocol features no client of mine uses, such as resources or prompts, or about the exact number of tools.

Basis: STRATEGY.md "The MCP tools run the exact CLI exports" and "Everything an agent sends is untrusted input"; commit `0f76c3f`; docs/archive/REVIEW.md.

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

- AGT-MCP-1  `initialize` returns server name `glance` and echoes the protocol version; a notification gets no reply; a string id is echoed back.
- AGT-MCP-2  `tools/list` returns exactly the twelve vault tools, each with an input schema.
- AGT-MCP-3  An unknown method answers -32601 and an unknown tool -32602.
- AGT-MCP-4  `vault_outline` returns the same JSON as `glance --outline` and is not flagged as an error. ("same command, same answer")
- AGT-MCP-5  `vault_context` returns ranked chunks and a token receipt.
- AGT-MCP-6  `vault_edit` appends to the section on disk.
- AGT-MCP-7  Well-formed nesting 100000 deep, a lone high and a lone low surrogate, an interior NUL, `1e9999` and non-JSON each get -32700, and the following request is answered; the process exits 0. ("send garbage")
- AGT-MCP-8  Non-ASCII note titles come back intact in valid JSON.
- AGT-MCP-9  A tool called with missing arguments answers with a message, not a crash, and the server keeps serving.
- AGT-MCP-10 [gap]  `vault_context` on a missing folder is flagged `isError`. ("a failure comes back looking like a success")
