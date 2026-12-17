---
feature: PRV-UI
intent: agent-draft
---
# PRV-UI review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

`glance FILE --ui` opens a separate read-only window and hands the shell back at once. I judge it by what the window shows: the note rendered like the terminal does it, with local images beside it, a file name with accents or Japanese characters opening fine, and the colours following the system's light or dark setting at the moment of opening unless I pass `--theme`. It never changes my file and it never runs scripts from a note. The WebKit suite `make test-ui` checks the rendering in a real WebKit view; it needs a graphical session, so it is not part of `make test` or CI.

## Checks

These need a graphical macOS session. `make test-ui` runs the [ui] ones; the [manual] ones are by hand.

- PRV-UI-1 [ui]  A note renders in the native WebKit view with its headings, lists, tables and highlighted code.
- PRV-UI-2 [ui]  A local image beside the note loads.
- PRV-UI-3 [ui]  A file name with Unicode characters opens.
- PRV-UI-4 [ui]  With `auto` the document follows the system appearance; with `--theme NAME` it uses that palette whatever the system says.
- PRV-UI-5 [ui]  Opening a note does not change its source file.
- PRV-UI-6 [manual]  `glance FILE --ui` returns the shell prompt immediately and the window appears, from an installed `make install` layout.
- PRV-UI-7 [manual]  Web links open in the system browser and scripts in a note do not run. ("never runs scripts")
