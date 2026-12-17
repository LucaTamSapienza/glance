---
feature: AGT-MCP
intent: agent-draft
---
# AGT-MCP review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I wire `glance mcp` into an MCP client and look at three things. First the handshake: it identifies itself, lists the twelve vault tools with schemas, and answers unknown methods and tools with the standard errors instead of dying. Second parity: a tool must give the same answer as the matching command-line flag, and a write through a tool must change the file the same way. Third the boundary: this server reads text from whatever is on the other end, so I feed it junk (absurdly deep nesting, lone surrogates, NUL bytes, numbers that overflow, plain garbage). Each must get a parse error and the next request must still be answered.

## Checks

- AGT-MCP-1  `initialize` returns server name `glance` and echoes the protocol version; a notification gets no reply; a string id is echoed back. ("identifies itself")
- AGT-MCP-2  `tools/list` returns exactly the twelve vault tools, each with an input schema.
- AGT-MCP-3  An unknown method answers -32601 and an unknown tool -32602. ("standard errors")
- AGT-MCP-4  `vault_outline` returns the same JSON as `glance --outline` and is not flagged as an error. ("same answer as the command-line flag")
- AGT-MCP-5  `vault_context` returns ranked chunks and a token receipt.
- AGT-MCP-6  `vault_edit` appends to the section on disk. ("a write must change the file")
- AGT-MCP-7  Well-formed nesting 100000 deep, a lone high and a lone low surrogate, an interior NUL, `1e9999` and non-JSON each get -32700, and the following request is answered; the process exits 0. ("the next request must still be answered")
- AGT-MCP-8  Non-ASCII note titles come back intact in valid JSON.
- AGT-MCP-9  A tool called with missing arguments answers with a message, not a crash, and the server keeps serving.
