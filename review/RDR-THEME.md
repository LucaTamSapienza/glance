---
feature: RDR-THEME
intent: owner
---
# RDR-THEME review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I press `T`, move down the list, and the page changes colour as I go. Enter keeps the one I like and it is still there tomorrow; `Esc` gives me back the one I had. What I look at first is whether I can read everything in it, including code, the selection and the search highlight, on my dark terminal and on a light one. I reject it at once if a theme makes text unreadable, if choosing one wipes something else in my config file, or if quitting leaves my shell printing rubbish. I don't care about the number of themes, matching the original palettes exactly, or painting the whole terminal background.

Basis: docs/specs/2026-06-17-theme-picker-design.md and 2026-06-17-themes-design.md (background stays the terminal's); commits `be1de2b`, `6812aaf` (keys leaking into the shell); memory/status.md, Open.

## Checks

`make test` asserts these on the built TUI in a pseudo-terminal; to look at one yourself, use the `verify-glance` skill. [manual] ones need `verify-glance`.

- RDR-THEME-1  `glance --list-themes` prints the twelve names including `auto-dark` and `auto-light`.
- RDR-THEME-2  `glance --theme nord FILE` opens with that palette.
- RDR-THEME-3  `T` recolours the page live while browsing; Enter keeps it and writes it to the config; `Esc` reverts. ("the page changes colour as I go")
- RDR-THEME-4  A `theme =` line in `~/.config/glance/config` is used at start, and a `[theme:mine]` section defines a custom palette.
- RDR-THEME-5  An unknown theme name opens with the automatic theme and no error screen.
- RDR-THEME-6  `auto` picks the dark or light palette to match the terminal background.
- RDR-THEME-7 [manual]  With `keyboard = enhanced` Option and Cmd chords move the cursor, and quitting leaves no stray escape sequences in either mode.
- RDR-THEME-8  Picking a theme keeps the comments and custom themes in the config file. ("wipes something else in my config file")
- RDR-THEME-9  When the config file cannot be read, picking a theme says it could not be saved and leaves the file alone. ("wipes something else in my config file")
- RDR-THEME-10  A theme picked while the config holds only `[theme:NAME]` blocks is the one glance opens with next time. ("it is still there tomorrow")
