"""AGT-CONTEXT: budgeted retrieval with a token receipt."""

FILLER = ("filler words about nothing " * 30 + "\n\n") * 2


def run(t):
    for i in range(12):
        extra = "## Kiwi\n\nthe kiwi bird lives in new zealand\n" if i == 3 else ""
        t.note("v/n%d.md" % i, "# Note %d\n\n## Plain\n\n%s%s" % (i, FILLER, extra))
    v = t.dir / "v"

    r = t.glance("--context", "kiwi bird", v, "--budget", 4000)
    d = r.json()
    top = d["chunks"][0]
    t.check("AGT-CONTEXT-1", r.code == 0 and top["note"] == "n3.md" and top["anchor"] == "Kiwi"
            and top["granularity"] == "section" and "kiwi bird lives" in top["text"]
            and all(c["note"] == "n3.md" for c in d["chunks"]))

    rc = d["receipt"]
    t.check("AGT-CONTEXT-2", rc["used_tokens"] == sum(c["tokens"] for c in d["chunks"])
            and rc["used_tokens"] <= d["budget_tokens"] == 4000
            and rc["raw_tokens"] > 10 * rc["used_tokens"] and rc["saved_pct"] >= 90)

    small = t.glance("--context", "filler words", v, "--budget", 120).json()
    t.check("AGT-CONTEXT-3", small["receipt"]["used_tokens"] <= 120
            and len(small["chunks"]) == 12 and all(c["granularity"] == "abstract" for c in small["chunks"])
            and sorted((x["note"], x["anchor"]) for x in small["truncated"])
            == sorted(("n%d.md" % i, "Plain") for i in range(12))
            and all({"note", "anchor", "tokens"} <= set(x) for x in small["truncated"]))

    none = t.glance("--context", "zzzqqq", v, "--budget", 100)
    t.check("AGT-CONTEXT-4", none.code == 0 and none.json()["chunks"] == [] and none.json()["truncated"] == [])

    sem = t.glance("--context", "kiwi bird", v, "--semantic", "--budget", 200).json()
    t.check("AGT-CONTEXT-5", sem["semantic"] is True and sem["chunks"][0]["note"] == "n3.md")

    t.check("AGT-CONTEXT-6", t.glance("--context", "kiwi", t.dir / "missing", code=None).code == 1)

    # Together the sections of `v` hold well over 4000 tokens of matches.
    default = t.glance("--context", "filler words", v).json()
    mcp, _ = t.tool("vault_context", dir=str(v), query="filler words")
    uncapped = t.glance("--context", "filler words", v, "--budget", 0).json()
    mcp_uncapped, _ = t.tool("vault_context", dir=str(v), query="filler words", budget=0)
    t.check("AGT-CONTEXT-7", all(d["budget_tokens"] == 4000 and 0 < d["receipt"]["used_tokens"] <= 4000
                                 and d["truncated"] for d in (default, mcp))
            and uncapped["receipt"]["used_tokens"] > 4000 and uncapped["truncated"] == []
            and mcp_uncapped == uncapped)
