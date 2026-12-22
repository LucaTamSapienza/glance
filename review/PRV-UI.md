---
feature: PRV-UI
intent: owner
---
# PRV-UI review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I type `glance note.md --ui`, get my prompt back immediately, and a window shows the note, properly rendered, in my system's light or dark look. I also open a note from Finder by choosing Glance, because that is how it gets used away from the terminal. I look first at whether it is the same document I see in the Reader. I reject it at once if the window is blank, if opening one file disturbs another, if a script inside a note runs, or if my file changes. It shows one note and that is enough. I don't care about a sidebar, a graph, or search across the vault in it: that would be rebuilding Obsidian.

Basis: memory/decisions.md 2026-09-16, 2026-10-26, 2026-11-05, 2026-12-17; commit `1abb10b` (opening from Finder); STRATEGY.md on the native window.

## Checks

The window needs a graphical session: `make test-ui` for [ui], by hand for [manual]. The plain checks need none and run in `make test`. [gap] marks behaviour the judgment asks for and glance does not have yet.

- PRV-UI-1 [ui]  A note renders in the native WebKit view with its headings, lists, tables and highlighted code.
- PRV-UI-2 [ui]  A local image beside the note loads.
- PRV-UI-3 [ui]  A file name with Unicode characters opens.
- PRV-UI-4 [ui]  With `auto` the document follows the system appearance; with `--theme NAME` it uses that palette whatever the system says.
- PRV-UI-5 [ui]  Opening a note does not change its source file. ("my file changes")
- PRV-UI-6 [manual]  `glance FILE --ui` returns the shell prompt immediately and the window appears, from an installed `make install` layout. ("get my prompt back immediately")
- PRV-UI-7 [manual]  Web links open in the system browser and scripts in a note do not run. ("a script inside a note runs")
- PRV-UI-8 [manual]  Opening a second note from Finder gives it its own window and leaves the first alone. ("opening one file disturbs another")
- PRV-UI-9  `make install PREFIX=~/.local` installs the commands and the preview app under the home folder even when the shell passes the `~` on, and creates no folder named `~` in the repository.
- PRV-UI-10  `glance --ui` on a folder or a missing file exits 1 and names it, without opening a window.
