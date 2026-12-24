"""AGT-MCP: the stdio MCP server and its untrusted-input boundary."""
import json
import os
import re
import sys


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
    version = t.glance("--version").out
    t.check("AGT-MCP-53", re.fullmatch(r"glance \d+\.\d+\.\d+\n", version)
            and by_id[1]["result"]["serverInfo"]["version"] == version.split()[1], version)
    tools = {x["name"]: x for x in by_id[2]["result"]["tools"]}
    expected = {"vault_context", "vault_section", "vault_outline", "vault_neighbors",
                "vault_backlinks", "vault_since", "vault_links", "vault_graph",
                "vault_doctor", "vault_seed", "vault_create", "vault_edit", "vault_set_frontmatter"}
    t.check("AGT-MCP-2", set(tools) == expected and all("inputSchema" in x for x in tools.values()))
    t.check("AGT-MCP-3", by_id[3]["error"]["code"] == -32601 and by_id[4]["error"]["code"] == -32602)

    # Each tool answers with the same JSON the matching CLI flag prints.
    payload, result = t.tool("vault_outline", file=str(note), depth=2)
    cli = t.glance("--outline", note, "--depth", 2).json()
    t.check("AGT-MCP-4", payload == cli and result["isError"] is False)
    text, failed = t.overview(dir=str(vault), query="tasks one", budget=200)
    t.check("AGT-MCP-5", not failed and text.startswith("== a.md:") and text == t.glance("--context", "tasks one", vault, "--budget", 200).out)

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
            and "missing argument: file" in replies[0]["result"]["content"][0]["text"] and replies[-1]["id"] == 14)

    # A failure is flagged, in every tool, and says what is wrong; a doctor with findings is no failure.
    def answers(*requests, root=None):
        """id -> (isError, text) of each tool call."""
        replies, _ = t.mcp(*requests, root=root)
        return {r["id"]: (r["result"]["isError"], r["result"]["content"][0]["text"]) if "result" in r else (True, r["error"]["message"])
                for r in replies}

    gone = str(t.dir / "gone")
    dirs = {"vault_context": {"query": "x"}, "vault_neighbors": {"note": "a"}, "vault_backlinks": {"note": "a"},
            "vault_since": {"since": 0}, "vault_graph": {}, "vault_doctor": {}, "vault_seed": {}}
    files = {"vault_section": {}, "vault_outline": {}, "vault_links": {},
             "vault_edit": {"heading": "Tasks", "text": "x"}, "vault_set_frontmatter": {"key": "k", "value": "v"}}
    got = answers(*[call(n, n, dir=gone, **a) for n, a in dirs.items()], *[call(n, n, file=gone, **a) for n, a in files.items()],
                  call("heading", "vault_edit", file=str(note), heading="Nope", text="x"), call("doctor", "vault_doctor", dir=str(vault)))
    doctor = got.pop("doctor")
    t.check("AGT-MCP-10", got["vault_context"][0] is True and "cannot read" in got["vault_context"][1])
    t.check("AGT-MCP-11", len(got) == 13 and all(err and json.loads(text)["error"] for err, text in got.values())
            and doctor[0] is False and json.loads(doctor[1])["summary"]["clean"] is False)

    # A write whose arguments are incomplete or mistyped changes nothing.
    before = note.read()
    edit = dict(file=str(note), heading="Tasks", op="replace")
    got = answers(call(1, "vault_edit", **edit), call(2, "vault_edit", text=["x"], **edit), call(3, "vault_edit", text=None, **edit),
                  call(4, "vault_edit", file=str(note), heading="Tasks", op=2, text="x"),
                  call(5, "vault_set_frontmatter", file=str(note), key="k", value={"a": 1}),
                  call(6, "vault_set_frontmatter", file=str(note), value="v"),
                  {"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {"name": "vault_edit", "arguments": [1]}})
    t.check("AGT-MCP-12", len(got) == 7 and all(err for err, _ in got.values()) and note.read() == before
            and "missing argument: text" in got[1][1] and "text must be a string" in got[2][1])

    # Numbers no tool can use are refused; the largest that fit are used.
    ctx = dict(dir=str(vault), query="body")
    got = answers(*[call(i, "vault_context", budget=b, **ctx) for i, b in enumerate((-5, 1e300, 2.0 ** 64, 200.5, "200", 0, 2 ** 53))],
                  call(7, "vault_outline", file=str(note), depth=1e300), call(8, "vault_since", dir=str(vault), since=-1e300),
                  call(9, "vault_outline", file=str(note), depth=2 ** 40), call(10, "vault_context", budget=None, **ctx))
    t.check("AGT-MCP-13", [got[i][0] for i in range(11)] == [True] * 5 + [False] * 2 + [True] * 2 + [False] * 2
            and "budget must be a whole number" in got[0][1] and len(json.loads(got[9][1])) == 4
            and got[10][1] == t.glance("--context", "body", vault).out)

    # Every request gets exactly one answer, under its own id; a notification gets none.
    ids = ["12345678901234567890", "9007199254740993", "-1", "1.50", '"\u00e9"', "null"]
    res = t.glance("mcp", stdin="".join('{"jsonrpc":"2.0","id":%s,"method":"ping"}\n' % i for i in ids))
    t.check("AGT-MCP-14", res.out == "".join('{"jsonrpc":"2.0","id":%s,"result":{}}\n' % i for i in
                                            ids[:4] + ['"\u00e9"', "null"]))
    vaultless = {"jsonrpc": "2.0", "method": "tools/call",
                 "params": {"name": "vault_edit", "arguments": dict(edit, text="gone")}}
    replies, _ = t.mcp({"jsonrpc": "2.0", "method": "ping"}, {"jsonrpc": "2.0", "method": "tools/list"}, vaultless, " \t",
                       {"jsonrpc": "2.0", "id": 1, "method": "ping"})
    t.check("AGT-MCP-15", [r["id"] for r in replies] == [1] and note.read() == before)
    odd = ["[%s]" % json.dumps(call(1, "vault_graph", dir=str(vault))), "[]", "5", "null", "{}", '{"id":3}', '{"id":4,"method":5}',
           '{"id":true,"method":"ping"}', '{"jsonrpc":"2.0","id":5,"method":"ping"}\0{']
    replies, _ = t.mcp(*odd, {"jsonrpc": "2.0", "id": 99, "method": "ping"})
    t.check("AGT-MCP-16", [r.get("error", {}).get("code") for r in replies] == [-32600] * 8 + [-32700, None]
            and [r["id"] for r in replies] == [None] * 5 + [3, 4, None, None, 99])

    # A pipe would block the server for good; with no temporary file a tool cannot answer, and says so.
    os.mkfifo(t.dir / "pipe.md")
    got = answers(*[call(n, n, file=str(t.dir / "pipe.md"), **a) for n, a in files.items()], call("folder", "vault_section", file=str(vault)))
    t.check("AGT-MCP-17", len(got) == 6 and all(err and "not a regular file" in text for err, text in got.values()))
    env, t.env = t.env, lambda: dict(env(), TMPDIR=gone)
    replies, _ = t.mcp(call(1, "vault_section", file=str(note)), {"jsonrpc": "2.0", "id": 2, "method": "ping"})
    t.env = env
    t.check("AGT-MCP-18", [r["id"] for r in replies] == [1, 2] and (sys.platform != "darwin" or replies[0]["error"]["code"] == -32603))

    # The tools reach nothing outside the folder served, whatever path leads there.
    refusal = "outside the folder this server keeps to"
    kept, secret = t.dir / "kept", t.note("private/s.md", "# Secret\n\n## Tasks\n\nhidden\n")
    t.note("kept/in.md", "# In\n\n## Tasks\n\n[[in]]\n")
    t.note("kept-too/s.md", "# Secret\n\nhidden\n")
    (kept / "link.md").symlink_to(t.dir / "private/s.md")
    (kept / "door").symlink_to(t.dir / "private")
    (kept / "new.md").symlink_to(t.dir / "private/new.md")
    tree = lambda: sorted((str(p), p.read_bytes() if p.is_file() else b"") for p in t.dir.rglob("*") if "home" not in p.parts)
    before = tree()
    out_files = [str(secret), "../private/s.md", "link.md", "door/s.md", "new.md", "../private/none.md", str(t.dir / "kept-too/s.md")]
    out_dirs = [str(t.dir / "private"), "..", "door", "../private/none", str(t.dir / "kept-too")]
    calls = [call("%s %s" % (n, f), n, file=f, **a) for n, a in files.items() for f in out_files]
    calls += [call("%s %s" % (n, d), n, dir=d, **a) for n, a in dirs.items() for d in out_dirs]
    got = answers(*calls, root=kept)
    t.check("AGT-MCP-19", len(got) == len(calls) and tree() == before
            and all(err and json.loads(text) == {"ok": False, "error": refusal, "root": str(kept)} for err, text in got.values()),
            [k for k, (err, text) in got.items() if refusal not in text])

    # Inside it everything works, relative paths starting there; without --root it is the folder of the start.
    repo = os.path.abspath(__file__)
    got = answers(call("rel", "vault_edit", file="in.md", heading="Tasks", text="more"), call("abs", "vault_outline", file=str(kept / "in.md")),
                  call("dot", "vault_context", dir=".", query="tasks"), call("gone", "vault_outline", file="none.md"), root="kept")
    plain = answers(call("in", "vault_outline", file="private/s.md"), call("out", "vault_section", file=repo),
                    call("dir", "vault_graph", dir=os.path.dirname(repo)))
    t.check("AGT-MCP-20", [got[k][0] for k in ("rel", "abs", "dot", "gone")] == [False] * 3 + [True] and "cannot read" in got["gone"][1]
            and "more" in (kept / "in.md").read_text() and "== in.md:" in got["dot"][1] and "Secret" not in got["dot"][1]
            and [plain[k][0] for k in ("in", "out", "dir")] == [False, True, True] and refusal in plain["out"][1] + plain["dir"][1])

    # vault_seed writes at the root of the repository, which can lie above the folder served, and memory/ can lead out.
    (t.dir / "project/.git").mkdir(parents=True)
    (t.dir / "project/docs").mkdir()
    (t.dir / "linked/.git").mkdir(parents=True)
    (t.dir / "linked/memory").symlink_to(t.dir / "private")
    before = tree()
    refused = [answers(call(1, "vault_seed"), root=t.dir / d)[1] for d in ("project/docs", "linked")]
    same = tree() == before
    seeded = answers(call(1, "vault_seed", dir="docs"), root=t.dir / "project")[1]
    t.check("AGT-MCP-21", same and all(err and refusal in text for err, text in refused) and seeded[0] is False
            and (t.dir / "project/memory/MEMORY.md").exists())

    bad = [t.glance("mcp", *args, code=None) for args in (["--root", gone], ["--root", str(note)], ["--root"], ["--rot", vault], [vault])]
    t.check("AGT-MCP-22", all(r.code == 2 and not r.out and "glance mcp" in r.err for r in bad))

    links = "[a](../private/s.md) ![b](../private/s.md) [c](../private/none.md) ![[../private/none.png]] ![[../private/s.md]] [d](door/s.md) [e](door/none.md)"
    t.note("kept/links.md", "# Links\n\n%s [in](in.md) [gone](nothing.md)\n" % links)
    report = json.loads(answers(call(1, "vault_doctor", dir="."), root=kept)[1][1])
    t.check("AGT-MCP-23", [n["dangling"] for n in report["notes"] if n["note"] == "links.md"] == [["nothing.md"]], report)
    replies, _ = t.mcp({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}}, root=kept)
    said = replies[0]["result"]["instructions"]
    t.check("AGT-MCP-24", str(kept) in said)
    t.check("AGT-MCP-54", 0 < said.find("vault_context") < said.find("Open files only") and ".gitignore" in said and len(said) < 600, said)

    ping = '{"jsonrpc":"2.0","id":1,"method":"ping"}\n'
    unsaid, said = (t.run("glance", "mcp", *a, stdin=ping, code=None, cwd="/") for a in ([], ["--root", "/"]))
    t.check("AGT-MCP-25", unsaid.code == 2 and not unsaid.out and "--root DIR" in unsaid.err and said.code == 0 and '"result"' in said.out)

    # The filters of vault_context, as a client sends them.
    t.note("facts/dec/new.md", "---\nstatus: accepted\ndate: 2026-10-01\ntags: [api]\n---\n# Cache\n\ncache redis\n")
    t.note("facts/dec/old.md", "---\nstatus: superseded\ndate: 2026-08-01\ntags: [api]\n---\n# Cache\n\ncache redis\n")
    t.note("facts/other.md", "# Cache\n\ncache redis\n")
    facts = t.dir / "facts"

    def ask(**filters):
        """Ask vault_context about the cache; returns (isError, its answer)."""
        text, failed = t.overview(dir=str(facts), query="cache", **filters)
        return failed, json.loads(text) if failed else text

    same = [(dict(where=["tags=api", "status=accepted"]), ["--where", "tags=api", "--where", "status=accepted"]),
            (dict([("in", "dec")]), ["--in", "dec"]), (dict(since="2026-09-01"), ["--since", "2026-09-01"]),
            (dict([("in", "dec")], where=["statu=x"], budget=300), ["--in", "dec", "--where", "statu=x", "--budget", 300])]
    got = [(ask(**f), t.glance("--context", "cache", facts, *a).out) for f, a in same]
    t.check("AGT-MCP-50", all(tool == (False, cli) for tool, cli in got) and [cli.count("== ") for _, cli in got] == [1, 2, 2, 0], got)
    bad = [ask(**f) for f in (dict(where="status=accepted"), dict(where=["status"]), dict(where=[1]), dict(where={"status": "accepted"}),
                              dict(since=1767225600), dict(since="soon"), dict([("in", "nowhere")]), dict([("in", 3)]))]
    free = [ask(**f) for f in ({}, dict([("in", None)], where=None, since=None), dict(where=[]))]
    t.check("AGT-MCP-51", all(err and p["ok"] is False and p["error"] for err, p in bad)
            and all(not err and p.count("== ") == 3 for err, p in free) and free[0] == free[1] == free[2], bad)
    ways = ["../private", str(t.dir / "private"), "door", "../none", str(t.dir / "none"), "none"]
    got = [answers(call(1, "vault_context", **{"dir": ".", "query": "secret", "in": w}), root=kept)[1] for w in ways]
    t.check("AGT-MCP-52", all(err and "s.md" not in text for err, text in got)
            and [text for _, text in got[:2]] == [text for _, text in got[3:5]] and got[2][1].replace("door", "none") == got[5][1], got)

    # A new note: the same answer and the same file as on the command line, and never outside the folder.
    made = answers(call(1, "vault_create", file="new/one.md", text="# One\n\nx"), call(2, "vault_create", file="new/one.md", text="other"),
                   call(3, "vault_create", file="new/two.md"), root=kept)
    told = t.glance("--create", t.dir / "cli/one.md", "# One\n\nx", code=None)
    t.check("AGT-MCP-35", made[1][0] is False and dict(json.loads(made[1][1]), file="") == dict(told.json(), file="")
            and (kept / "new/one.md").read_bytes() == (t.dir / "cli/one.md").read_bytes() == b"# One\n\nx\n"
            and made[2][0] and "already exists" in made[2][1] and made[3][0] and "missing argument: text" in made[3][1])
    (kept / "nowhere").symlink_to(t.dir / "private/later")
    before = tree()
    ways = [str(t.dir / "private/n.md"), "../private/n.md", "door/n.md", "door/sub/n.md", "new.md", "link.md", "nowhere/n.md",
            "none/../../private/n.md", "none/../../n.md", "../kept-too/n.md", str(t.dir / "n.md")]
    got = answers(*[call(w, "vault_create", file=w, text="x") for w in ways], root=kept)
    t.check("AGT-MCP-36", len(got) == len(ways) and tree() == before
            and all(err and (refusal in text or "goes up" in text) for err, text in got.values()), got)

    # A frontmatter value keeps its type.
    typed = t.note("vault/typed.md", "# T\n")
    values = [["a", "b"], [], ["x, y", True, 2, "2"], 5, 1.50, False, "[a]"]
    lines = ["[a, b]", "[]", '["x, y", true, 2, "2"]', "5", "1.5", "false", '"[a]"']
    seen = []
    for value, line in zip(values, lines):
        payload, result = t.tool("vault_set_frontmatter", file=str(typed), key="k", value=value)
        seen.append(not result["isError"] and payload["value"] == value and typed.read() == "---\nk: %s\n---\n\n# T\n" % line)
    before = typed.read()
    got = answers(*[call(i, "vault_set_frontmatter", file=str(typed), key="k", value=v)
                    for i, v in enumerate(({"a": "b"}, [["a"]], [{"a": "b"}], [None], ["a\nevil: 1"], "a\nevil: 1"))])
    t.check("AGT-MCP-37", all(seen) and len(got) == 6 and all(err and "value must be" in text for err, text in got.values())
            and typed.read() == before, seen)

    # Two clients read the same section; the second to write is told, instead of undoing the first.
    shared = t.note("vault/shared.md", "# S\n\n## Plan\n\nold\n")
    rev = t.tool("vault_section", file=str(shared), heading="Plan")[0].get("rev")
    first, _ = t.tool("vault_edit", file=str(shared), heading="Plan", op="replace", text="first", if_rev=rev)
    after = shared.read()
    late = answers(call(1, "vault_edit", file=str(shared), heading="Plan", op="replace", text="second", if_rev=rev),
                   call(2, "vault_set_frontmatter", file=str(shared), key="k", value="v", if_rev=rev),
                   call(3, "vault_edit", file=str(shared), heading="Plan", op="replace", text="second", if_rev=5))
    kept_first = shared.read() == after
    second, _ = t.tool("vault_set_frontmatter", file=str(shared), key="k", value="v", if_rev=first.get("rev"))
    t.check("AGT-MCP-38", first["ok"] and "first" in after and all(late[i][0] and "read it again" in late[i][1] for i in (1, 2))
            and late[3][0] and kept_first and second["ok"] and second["rev"] == t.glance("--section", shared).json()["rev"])

    own = t.dir / "own.md"
    own.write_bytes(b"---\r\nk: v\r\n---\r\n# A\r\n[x](y.md) [[n|m]]\r\n\r\n| `a` |\r\n|---|\r\n\r\n\r\n## B\r\n\r\n**b**")
    whole = own.read_bytes()
    reads = {h: t.tool("vault_section", file=str(own), heading=h)[0] for h in ("A", "B")}
    wrote = [t.tool("vault_edit", file=str(own), heading=h, op="replace", text=r["text"])[0] for h, r in reads.items()]
    t.check("AGT-MCP-45", own.read_bytes() == whole and all(r == t.glance("--section", "%s#%s" % (own, h)).json() for h, r in reads.items())
            and [w["section"] for w in wrote] == [r["text"] for r in reads.values()] == [whole[whole.index(b"# A"):].decode(), "## B\r\n\r\n**b**"], (reads, wrote))

    # A list is as long as the command line makes it, by default and with a limit.
    for i in range(300):
        t.note("wide/some-folder/leaf-%03d.md" % i, "# L\n\n[[hub]] and [[leaf-%03d]] in a few more words\n" % (i // 2))
    hub = t.note("wide/hub.md", "".join("## Part %d of the hub\n\n[[leaf-%03d]] [[gone-%d]]\n\n" % (i, i % 300, i) for i in range(600)))
    wide = str(t.dir / "wide")
    pairs = {"vault_graph": (dict(dir=wide), ["--graph", wide]), "vault_doctor": (dict(dir=wide), ["--doctor", wide]),
             "vault_backlinks": (dict(dir=wide, note="hub", context=True), ["--backlinks", "hub", wide, "--context"]),
             "vault_neighbors": (dict(dir=wide, note="hub"), ["--neighbors", "hub", wide]),
             "vault_since": (dict(dir=wide, since=0), ["--since", 0, wide]),
             "vault_links": (dict(file=str(hub)), ["--links", hub]), "vault_outline": (dict(file=str(hub)), ["--outline", hub])}
    got = answers(*[call("%s %s" % (n, k), n, **a, **({} if k is None else {"limit": k})) for n, (a, _) in pairs.items() for k in (None, 0, 3)])
    same = {"%s %s" % (n, k): t.glance(*c, *([] if k is None else ["--limit", k]), code=None).out for n, (_, c) in pairs.items() for k in (None, 0, 3)}
    t.check("AGT-MCP-30", all(got[k] == (False, text) for k, text in same.items()) and all('"total":' in text for k, text in same.items() if k.endswith("3"))
            and all(len(text.encode()) <= 4 * 4000 for k, text in same.items() if k.endswith("None")), [k for k in same if got[k][1] != same[k]])
    got = answers(*[call("%s %s" % (n, k), n, limit=k, **a) for n, (a, _) in pairs.items() for k in (-1, 1.5, "3", None)])
    t.check("AGT-MCP-31", all(err is (not k.endswith("None")) and (not err or "limit must be a whole number, 0 or more" in text)
                              for k, (err, text) in got.items()) and all(got[n + " None"][1] == same[n + " None"] for n in pairs))

    # What a name means, and the refusal when it means several things, is the command line's answer.
    t.note("twins/a/status.md", "# S\n\n## Now\n\n### Open\n\none\n\n## Then\n\n### Open\n\ntwo\n")
    t.note("twins/b/status.md", "# S\n\n[[status]]\n")
    twins, one = str(t.dir / "twins"), str(t.dir / "twins/a/status.md")
    pairs = [(("vault_backlinks", dict(dir=twins, note=n)), ("--backlinks", n, twins)) for n in ("status", "b/status")]
    pairs += [(("vault_neighbors", dict(dir=twins, note=n)), ("--neighbors", n, twins)) for n in ("status", "b/status")]
    pairs += [(("vault_section", dict(file=one, heading=h)), ("--section", "%s#%s" % (one, h))) for h in ("Open", "Then > Open")]
    got = answers(*[call(i, tool, **a) for i, ((tool, a), _) in enumerate(pairs)])
    cli = [t.glance(*argv, code=None) for _, argv in pairs]
    before = open(one).read()
    edits = answers(*[call(h, "vault_edit", file=one, heading=h, op="replace", text="new") for h in ("Open", "Then > Open")])
    t.check("AGT-MCP-40", all(got[i] == (r.code == 1, r.out) for i, r in enumerate(cli)) and [r.code for r in cli] == [1, 0] * 3
            and edits["Open"][0] and not edits["Then > Open"][0] and open(one).read().rstrip() == before.replace("two", "new").rstrip(), got)
