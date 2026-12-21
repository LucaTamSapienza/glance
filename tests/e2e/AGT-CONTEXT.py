"""AGT-CONTEXT: budgeted retrieval with a token receipt."""

import math

FILLER = ("filler words about nothing " * 30 + "\n\n") * 2


def cost(text):
    """What a printed answer costs its reader, by the estimate the receipt documents."""
    return max(math.ceil(len(text.encode()) / 4), len(text.split()))


def run(t):
    for i in range(24):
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
    t.check("AGT-CONTEXT-2", rc["used_tokens"] <= d["budget_tokens"] == 4000
            and rc["raw_tokens"] > 10 * rc["used_tokens"] and rc["saved_pct"] >= 90)

    small = t.glance("--context", "filler words", v, "--budget", 400).json()
    everything = t.glance("--context", "filler words", v, "--budget", 0).json()
    kept = [(c["note"], c["anchor"]) for c in small["chunks"]]
    named = [(x["note"], x["anchor"]) for x in small["truncated"]]
    t.check("AGT-CONTEXT-3", kept and all(c["granularity"] == "abstract" for c in small["chunks"])
            and named and not set(kept) & set(named)
            and all({"note", "anchor", "tokens"} <= set(x) for x in small["truncated"])
            and small.get("truncated_more", 0) > 0
            and len(kept) + len(named) + small.get("truncated_more", 0) == len(everything["chunks"]))

    none = t.glance("--context", "zzzqqq", v, "--budget", 100)
    t.check("AGT-CONTEXT-4", none.code == 0 and none.json()["chunks"] == []
            and none.json()["truncated"] == [] and none.json().get("truncated_more") == 0
            and none.json().get("message") == "no results" and "message" not in d)

    sem = t.glance("--context", "kiwi bird", v, "--semantic", "--budget", 200).json()
    t.check("AGT-CONTEXT-5", sem["semantic"] is True and sem["chunks"][0]["note"] == "n3.md")

    t.check("AGT-CONTEXT-6", t.glance("--context", "kiwi", t.dir / "missing", code=None).code == 1)

    # Together the sections of `v` hold well over 4000 tokens of matches.
    default = t.glance("--context", "filler words", v).json()
    mcp, _ = t.tool("vault_context", dir=str(v), query="filler words")
    t.check("AGT-CONTEXT-7", all(d["budget_tokens"] == 4000 and 0 < d["receipt"]["used_tokens"] <= 4000
                                 and d["truncated"] for d in (default, mcp))
            and everything["receipt"]["used_tokens"] > 4000 and everything["truncated"] == [])

    # The receipt is checked against the bytes printed, at budgets small and large.
    bills = [(b, t.glance("--context", q, v, "--budget", b)) for q in ("filler words", "kiwi bird")
             for b in (0, 150, 400, 1000, 4000)]
    t.check("AGT-CONTEXT-8", all(r.json()["receipt"]["used_tokens"] == cost(r.out)
                                 and (b == 0 or cost(r.out) <= b) for b, r in bills))

    tight = t.glance("--context", "filler words", v, "--budget", 100).json()
    t.check("AGT-CONTEXT-9", tight["chunks"] == [] and "no result fits this budget" in tight.get("message", "")
            and len(tight["truncated"]) + tight.get("truncated_more", 0) == len(everything["chunks"]))
