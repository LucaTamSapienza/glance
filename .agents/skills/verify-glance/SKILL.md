---
name: verify-glance
description: Drive glance's TUI in a real pseudo-terminal and read the screen it paints. Use after any change to src/tui.c, src/render.c, the editor, themes, navigation, live reload or key handling, to see it, to run the [manual] checks in review/RDR-*.md, or to reproduce a bug someone saw in the terminal. Not for the CLI or MCP commands, which `make test` covers.
---

# Verify glance on screen

`make test` drives the TUI too: `tests/e2e/RDR-*.py`, through `tests/e2e/tui.py`, on
this driver's terminal emulator. It checks what someone thought to assert; only a look
at the screen shows what nobody did. This driver opens a scratch copy of a note, sends keys, and
prints the screen. It never touches the real note, config, clipboard or browser,
and refuses a vault with symlinks that lead out of it. It cannot stop glance from
following a link that leaves the scratch copy (an absolute path, or enough `../`):
never save after following one.

```sh
make
D=.agents/skills/verify-glance/drive.py
$D testdata/sample.md                               # just look
$D --size 80x20 note.md i 'hello' '<esc>' ':wq<enter>'
$D --vault testdata/vault index.md '<c-p>' rend '<enter>' b
$D note.md '/word<enter>' @styles                   # where the highlight really is
$D --help                                           # every key and step
```

After the last step it prints the screen, a diff of the files the run changed,
what reached the clipboard or the browser, and, if glance quit, its exit status
and anything it left on in the terminal.

## How to verify a change

1. Pick the `[manual]` checks the change could affect in `review/RDR-*.md` (and
   any in `review/RND-*.md`). Do not run all of them for a local change.
2. Write down what the screen must show before you run it.
3. Run the same steps on the code before the change. `git worktree add` a copy of
   main, `make` it there, and pass `--bin PATH/glance`. A check that looks the same
   on both proves nothing about your change.
4. Report each check by ID with the lines of the screen that show it. Say which
   ones you did not run.

## Steps by feature

| Feature | Steps to start from |
|---|---|
| RDR-MODES | `i` / `e` then `<esc>`; `v lll y` and read `--- clipboard`; `<c-c>` and read the terminal state |
| RDR-EDIT | `i 'x[y' '<esc>' ':q<enter>'` (refuses), `':wq<enter>'` and read the diff and mode |
| RDR-SEARCH | `'/word<enter>' n N @styles '<esc>'` |
| RDR-TOC | `t @screen j '<enter>'` |
| RDR-NAV | `--vault DIR a.md`, move onto a link, `'<enter>' - b '<c-g>' '<c-p>'` |
| RDR-PANELS | `?`, `<wheel-down>`, `G` with a long note; `@size:60x20` |
| RDR-RELOAD | `'@sh:echo "# New" > t; mv t note.md'`, with and without `i x` before it |
| RDR-THEME | `T j '<enter>' '@sh:cat ~/.config/glance/config'`; `--theme`, `--config`, `--background light` |

## From a look to a check

A behaviour you had to look at twice belongs in `tests/e2e/RDR-<X>.py`: open the note
with `Tui(t, text)`, send the same steps with `keys`, and wait for the screen with
`until`, never for a time. See the check fail on a build without the change:
`GLANCE_TUI_PATIENCE=2 GLANCE_BIN_DIR=DIR python3 tests/e2e/run.py RDR-X`, where DIR
holds that `glance`.

## Gotchas

- `r`, `k` and `<esc>` answer the conflict prompt only after 300 ms without a key: put
  `@wait:0.4` before them.
- Colours name what a cell is: in the automatic dark theme `#ebebeb` is the Reader
  cursor, `#ffaa28` the focused match, `#ffc85a` a panel's selection.

- Letters in one step arrive at once (`lll`); use separate steps when the order of
  screens matters. `<esc>` is always its own key.
- The Reader cursor is a coloured cell, not the terminal cursor: use `@styles`.
- To type a literal `<name>`, write `<lt>` for the `<`.
- Images show as block characters: the driver does not claim pixel graphics.
- It imitates one xterm. For keyboard-protocol leaks or a crash that only one
  terminal shows, check in that terminal and say so.
- Nothing here is evidence for the native window: that is `make test-ui`.

If a step fails for a reason that is not the change, fix the driver or add the
gotcha here in the same pull request.
