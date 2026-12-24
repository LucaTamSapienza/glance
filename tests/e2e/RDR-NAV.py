"""RDR-NAV: following links through a vault and coming back."""
from tui import Tui, scenario

BAR = "#ffc85a"            # the selected entry of a panel
VAULT = {
    "index.md": "# Index\n\n[[deep]]\n\n[enc](my%20note.md)\n\n[same](sub/twin.md#part)\n\n[[sub/twin]]\n\n"
                "[[nowhere]]\n\n[web](https://example.com/a?b=c)\n\n[gone](sub/deep-old.md)\n\n[mine](twin.md#part)\n",
    "a/b/deep.md": "# Deep\n\n[[sub/twin]]\n",
    "my note.md": "# Mine\n",
    "sub/twin.md": "# Sub twin\n",
    "twin.md": "# Root twin\n",
    "README.md": "# Read me\n",
    "redmond/notes.md": "# Other\n",
}


def titled(ui, title):
    return ui.until(lambda u: u.lines[0].strip() == title)


def follow(ui, word):
    """Enter on the link whose text holds `word`."""
    return ui.keys("/%s<enter>" % word, "<enter>")


def back(ui, title):
    return titled(ui.keys("-"), title)


def links(t):
    with Tui(t, VAULT, "index.md") as ui:
        t.check("RDR-NAV-1", titled(follow(ui, "deep"), "Deep") and back(ui, "Index"))
        good = (titled(follow(ui, "enc"), "Mine") and back(ui, "Index")
                and titled(follow(ui, "same"), "Sub twin") and back(ui, "Index")
                and titled(follow(ui, "mine"), "Root twin") and back(ui, "Index")
                and titled(follow(ui, "sub/twin"), "Sub twin") and back(ui, "Index")
                and titled(follow(ui, "deep"), "Deep") and titled(follow(ui, "sub/twin"), "Sub twin"))
        t.check("RDR-NAV-9", good)
        back(ui, "Deep"), back(ui, "Index")
        dead = [follow(ui, w).until(lambda u: "dead link" in u.bar) and titled(ui, "Index") for w in ("nowhere", "gone")]
        t.check("RDR-NAV-3", all(dead))
        follow(ui, "web")
        t.check("RDR-NAV-7", ui.until(lambda u: "opening https://example.com" in u.bar)
                and ui.stub("opened") == "https://example.com/a?b=c\n")
        ui.keys("i", "unsaved ", "<esc>")
        follow(ui, "deep")
        t.check("RDR-NAV-8", ui.until(lambda u: "unsaved changes" in u.bar) and "unsaved" in ui.body)


def coming_back(t):
    notes = {"%s.md" % n: "\n\n".join("%s line %d" % (n, i) for i in range(40)) + "\n\n[[%s]]\n\n" % to
             + "\n\n".join("tail %d" % i for i in range(20)) + "\n" for n, to in (("one", "two"), ("two", "three"))}
    notes["three.md"] = "# Three\n"
    with Tui(t, notes, "one.md") as ui:
        places = []
        for word, title in (("two", "two line"), ("three", "Three")):
            ui.keys("/%s<enter>" % word, "<esc>").until(lambda u: u.line_number() == 81)
            places.append((ui.line_number(), ui.body))
            ui.keys("<enter>").until(lambda u: title in u.lines[0])
        good = True
        for key, (line, body) in (("-", places[1]), ("<c-o>", places[0])):
            ui.keys(key).until(lambda u: "←" in u.bar)
            ui.keys("k", "j")
            good = good and ui.until(lambda u: u.line_number() == line and u.body == body)
        ui.keys("-")
        t.check("RDR-NAV-2", good and ui.until(lambda u: "no file to go back to" in u.bar))
    chain = {"n%02d.md" % i: "[[n%02d]]\n" % (i + 1) for i in range(72)}
    with Tui(t, chain, "n00.md") as ui:
        for i in range(1, 71):
            ui.keys("<enter>").until(lambda u: "→ n%02d.md" % i in u.bar)
        (ui.s.notes / "n68.md").unlink()
        near = ui.keys("-").until(lambda u: "← n69.md" in u.bar)
        lost = ui.keys("-").until(lambda u: "can't open" in u.bar)
        t.check("RDR-NAV-10", near and lost and ui.keys("-").until(lambda u: "← n67.md" in u.bar))


def panels(t):
    vault = {"hub.md": "# Hub\n\n[[out]]\n", "out.md": "# Out\n", "sub/one.md": "[[hub]]\n"}
    with Tui(t, vault, "hub.md") as ui:
        listed = ui.keys("b").until(lambda u: u.lines[0].startswith(" Backlinks") and u.lines[1][:30].strip() == "one.md")
        opened = ui.keys("<enter>").until(lambda u: "→ one.md" in u.bar)
        none = ui.keys("b").until(lambda u: "no backlinks to one.md" in u.bar)
        t.check("RDR-NAV-4", listed and opened and none and back(ui, "Hub"))
        graph = ui.keys("<c-g>").until(lambda u: "1 in / 1 out" in u.bar)
        row = next((l for l in ui.lines if "one.md" in l and "out.md" in l), "")
        sides = 0 <= row.find("one.md") < row.find("hub.md") < row.find("out.md")
        moved = ui.keys("l", "<space>").until(lambda u: "1 in / 0 out" in u.bar)
        t.check("RDR-NAV-5", graph and sides and moved and any("hub.md" in l and "out.md" in l for l in ui.lines))
    with Tui(t, {"sub/a.md": "[[target]]\n", "other/target.md": "# Target\n"}, "sub/a.md") as ui:    # a relative path
        t.check("RDR-NAV-12", titled(ui.keys("<enter>"), "Target"))
    twins = {"a/x.md": "# Ax\n", "b/x.md": "# Bx\n", "a/near.md": "[x](x.md)\n", "b/near2.md": "[x](x.md)\n",
             "web.md": "[x](https://example.com/x.md)\n"}
    with Tui(t, twins, "b/x.md") as ui:
        ui.keys("b").until(lambda u: "Backlinks" in u.lines[0])
        t.check("RDR-NAV-13", [l[:30].strip() for l in ui.lines[1:4]] == ["near2.md", "", ""], ui.lines[:4])
    many = {"hub.md": "# Hub\n"}
    many.update({"note-with-a-long-name-%02d.md" % i: "[[hub]]\n" for i in range(40)})
    with Tui(t, many, "hub.md", size=(80, 12)) as ui:
        ui.keys("b", "j" * 30)
        chosen = ui.until(lambda u: len(u.spans(BAR)) == 1)
        name = ui.spans(BAR)[0][4].strip() if chosen else ""
        chosen = chosen and ui.keys("<enter>").until(lambda u: "→" in u.bar and name[:20] in u.bar)
        back(ui, "Hub")
        ui.keys("<c-g>", "j" * 30)
        t.check("RDR-NAV-11", chosen and ui.until(lambda u: len(u.spans(BAR)) == 1)
                and all("→" in l for l in ui.lines[1:5]))


def twins(t):
    vault = {"index.md": "[[status]]\n\n[moved](old/status.md)\n", "a/status.md": "# In a\n", "b/status.md": "# In b\n",
             "b/log.md": "[[status]]\n"}
    with Tui(t, vault, "b/log.md") as ui:
        beside = titled(ui.keys("<enter>"), "In b") and "nearest" not in ui.bar
        listed = ui.keys("b").until(lambda u: "Backlinks" in u.lines[0]) and [l[:30].strip() for l in ui.lines[1:3]] == ["log.md", ""]
        t.check("RDR-NAV-14", beside and listed, ui.lines[:4])
    with Tui(t, vault, "index.md") as ui:
        told = titled(ui.keys("<enter>"), "In a") and ui.until(lambda u: "the nearest of 2 notes with this name" in u.bar)
        back(ui, "status")
        t.check("RDR-NAV-15", told and follow(ui, "moved").until(lambda u: "dead link" in u.bar), ui.bar)
    with Tui(t, {"t.md": "| a |\n|---|\n| [[far\\|word]] |\n", "x/far.md": "# Far\n"}, "t.md") as ui:
        t.check("RDR-NAV-16", titled(follow(ui, "word"), "Far"), ui.bar)


def switcher(t):
    with Tui(t, VAULT, "index.md") as ui:
        ui.keys("<c-p>", "rdme")
        ranked = ui.until(lambda u: "rdme" in u.lines[0] and u.lines[1].strip().startswith("README.md"))
        opened = titled(ui.keys("<enter>"), "Read me")
        ui.keys("<c-p>", "idx").until(lambda u: "idx" in u.lines[0])
        ui.keys("<esc>")
        t.check("RDR-NAV-6", ranked and opened and titled(ui, "Read me"))


def ignored(t):
    notes = {".gitignore": "private/\n", "index.md": "# Index\n\n[[plan]]\n", "private/plan.md": "# Plan\n\n[[index]]\n"}
    with Tui(t, notes, "index.md") as ui:
        shown = ui.keys("b").until(lambda u: "Backlinks" in u.lines[0] and u.lines[1][:30].strip() == "plan.md")
        ui.keys("<esc>")
        listed = ui.keys("<c-p>", "plan").until(lambda u: u.lines[1].strip() == "plan.md  (private)")
        opened = titled(ui.keys("<enter>"), "Plan") and back(ui, "Index") and titled(follow(ui, "plan"), "Plan")
        t.check("RDR-NAV-17", shown and listed and opened, ui.lines[:4])


@scenario
def run(t):
    links(t)
    coming_back(t)
    panels(t)
    twins(t)
    switcher(t)
    ignored(t)
