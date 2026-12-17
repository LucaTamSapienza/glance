---
feature: RDR-THEME
intent: agent-draft
---
# RDR-THEME review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

`glance --list-themes` lists the palettes, and `--theme NAME` opens with one. In the Reader `T` opens a picker that recolours the page live as I move through the list; Enter keeps the theme and saves it to the config file, `Esc` goes back to the one I had. A theme in `~/.config/glance/config` applies at start, a `[theme:mine]` section with `base =` and overrides defines my own, and an unknown name falls back to auto. With `auto` the theme follows the terminal's light or dark background. `keyboard = enhanced` in the config turns on the kitty keyboard protocol, and quitting must leave the terminal clean in either mode.

## Checks

These checks are done by hand in a real terminal: the captain chose not to drive the TUI from tests. Run them after any change to `src/tui.c` or the modules it uses.

- RDR-THEME-1 [manual]  `glance --list-themes` prints the twelve names including `auto-dark` and `auto-light`.
- RDR-THEME-2 [manual]  `glance --theme nord FILE` opens with that palette.
- RDR-THEME-3 [manual]  `T` recolours the page live while browsing; Enter keeps it and writes it to the config; `Esc` reverts.
- RDR-THEME-4 [manual]  A `theme =` line in `~/.config/glance/config` is used at start, and a `[theme:mine]` section defines a custom palette.
- RDR-THEME-5 [manual]  An unknown theme name opens with the automatic theme and no error screen.
- RDR-THEME-6 [manual]  `auto` picks the dark or light palette to match the terminal background.
- RDR-THEME-7 [manual]  With `keyboard = enhanced` Option and Cmd chords move the cursor, and quitting leaves no stray escape sequences in either mode.
