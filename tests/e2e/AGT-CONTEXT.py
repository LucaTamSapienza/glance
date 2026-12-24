"""AGT-CONTEXT: budgeted retrieval with a token receipt."""

import math
import os
import re
import time

FILLER = ("filler words about nothing " * 30 + "\n\n") * 2


def cost(text):
    """What a printed answer costs its reader, by the estimate the receipt documents."""
    return max(math.ceil(len(text.encode()) / 4), len(text.split()))


def run(t):
    for i in range(24):
        extra = "## Kiwi\n\nthe kiwi bird lives in new zealand\n" if i == 3 else ""
        t.note("v/n%d.md" % i, "# Note %d\n\n## Plain\n\n%s%s" % (i, FILLER, extra))
    v = t.dir / "v"

    r = t.context("kiwi bird", v, "--budget", 4000)
    d = r.json()
    top = d["chunks"][0]
    t.check("AGT-CONTEXT-1", r.code == 0 and top["note"] == "n3.md" and top["anchor"] == "Kiwi"
            and top["granularity"] == "section" and "kiwi bird lives" in top["text"]
            and all(c["note"] == "n3.md" for c in d["chunks"]))

    rc = d["receipt"]
    t.check("AGT-CONTEXT-2", rc["used_tokens"] <= d["budget_tokens"] == 4000
            and rc["raw_tokens"] > 10 * rc["used_tokens"] and rc["saved_pct"] >= 90)

    small = t.context("filler words", v, "--budget", 400).json()
    everything = t.context("filler words", v, "--budget", 0).json()
    kept = [(c["note"], c["anchor"]) for c in small["chunks"]]
    named = [(x["note"], x["anchor"]) for x in small["truncated"]]
    best_first = sorted((c for c in everything["chunks"] if (c["note"], c["anchor"]) not in kept),
                        key=lambda c: -c["score"])
    t.check("AGT-CONTEXT-3", kept and [x["score"] for x in small["truncated"]]
            == [c["score"] for c in best_first[:len(named)]] and all(c["granularity"] == "extract" for c in small["chunks"])
            and named and not set(kept) & set(named)
            and all({"note", "anchor", "tokens"} <= set(x) for x in small["truncated"])
            and small.get("truncated_more", 0) > 0
            and len(set(kept)) + len(named) + small.get("truncated_more", 0) == len(everything["chunks"]))

    none = t.context("zzzqqq", v, "--budget", 100)
    t.check("AGT-CONTEXT-4", none.code == 0 and none.json()["chunks"] == []
            and none.json()["truncated"] == [] and none.json().get("truncated_more") == 0
            and none.json().get("message") == "no results" and "message" not in d)

    t.check("AGT-CONTEXT-6", t.context("kiwi", t.dir / "missing", code=None).code == 1)

    # Together the sections of `v` hold well over 4000 tokens of matches.
    default = t.context("filler words", v).json()
    view, mcp = t.glance("--context", "filler words", v).out, t.overview(dir=str(v), query="filler words")[0]
    whole, mcp_whole = t.glance("--context", "filler words", v, "--budget", 0).out, t.overview(dir=str(v), query="filler words", budget=0)[0]
    t.check("AGT-CONTEXT-7", default["budget_tokens"] == 4000 and 0 < default["receipt"]["used_tokens"] <= 4000 and default["truncated"]
            and view == mcp and 0 < cost(view) <= 1200 and "more sections" in view
            and everything["receipt"]["used_tokens"] > 4000 and everything["truncated"] == []
            and whole == mcp_whole and cost(whole) > 4000 and "more sections" not in whole)

    # The receipt is checked against the bytes printed, at budgets small and large.
    bills = [(b, t.context(q, v, "--budget", b)) for q in ("filler words", "kiwi bird")
             for b in (0, 150, 400, 1000, 4000)]
    # Here 67 tokens would be 10% saved, one digit longer, and so 68; 68 would be 9%.
    edge = t.dir / "edge"
    t.note("edge/n.md", "# Kiwi\n\nkiwi\n")
    for size in range(268, 300, 4):
        t.note("edge/other.md", "x" * size)
        bills.append((0, t.context("kiwi   ", edge, "--budget", 0)))
    # An answer without sections is the least glance can print; it still bills itself.
    bills.append((0, t.context("kiwi " + "z" * 400, edge, "--budget", 50)))
    t.check("AGT-CONTEXT-8", all(r.json()["receipt"]["used_tokens"] == cost(r.out)
                                 and (b == 0 or cost(r.out) <= b) for b, r in bills))

    # A section that fits is returned at every budget from the cost of its answer up.
    full = t.context("kiwi", edge, "--budget", 0)
    fits = [t.context("kiwi", edge, "--budget", b).json() for b in range(cost(full.out) + 1, 110, 6)]
    # Equal sections: a larger budget never returns fewer of them.
    for i in range(3):
        t.note("equal/n%d.md" % i, "# Kiwi\n\nkiwi\n")
    t.note("equal/other.md", "unrelated words " * 250)
    counts = [len(t.context("kiwi", t.dir / "equal", "--budget", b).json()["chunks"])
              for b in range(60, 130, 3)] + [len(t.context("kiwi", t.dir / "equal", "--budget", 99).json()["chunks"])]
    t.check("AGT-CONTEXT-10", fits and all(d["chunks"] and d["chunks"][0]["granularity"] == "section" for d in fits)
            and counts[:-1] == sorted(counts[:-1]) and counts[0] < counts[-2] == 3 and counts[-1] == 2)

    tight = t.context("filler words", v, "--budget", 60).json()
    t.check("AGT-CONTEXT-9", tight["chunks"] == [] and "no result fits this budget" in tight.get("message", "")
            and len(tight["truncated"]) + tight.get("truncated_more", 0) == len(everything["chunks"]))

    def found(folder, question, budget=4000):
        """The sections an answer brings, best first, as "note#anchor"."""
        return ["%s#%s" % (c["note"], c["anchor"]) for c in
                t.context(question, t.dir / folder, "--budget", budget).json()["chunks"]]

    for name, word in (("it", "La qualit\u00e0 delle gare"), ("nfd", "sanita\u0300"), ("el", "\u039b\u03cc\u03b3\u03bf\u03c2"),
                       ("ru", "\u041c\u043e\u0441\u043a\u0432\u0430"), ("zh", "\u6211\u4eec\u5317\u4eac\u89c1"), ("no", "altro")):
        t.note("words/%s.md" % name, "# T\n\n%s\n" % word)
    asked = {"qualita": "it", "QUALIT\u00c0": "it", "qualita\u0300": "it", "gara": "it", "sanit\u00e0": "nfd", "\u03bb\u03cc\u03b3\u03bf\u03c2": "el",
             "\u043c\u043e\u0441\u043a\u0432\u0430": "ru", "\u5317\u4eac": "zh"}
    got = {q: found("words", q) for q in asked}
    t.check("AGT-CONTEXT-11", all(got[q] == [n + ".md#T"] for q, n in asked.items()), got)

    t.note("filler/noise.md", "# Dove\n\ndove sono, dove, what is where\n")
    t.note("filler/keys.md", "# Chiavi\n\nnel cassetto\n")
    t.check("AGT-CONTEXT-12", found("filler", "dove sono le chiavi?") == found("filler", "what is chiavi") == ["keys.md#Chiavi"]
            and found("filler", "dove sono") == ["noise.md#Dove"])

    t.note("under/clienti/rossi.md", "# Scheda\n\n## Contratto\n\n### Prezzo\n\nmille euro\n")
    t.note("under/clienti/verdi.md", "# Scheda\n\n## Offerta\n\n### Prezzo\n\ndue euro\n")
    t.check("AGT-CONTEXT-13", found("under", "prezzo rossi")[0].startswith("clienti/rossi.md#")
            and found("under", "contratto euro", 0)[:3] != [] and "clienti/rossi.md#Prezzo" in found("under", "contratto", 0))

    t.note("best/answer.md", "# Zebra\n\nzebra quagga savana\n\n# Quagga\n\nzebra quagga savana quagga\n")
    for i in range(6):
        t.note("best/weak%d.md" % i, "# W%d\n\nsavana %s\n" % (i, "parole " * 40))
        t.note("best/tie%d.md" % i, "# A\n\nlince\n\n# B\n\nlince\n")
    ties = found("best", "lince", 0)
    ties_small = found("best", "lince", 330)
    t.check("AGT-CONTEXT-14", {n.split("#")[0] for n in found("best", "zebra quagga savana", 0)[:2]} == {"answer.md"}
            and len(ties) == 12 and len({n.split("#")[0] for n in ties_small}) == min(6, len(ties_small)) > 2, (ties, ties_small))

    pre = "---\nstatus: open\n---\n\nokapi [first](one.md)\n\n"
    own = "# Okapi\r\n\r\nsee [the plan](archive/zanzibar.md), [[note|label]] and **bold**\r\n\r\n| a | b |\r\n|---|---|\r\n| `1` | 2 |\r\n\r\n"
    tail = "```\r\n# okapi\r\n```\r\n" + "okapi parole \r\n" * 60
    (t.dir / "own").mkdir()
    (t.dir / "own/n.md").write_bytes((pre + own + tail).encode())
    got = {c["anchor"]: c for c in t.context("okapi", t.dir / "own", "--budget", 0).json()["chunks"]}
    t.check("AGT-CONTEXT-20", {a: c["text"] for a, c in got.items()} == {"": pre, "Okapi": own + tail}
            and all(c["tokens"] == cost(c["text"]) for c in got.values()), got)
    t.check("AGT-CONTEXT-22", t.context("zanzibar", t.dir / "own").json().get("message") == "no results"
            and found("own", "plan label") == ["n.md#Okapi"])
    extracts(t)
    ranking(t)
    reached(t)
    overview(t)
    filters(t)


def extracts(t):
    """The lines that answer, when their whole section costs too much."""
    def ask(folder, question, budget):
        """The chunks of an answer, and whether each extract is the note's own lines."""
        chunks = t.context(question, t.dir / folder, "--budget", budget).json()["chunks"]
        short = [c for c in chunks if c["granularity"] == "extract"]
        exact = all(c["text"] in "\n".join((t.dir / folder / c["note"]).read_text().split("\n")[c["start_line"] - 1:c["end_line"]])
                    and c["text"].count("\n") == c["end_line"] - c["start_line"] and c["tokens"] == cost(c["text"]) for c in short)
        return chunks, short, exact

    prose = "\n\n".join("paragrafo %d con altre parole di contorno" % i for i in range(300))
    long = "## Lungo\n\n%s\n\nil quokka dorme\nnella tana %s\n\n%s\n" % (prose, "a nord " * 12, prose)
    t.note("mid/n.md", "---\na: b\n---\n# T\n\n" + long)
    chunks, short, exact = ask("mid", "dove dorme il quokka", 400)
    t.check("AGT-CONTEXT-43", len(chunks) == len(short) == 1 and exact and short[0]["text"].startswith("il quokka dorme\nnella tana")
            and short[0]["anchor"] == "Lungo" and short[0]["end_line"] == short[0]["start_line"] + 1
            and short[0]["section_tokens"] == cost(long) and "under" not in short[0] and "cut" not in short[0], chunks)

    rows = "".join("| pianta%d | %d euro al vaso |\n" % (i, i) for i in range(200))
    t.note("table/n.md", "# Listino\n\n| Nome | Prezzo |\n|---|---|\n" + rows + "| baobab | 90 euro |\n")
    t.note("list/n.md", "# Regole\n\n%s\n\nNon si paga per:\n\n- visite\n- corsi\n  - di vela\n  - di canoa\n" % prose)
    row, item, first = ask("table", "baobab", 400), ask("list", "canoa", 400), ask("list", "visite", 400)
    t.check("AGT-CONTEXT-44", [[(c["text"], c.get("under")) for c in x[1]] for x in (row, item, first)]
            == [[("| baobab | 90 euro |", "| Nome | Prezzo |")], [("  - di canoa", "- corsi")], [("- visite", "Non si paga per:")]]
            and row[2] and item[2] and first[2], (row[0], item[0], first[0]))

    t.note("wall/n.md", "# Muro\n\n%s narvalo %s\n" % ("\u00e8 una parola " * 900, "\u00e8 una parola " * 900))
    chunks, short, exact = ask("wall", "narvalo", 900)
    steps = " ".join("passo%d" % i for i in range(100, 900))              # a word of it stands at every place of a piece
    t.note("steps/n.md", "# Passi\n\n%s\n" % steps)
    late = [w for w in ("passo%d" % i for i in range(400, 450))
            if steps[steps.index(w) - 300:steps.index(w) + 300] not in ask("steps", w, 900)[1][0]["text"]]
    t.check("AGT-CONTEXT-45", len(short) == 1 and exact and short[0].get("cut") is True and "narvalo" in short[0]["text"]
            and len(short[0]["text"].encode()) <= 1600 and not late, (chunks, late))

    for i in range(6):
        t.note("many/n%d.md" % i, "# N%d\n\n%s\n\nil lemure numero %d mangia frutta e foglie\n" % (i, "\n\n".join(["altre parole"] * 150), i))
        t.note("few/n%d.md" % i, "# N%d\n\n%s\n\nil lemure numero %d mangia frutta e foglie\n" % (i, "altre parole", i))
    chunks, short, exact = ask("many", "lemure", 1800)
    t.check("AGT-CONTEXT-46", exact and len({c["note"] for c in chunks}) == len(chunks) == 6
            and {c["granularity"] for c in chunks} == {"section", "extract"} and not ask("few", "lemure", 4000)[1]
            and len(ask("few", "lemure", 4000)[0]) == 6 and not ask("many", "lemure", 0)[1], chunks)

    t.note("nest/n.md", "# Uno\n\n%s\n\n## Due\n\n%s\n\n### Tre\n\nil dugongo nuota piano\n\n%s\n" % (prose, prose, prose))
    chunks, short, exact = ask("nest", "dugongo", 1500)
    t.note("inner/n.md", "# Uno\n\n%s\n\n## Due\n\nun dugongo\n" % ("il dugongo nuota piano nella baia " * 9))
    views = [t.glance("--context", "dugongo", t.dir / "inner", "--budget", b).out for b in (0, 1200)]
    t.check("AGT-CONTEXT-47", exact and [(c["anchor"], c["text"]) for c in chunks] == [("Tre", "il dugongo nuota piano")]
            and all(v.count("un dugongo") == 1 and "more sections" not in v for v in views), (chunks, views))
    t.note("short/n.md", "# Uno\n\n%s\n\n## Due\n\n%s\n" % (prose, "il tapiro mangia le foglie della riva " * 12))
    chunks = ask("short", "tapiro", 600)[0]
    t.check("AGT-CONTEXT-48", [(c["anchor"], c["granularity"]) for c in chunks] == [("Due", "section")], chunks)


def ranking(t):
    """What puts one passage before another."""
    def first(folder, question):
        """The first words of the best passage."""
        return t.glance("--context", question, t.dir / folder).out.split("\n")[1][:24]

    prose = "\n\n".join("paragrafo %d con altre parole di contorno" % i for i in range(150))
    t.note("own/long.md", "# Coste\n\n%s\n\nIl faro di Punta Secca chiude a novembre.\n\n%s\n" % (prose, prose))
    t.note("own/short.md", "# Fari\n\nUn faro, un altro faro.\n")
    t.check("AGT-CONTEXT-58", first("own", "quando chiude il faro di punta secca") == "Il faro di Punta Secca c", first("own", "quando chiude il faro di punta secca"))

    words = " ".join("parola%d" % i for i in range(60))
    t.note("cover/all.md", "# Molo\n\nIl custode %s tiene la chiave %s della gru.\n" % (words, words))
    for name in ("gru", "vele", "nodi", "cime"):
        t.note("cover/%s.md" % name, "# {0}\n\n{0}, {0}, {0}.\n".format(name))
    t.check("AGT-CONTEXT-59", first("cover", "custode chiave gru") == "Il custode parola0 parol", first("cover", "custode chiave gru"))

    for name, sport in (("a", "piscina"), ("z", "palestra")):
        t.note("whole/%s.md" % name, "# Nota\n\n## Costi\n\nsi pagano 40 euro al mese\n\n## Orari\n\nla %s apre alle otto\n" % sport)
    worth = {c["note"]: c["score"] for c in t.context("quanto si paga al mese la palestra", t.dir / "whole", "--budget", 0).json()["chunks"] if c["anchor"] == "Costi"}
    t.check("AGT-CONTEXT-60", worth.get("z.md", 0) > worth.get("a.md", 0) > 0, worth)


def reached(t):
    """Whatever a line of a note holds, a question finds it, and the answer shows where it stands."""
    odd = {
        "bare": "# Da fare\n\n## Chiamare il cantiere bare1\n\n## Comprare le cime bare2\n",
        "front": "---\ntags: [front1]\n---\n# T\n\ntesto\n",
        "item": "# T\n\n- #297, primo item1\n  resto item2\n- due\n\nDopo la lista item3.\n",
        "top": "- #12 aperto top1\n\nTesto sotto top2.\n\n> # Citato top3\n> dentro top4\n\nultimo top5\n",
        "lazy": "- uno\n> # Citato lazy1\nsubito dopo lazy2\n",
        "untitled": "## A\n\nuno\n\n##\n\nsenza titolo untitled1\n\n## B\n\ndue\n",
        "mark": "\ufeffprima riga mark1\n\n# T\n\ntesto\n",
        "html": "# T\n\n<!--\n# nascosto html1\n-->\n\n####### sette html2\n",
        "code": "# T\n\n```sh\n# commento code1\n```\n",
        "line": "Titolo line1\nsu due righe line2\n===\n\ntesto line3\n",
        "over": "# T\n\n## Gruppo over1\n\n### Primo\n\nuno\n",
    }
    for name, text in odd.items():
        t.note("odd/%s.md" % name, text)
    lost = [w for name, text in odd.items() for w in re.findall(name + r"\d", text)
            if not re.match(r"== %s\.md:\d" % name, out := t.glance("--context", w, t.dir / "odd").out) or w not in out]
    t.check("AGT-CONTEXT-61", not lost, lost)

    t.note("log/log.md", "# Registro\n\n## 2026-12-10 Riunione\n\n### Decisioni\n\nsi compra il telo azzurro\n\n## 2026-12-17 Riunione\n\n### Decisioni\n\n"
           "si rimanda la barca\n")
    t.note("log/days.md", "# Lunedi\n\n## Meteo\n\nvento forte\n\n# Martedi\n\n## Meteo\n\nsole pieno\n")
    t.note("log/wall.md", "%s\n===\n\nil polpo\n" % ("\u00e8 una riga " * 100))
    heads = lambda q: re.match(r"== (\S+?):[\d-]+ > (.*?)( \[|\n)", t.glance("--context", q, t.dir / "log").out).group(1, 2)
    note, path = heads("telo azzurro")
    opened = t.glance("--section", "%s#%s" % (t.dir / "log" / note, path)).json()["text"]
    t.check("AGT-CONTEXT-62", path == "2026-12-10 Riunione > Decisioni" and "azzurro" in opened and heads("sole pieno")[1] == "Martedi > Meteo"
            and 100 < len(heads("polpo")[1]) < 250, (path, heads("sole pieno"), heads("polpo")))


def overview(t):
    """The plain-text answer: the best passages in full, the next ones in a line each."""
    prose = "\n\n".join("paragrafo %d con altre parole di contorno" % i for i in range(200))
    t.note("view/best.md", "---\ndate: 2026-10-01\n---\n# Lontra\n\nla lontra del fiume dorme\ndi giorno\n")
    for i in range(30):
        t.note("view/n%02d.md" % i, "# Nota %d\n\n%s\n\nqui la lontra numero %d %s\n\n%s\n" % (i, prose, i, "nuota e pesca " * 30, prose))
    v = t.dir / "view"
    out = t.glance("--context", "dove dorme la lontra del fiume", v).out
    first = "== best.md:4-7 > Lontra 2026-10-01\nla lontra del fiume dorme\ndi giorno\n\n"
    lines = out.split("Also, in one line each:\n")[1].split("\n\n")[0].split("\n")
    t.check("AGT-CONTEXT-49", out.startswith(first), out[:300])
    placed = [re.match(r"(n\d\d\.md):(\d+) > Nota \d+: (.*)$", x) for x in lines]
    t.check("AGT-CONTEXT-54", len(lines) == 10 and all(placed) and all(len(m[3].encode()) <= 150 and "lontra numero" in m[3]
            and m[3] in (v / m[1]).read_text().split("\n")[int(m[2]) - 1] for m in placed), lines)
    more, used, raw = map(int, re.search(r"\n(\d+) more sections match less well\. .*\((\d+) of (\d+) tokens\)\n$", out).groups())
    t.check("AGT-CONTEXT-55", out.count("\n== ") + 1 + 10 + more == 31 and used == cost(out) and raw > 20 * used, out[-200:])
    sizes = [(b, t.glance("--context", "lontra", v, "--budget", b).out) for b in (0, 1, 60, 200, 400, 900, 1200, 3000, 6000)]
    t.check("AGT-CONTEXT-56", all(cost(o) <= b for b, o in sizes if b >= 60) and "raise it" in sizes[1][1] and "{" not in sizes[1][1]
            and [len(re.findall("^== ", o, re.M)) for _, o in sizes[4:]] == sorted(len(re.findall("^== ", o, re.M)) for _, o in sizes[4:])
            and len(re.findall("^== ", sizes[0][1], re.M)) == 31, [(b, cost(o)) for b, o in sizes])
    t.note("gone/old.md", "---\nstatus: superseded\nsuperseded_by: new.md\n---\n# Vecchio\n\nil gufo \x1b[31mrosso\x07 vola\n")
    gone, none = (t.glance("--context", q, t.dir / "gone").out for q in ("gufo", "zzzqqq"))
    t.check("AGT-CONTEXT-57", "> Vecchio (replaced by new.md)" in gone and "gufo  [31mrosso  vola" in gone and none.startswith("no results. ")
            and cost(none) < 40, (gone, none))


def filters(t):
    """Questions about some notes only, and what a note says of itself."""
    v = t.dir / "facts"
    body = "# Cache\n\nuse redis for the cache\n"

    def note(name, front, text=body):
        t.note("facts/" + name, ("---\n%s\n---\n" % front if front else "") + text)

    def ask(*args, question="cache", code=0):
        return t.context(question, v, *args, code=code).json()

    def names(answer):
        return sorted(c["note"] for c in answer["chunks"])

    note("dec/new.md", 'status: accepted   # agreed\ndate: 2026-10-01\nupdated: "2026-12-02T10:00"\ntags: [api, "two words", x]')
    note("dec/old.md", 'status: Superseded by new\nsuperseded-by: "[[new]]"\ndate: 2026-08-01\ntags:\n  - web\n  - api # both')
    note("dec/crlf.md", "Status: accepted\r\ntags:\r\n- crlf\r\n- web\r", "# Other\n\ncache\n")
    note("caffe\u0300/deep/it.md", "stato: Superata\ncliente: '[[Verdi|V]]'\nnested:\n  status: accepted")
    note("decoy/plain.md", "", "# Cache\n\nstatus: accepted\n")
    old_time = time.mktime((2026, 3, 1, 12, 0, 0, 0, 0, -1))
    for n in ("dec/crlf.md", "caffe\u0300/deep/it.md", "decoy/plain.md"):
        os.utime(v / n, (old_time, old_time))
    it = "caffe\u0300/deep/it.md"

    t.check("AGT-CONTEXT-30", names(ask("--in", "dec")) == ["dec/crlf.md", "dec/new.md", "dec/old.md"]
            == names(ask("--in", "./DEC/")) and names(ask("--in", "caff\u00e8")) == names(ask("--in", "caffe\u0300/deep")) == [it]
            and len(names(ask("--in", "."))) == 5)
    bad = [ask("--in", f, code=1) for f in ("de", "nowhere", "dec/new.md", "../facts", "dec/../dec", str(v / "dec"), "")]
    t.check("AGT-CONTEXT-31", all(b["ok"] is False and b["error"] and "chunks" not in b for b in bad), bad)

    where = {"status=accepted": ["dec/crlf.md", "dec/new.md"], "STATUS = Accepted": ["dec/crlf.md", "dec/new.md"],
             "tags=api": ["dec/new.md", "dec/old.md"], "tags=web": ["dec/crlf.md", "dec/old.md"], "tags=two words": ["dec/new.md"],
             "tags=crlf": ["dec/crlf.md"], "cliente=verdi": [it], "superseded_by=new": ["dec/old.md"], "date=2026-10-01": ["dec/new.md"],
             "status=accept": [], "tags=two": []}
    got = {w: names(ask("--where", w)) for w in where}
    t.check("AGT-CONTEXT-32", got == where, got)
    t.check("AGT-CONTEXT-33", names(ask("--where", "tags=api", "--where", "status=accepted")) == ["dec/new.md"]
            and names(ask("--where", "tags=api", "--where", "tags=web")) == ["dec/old.md"]
            and names(ask("--where", "tags=web", "--in", "dec", "--since", "2026-07-01")) == ["dec/old.md"])

    t.check("AGT-CONTEXT-34", names(ask("--since", "2026-12-02")) == ["dec/new.md"] and names(ask("--since", "2026-12-03")) == []
            and names(ask("--since", "2026-08-01")) == ["dec/new.md", "dec/old.md"]
            and len(names(ask("--since", "2026-03-01"))) == 5 and len(names(ask("--since", "2026-03-02"))) == 2)

    bad = [ask(o, w, code=1) for o, w in (("--where", "status"), ("--where", "=x"), ("--where", "status="), ("--where", "status!=x"),
           ("--where", "date>=2026-01-01"), ("--where", "status==x"), ("--since", "yesterday"), ("--since", "2026-02-30"),
           ("--since", "01/11/2026"), ("--since", "1767225600"), ("--since", ""))]
    unfinished = [t.glance("--context", "cache", v, *a, code=None).code
                  for a in (["--in"], ["--where"], ["--since"], ["--in", "dec", "--in", "decoy"])]
    t.check("AGT-CONTEXT-35", all(b["ok"] is False and b["error"] and "chunks" not in b for b in bad) and unfinished == [2] * 4, bad)

    nobody, typo, no_match = ask("--where", "status=draft"), ask("--where", "statu=accepted"), ask("--in", "dec", question="zzz")
    t.check("AGT-CONTEXT-36", all(a["chunks"] == [] and a["filtered_notes"] == 0 and "no note passes the filters" in a["message"]
                                  for a in (nobody, typo)) and "statu" in typo["message"] and "status" not in nobody["message"]
            and no_match["message"] == "no results" and no_match["filtered_notes"] == 3)

    everything = {c["note"]: c for c in ask()["chunks"]}
    facts = {n: {k: c[k] for k in ("status", "superseded_by", "date", "updated") if k in c} for n, c in everything.items()}
    t.check("AGT-CONTEXT-37", facts == {"dec/new.md": {"status": "accepted", "date": "2026-10-01", "updated": "2026-12-02"},
                                        "dec/old.md": {"status": "Superseded by new", "superseded_by": "[[new]]", "date": "2026-08-01"},
                                        "dec/crlf.md": {"status": "accepted"}, it: {"status": "Superata"}, "decoy/plain.md": {}}, facts)

    note("long/n.md", "status: " + "\u00e8" * 5000)
    bills = [(b, t.context("cache", v, "--budget", b, *f)) for b in (0, 100, 200, 400, 4000)
             for f in ([], ["--in", "dec"], ["--where", "status=draft"])]
    part = sum(cost((v / "dec" / n).read_bytes().decode()) for n in ("new.md", "old.md", "crlf.md"))
    t.check("AGT-CONTEXT-38", all(r.json()["receipt"]["used_tokens"] == cost(r.out) and (b == 0 or cost(r.out) <= b) for b, r in bills)
            and ask("--in", "dec")["receipt"]["raw_tokens"] == part < ask()["receipt"]["raw_tokens"]
            and len(ask("--in", "long")["chunks"][0]["status"]) < 100)

    def scores(word):
        """The scores of a.md and b.md in the folder `word`, whose text is the same."""
        c = {c["note"].split("/")[1]: c["score"] for c in ask("--in", word)["chunks"]}
        return c["a.md"], c["b.md"]

    marks = {"en": "status: superseded", "arch": "status: Archived (2026)", "dep": "status: deprecated", "it1": "stato: superata",
             "it2": "status: archiviato", "it3": "status: Sostituita da b", "by": "status: accepted\nsuperseded_by: '[[b]]'"}
    kept = {"none": "superseded_by: none", "null": "superseded_by:", "empty": "superseded_by: []", "other": "status: not superseded",
            "deep": "history:\n  status: superseded"}
    for folder, front in {**marks, **kept}.items():
        note(folder + "/a.md", front)
        note(folder + "/b.md", "kind: x")
    got = {f: scores(f) for f in {**marks, **kept}}
    t.check("AGT-CONTEXT-39", all(0 < got[f][0] < got[f][1] for f in marks) and all(got[f][0] == got[f][1] > 0 for f in kept), got)

    note("asked/old.md", "status: superseded", "# Cache\n\nmemcached on the old server\n")
    note("asked/new.md", "status: accepted", "# Cache\n\nredis\n")
    asked = ask("--in", "asked", question="memcached server cache")
    t.check("AGT-CONTEXT-40", asked["chunks"][0]["note"] == "asked/old.md" and len(asked["chunks"]) == 2)
    for i in range(3):
        note("cut/n%d.md" % i, "status: %s" % ("superseded" if i else "accepted"), "# Cache\n\n%s\n" % ("cache words " * 200))
    cut = ask("--in", "cut", "--budget", 250)["truncated"]
    t.check("AGT-CONTEXT-41", {x["note"]: x.get("status") for x in cut if x["note"] != "cut/n0.md"}
            and all(x.get("status") == ("superseded" if x["note"] != "cut/n0.md" else None) for x in cut), cut)

    note("odd/a.md", "status: 'it''s \"on\"'\ntags: [\"a, b\", 'c]d', [[e, f]], g")
    note("odd/b.md", 'status: "un\\"closed\ntags: [')
    note("odd/c.md", "status: |\n  accepted\ntags: {a: b}")
    t.check("AGT-CONTEXT-42", all(names(ask("--in", "odd", "--where", w)) == n for w, n in {
        "status=it's \"on\"": ["odd/a.md"], "tags=a, b": ["odd/a.md"], "tags=c]d": ["odd/a.md"], "tags=e, f": ["odd/a.md"],
        "tags=g": ["odd/a.md"], "tags=a": [], 'status=un"closed': ["odd/b.md"], "status=|": []}.items()))
