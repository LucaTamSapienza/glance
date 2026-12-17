"""AGT-MCP: the stdio MCP server and its untrusted-input boundary."""
import json


def call(i, name, **args):
    return {"jsonrpc": "2.0", "id": i, "method": "tools/call",
            "params": {"name": name, "arguments": args}}


def run(t):
    vault = t.dir / "vault"
    note = t.note("vault/a.md", "# Alpha\n\n## Tasks\n\n- one\n\n## Notes\n\nbody [[b]]\n\n### Deep\n\nx\n")
    t.note("vault/b.md", "# Beta\n\nsee [[a]]\n")

    replies, res = t.mcp({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                          "params": {"protocolVersion": "2024-11-05"}},
                         {"jsonrpc": "2.0", "method": "notifications/initialized"},
                         {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
                         {"jsonrpc": "2.0", "id": "str-id", "method": "ping"},
                         {"jsonrpc": "2.0", "id": 3, "method": "no/such/method"},
                         call(4, "does_not_exist"))
    by_id = {r["id"]: r for r in replies}
    t.check("AGT-MCP-1", res.code == 0 and len(replies) == 5
            and by_id[1]["result"]["serverInfo"]["name"] == "glance"
            and by_id[1]["result"]["protocolVersion"] == "2024-11-05"
            and "str-id" in by_id)
    tools = {x["name"]: x for x in by_id[2]["result"]["tools"]}
    expected = {"vault_context", "vault_section", "vault_outline", "vault_neighbors",
                "vault_backlinks", "vault_since", "vault_links", "vault_graph",
                "vault_doctor", "vault_seed", "vault_edit", "vault_set_frontmatter"}
    t.check("AGT-MCP-2", set(tools) == expected and all("inputSchema" in x for x in tools.values()))
    t.check("AGT-MCP-3", by_id[3]["error"]["code"] == -32601 and by_id[4]["error"]["code"] == -32602)

    # Each tool answers with the same JSON the matching CLI flag prints.
    payload, result = t.tool("vault_outline", file=str(note), depth=2)
    cli = t.glance("--outline", note, "--depth", 2).json()
    t.check("AGT-MCP-4", payload == cli and result["isError"] is False)
    payload, _ = t.tool("vault_context", dir=str(vault), query="tasks one", budget=200)
    t.check("AGT-MCP-5", bool(payload.get("chunks")) and payload["chunks"][0]["note"] == "a.md"
            and "saved_pct" in payload["receipt"])

    # Writes through MCP land on disk exactly like the CLI.
    payload, _ = t.tool("vault_edit", file=str(note), heading="Tasks", op="append", text="- two")
    t.check("AGT-MCP-6", payload["ok"] is True and note.read().index("- two") > note.read().index("- one"))

    # Hostile input: each bad line is rejected with a parse error and the server survives.
    hostile = ["[" * 100000 + "]" * 100000,
               '{"jsonrpc":"2.0","id":9,"method":"ping","params":{"x":"\\ud800"}}',
               '{"jsonrpc":"2.0","id":9,"method":"ping","params":{"x":"\\udc00"}}',
               '{"jsonrpc":"2.0","id":9,"method":"ping","params":{"x":"a\\u0000b"}}',
               '{"jsonrpc":"2.0","id":9,"method":"ping","params":{"x":1e9999}}',
               "not json at all"]
    replies, res = t.mcp(*hostile, {"jsonrpc": "2.0", "id": 10, "method": "ping"})
    t.check("AGT-MCP-7", res.code == 0 and len(replies) == len(hostile) + 1
            and all(r.get("error", {}).get("code") == -32700 for r in replies[:-1])
            and replies[-1] == {"jsonrpc": "2.0", "id": 10, "result": {}})

    # Output is always valid UTF-8 JSON, even when the note holds non-ASCII text.
    uni = t.note("vault/u.md", "# Café ☕\n\ntext\n")
    replies, res = t.mcp(call(11, "vault_outline", file=str(uni)))
    text = replies[0]["result"]["content"][0]["text"]
    t.check("AGT-MCP-8", "Café ☕" in json.loads(text)[0]["title"])

    # A tool given bad arguments reports the problem as content, not a crash.
    replies, res = t.mcp(call(12, "vault_outline"), call(13, "vault_ping_missing"),
                         {"jsonrpc": "2.0", "id": 14, "method": "ping"})
    t.check("AGT-MCP-9", res.code == 0 and len(replies) == 3 and replies[0]["id"] == 12
            and "cannot read" in replies[0]["result"]["content"][0]["text"] and replies[-1]["id"] == 14)
