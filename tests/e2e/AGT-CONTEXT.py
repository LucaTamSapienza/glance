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
    best_first = sorted((c for c in everything["chunks"] if (c["note"], c["anchor"]) not in kept),
                        key=lambda c: -c["score"])
    t.check("AGT-CONTEXT-3", kept and [x["score"] for x in small["truncated"]]
            == [c["score"] for c in best_first[:len(named)]] and all(c["granularity"] == "abstract" for c in small["chunks"])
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
    mcp_uncapped, _ = t.tool("vault_context", dir=str(v), query="filler words", budget=0)
    t.check("AGT-CONTEXT-7", all(d["budget_tokens"] == 4000 and 0 < d["receipt"]["used_tokens"] <= 4000
                                 and d["truncated"] for d in (default, mcp))
            and everything["receipt"]["used_tokens"] > 4000 and everything["truncated"] == []
            and mcp_uncapped == everything)

    # The receipt is checked against the bytes printed, at budgets small and large.
    bills = [(b, t.glance("--context", q, v, "--budget", b)) for q in ("filler words", "kiwi bird")
             for b in (0, 150, 400, 1000, 4000)]
    # Here 67 tokens would be 10% saved, one digit longer, and so 68; 68 would be 9%.
    edge = t.dir / "edge"
    t.note("edge/n.md", "# Kiwi\n\nkiwi\n")
    for size in range(268, 300, 4):
        t.note("edge/other.md", "x" * size)
        bills.append((0, t.glance("--context", "kiwi   ", edge, "--budget", 0)))
    # An answer without sections is the least glance can print; it still bills itself.
    bills.append((0, t.glance("--context", "kiwi " + "z" * 400, edge, "--budget", 50)))
    t.check("AGT-CONTEXT-8", all(r.json()["receipt"]["used_tokens"] == cost(r.out)
                                 and (b == 0 or cost(r.out) <= b) for b, r in bills))

    # A section that fits is returned at every budget from the cost of its answer up.
    full = t.glance("--context", "kiwi", edge, "--budget", 0)
    fits = [t.glance("--context", "kiwi", edge, "--budget", b).json() for b in range(cost(full.out) + 1, 110, 6)]
    # Equal sections: a larger budget never returns fewer of them.
    for i in range(3):
        t.note("equal/n%d.md" % i, "# Kiwi\n\nkiwi\n")
    t.note("equal/other.md", "unrelated words " * 250)
    counts = [len(t.glance("--context", "kiwi", t.dir / "equal", "--budget", b).json()["chunks"])
              for b in range(60, 130, 3)] + [len(t.glance("--context", "kiwi", t.dir / "equal", "--budget", 99).json()["chunks"])]
    t.check("AGT-CONTEXT-10", fits and all(d["chunks"] and d["chunks"][0]["granularity"] == "section" for d in fits)
            and counts[:-1] == sorted(counts[:-1]) and counts[0] < counts[-2] == 3 and counts[-1] == 2)

    tight = t.glance("--context", "filler words", v, "--budget", 60).json()
    t.check("AGT-CONTEXT-9", tight["chunks"] == [] and "no result fits this budget" in tight.get("message", "")
            and len(tight["truncated"]) + tight.get("truncated_more", 0) == len(everything["chunks"]))
