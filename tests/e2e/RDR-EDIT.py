"""RDR-EDIT: typing in Insert and Split, saving, and what ends up in the file."""
import random

from tui import Tui, scenario


def pasted_whole(t, mode):
    """A paste several times larger than the terminal library's event queue arrives whole."""
    rnd = random.Random(7)
    text = "".join(rnd.choice("abcdefghij klmnop\n") for _ in range(40000))
    with Tui(t, "end\n") as ui:
        ui.keys(mode).until(lambda u: "Esc reader" in u.bar)
        ui.paste(text).keys("<c-s>")
        return ui.saved(text + "end\n")


@scenario
def run(t):
    t.check("RDR-EDIT-9", pasted_whole(t, "i") and pasted_whole(t, "e"))
