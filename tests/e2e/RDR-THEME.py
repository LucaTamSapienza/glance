"""RDR-THEME: palettes, the live picker and the config file."""
from tui import Tui, scenario

NOTE = "# Heading long enough to show beside the picker: Z\n\nsome `code` text\n"
NAMES = ["auto-dark", "auto-light", "dracula", "nord"]


def look(ui):
    """What tells one palette from another: the colours of the bar and of the heading."""
    grid = ui.s.screen.grid
    return grid[-1][0][1:], next(c[1:] for c in grid[0] if c[0] == "Z")


def opened(t, **kw):
    with Tui(t, NOTE, **kw) as ui:
        return look(ui)


def config(ui):
    path = ui.home / ".config" / "glance" / "config"
    return path.read_text(encoding="utf-8") if path.exists() else None


@scenario
def run(t):
    names = t.glance("--list-themes").out.split()
    t.check("RDR-THEME-1", len(names) == 12 and all(n in names for n in NAMES))
    dark, light, nord = opened(t), opened(t, background="light"), opened(t, theme="nord")
    t.check("RDR-THEME-2", nord not in (dark, light))
    t.check("RDR-THEME-6", dark != light and dark == opened(t, theme="auto-dark") and light == opened(t, theme="auto-light"))
    mine = opened(t, config="theme = mine\n[theme:mine]\nbase = nord\nheading1 = #010203\nstatus_bg = #040506")
    t.check("RDR-THEME-4", opened(t, config="theme = nord") == nord and mine[0][1] == "#040506" and "#010203" in mine[1])
    t.check("RDR-THEME-5", opened(t, theme="no-such-theme") == dark)

    before = "# my settings\ntheme = auto-dark   \nkeyboard = legacy\n" + "# padding\n" * 1200 \
             + "\n[theme:mine]\nbase = nord\n"
    with Tui(t, NOTE, config=before) as ui:
        kept = config(ui)
        ui.keys("T").until(lambda u: "THEME" in u.bar)
        live = ui.keys("j" * names.index("nord")).until(lambda u: look(u)[1] == nord[1])
        reverted = ui.keys("<esc>").until(lambda u: look(u) == dark) and config(ui) == kept
        ui.keys("T", "j" * names.index("nord"), "<enter>")
        saved = ui.until(lambda u: "theme: nord (saved" in u.bar) and look(ui) == nord
        t.check("RDR-THEME-3", live and reverted and saved)
        t.check("RDR-THEME-8", config(ui) == kept.replace("theme = auto-dark   ", "theme = nord"))
    with Tui(t, NOTE, config="theme = nord") as ui:
        path = ui.home / ".config" / "glance" / "config"
        path.chmod(0)
        ui.keys("T", "j", "<enter>")
        said = ui.until(lambda u: "could not save" in u.bar)
        path.chmod(0o644)
        t.check("RDR-THEME-9", said and config(ui) == "theme = nord\n")
    with Tui(t, NOTE, config="[theme:mine]\nbase = nord") as ui:
        ui.keys("T", "j" * names.index("nord"), "<enter>").until(lambda u: "theme: nord (saved" in u.bar)
        written = config(ui)
    t.check("RDR-THEME-10", opened(t, config=written) == nord, written)
