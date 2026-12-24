# Lessons

> Environment and tooling facts that cost real debugging time. Check here
> before chasing a "weird" hang or a missed event. One `##` per lesson —
> headings are glance's retrieval unit.

## AppKit and the renderer both define Style

Including theme.h/render.h beside Cocoa headers fails: MacTypes.h already typedefs Style. Keep the native shell behind preview.h and call the renderer through a C bridge instead of importing renderer types into Objective-C. Native filenames may also be canonically decomposed (Caffè becomes e plus combining accent), so UI tests normalize titles before comparison. Both reproduced while building the preview. *(as of 2026-09-16)*

## AddressSanitizer deadlocks at init on macOS 26

Any `-fsanitize=address` binary can spin at 100% CPU before reaching `main`:
asan's shadow-memory setup re-enters its own malloc interceptor through the
dyld shared cache and spins on its init lock (`sample <pid>` signature:
`InitializeShadowMemory → … → __sanitizer_mz_malloc → AsanInitFromRtl →
StaticSpinMutex::LockSlow`). Reproduced on Apple clang 17 **and** Homebrew
clang 20; `MallocNanoZone=0` doesn't help; UBSan is unaffected (no shadow
memory). It looks exactly like an infinite build/test loop. Mitigation: the
Makefile probe ([[decisions]]).

## notcurses drops input it cannot queue

Its input thread reads the terminal at full speed into 1,024 events (macOS) and drops
the rest, so a 3,000-character paste kept half. Reading faster does not fix it:
`tty_feed.c` holds the bytes back instead. *(2026-12-22)*

## notcurses' NCKEY_RESIZE is unreliable behind an external poll loop

Its input thread only surfaces the resize event when it next wakes for
input, so an app that polls `notcurses_inputready_fd()` itself may never see
it. If you need resize, own SIGWINCH via a self-pipe — see [[decisions]].

## TUIs are testable headless with a PTY harness

Drive glance under a Python `pty` that *answers notcurses' init queries* —
DA1 (`\x1b[c`), CPR (`\x1b[6n`), the OSC color queries — because
`notcurses_init` blocks until they're answered; then resize with
`ioctl(TIOCSWINSZ)` + SIGWINCH and assert on the emitted frames. This is how
the 2026-07-01 resize fix was validated without a terminal.

## Terminals encode Ctrl-chords three different ways

The same Ctrl-V can arrive as the raw control code (0x16), or as `v`/`V`
with the ctrl flag set. glance's `ctrl_is()` (tui.c) accepts all of them —
route every new chord through it, and diagnose real keys with
`./glance --keys`.

Related, probe-confirmed 2026-07-01: **terminal profile key mappings fire
before any keyboard protocol.** On Luca's iTerm2, Option+arrow arrives as a
BARE `b`/`f` even with the kitty protocol active (`keyboard = enhanced`) —
an iTerm2 profile mapping (Natural-Text-Editing-style preset) sends its text
before protocol encoding, and no app can see through it. The tell: the lone
Option keydown arrives as `NCKEY_LALT` with `alt=1` (proof kitty is on), yet
the combo arrives as plain text. Fix is terminal-side: delete the ⌥←/⌥→
rows in iTerm2's Key Mappings, after which the arrows arrive as
alt+Left/Right (in enhanced mode via kitty; in legacy as CSI `1;3C/D`).
Cmd+Left/Right arrive as Ctrl-A/Ctrl-E and are already bound to line
start/end. Terminal.app doesn't speak the kitty protocol at all.

## The kitty keyboard stack can outlive the app (iTerm2)

Reproduced live 2026-07-01: after an enhanced-mode glance session on iTerm2,
CSI-u key reports — including release events (`…;1:3u`) — kept streaming
into the shell as literal text: the kitty stack held more pushes than our
two plain pops (resize/refresh cycles may re-push). Fix shipped: the
teardown pop carries a count (`CSI < 64 u`), clearing the whole stack in one
write; popping past the top is a no-op, so over-popping is safe. Un-wedge a
stuck tab with `printf '\x1b[<10u\x1b[=0u'` (or close it). This leak is why
legacy remains the default keyboard mode.

## NCBLIT_PIXEL needs an aspect-tight plane

Blank letterbox cells under a pixel sprixel "annihilate" the text around
them — size the image plane to the image's aspect ratio and stretch
(`NCSCALE_STRETCH`), leaving no margins. Also: reusing one `ncvisual`
across frames corrupts notcurses' sprite bookkeeping (raw sixel/OSC bytes
leak to the screen) — decode per frame; the proper future cache is
persistent planes moved on scroll, not a reused visual.

## The macOS pasteboard is lazy

Right after a screenshot or a "copy image", the first read can return empty
(a *promised* pasteboard): check `clipboard info` first (fail fast on plain
text) and retry ~10×150 ms — `clipboard.c` does exactly this.

## Stacked PRs: deleting a base branch closes its child PR

GitHub does not retarget children when a merged PR's branch is deleted —
that is how M2's original PR #10 died and had to be reopened as PR #14.
Retarget each child first (`gh pr edit N --base main`) and don't
`--delete-branch` mid-chain.

## macOS caches app identity using the bundle modification date

On 2026-09-18, copying the new icon and Info.plist left the outer Glance.app directory dated 2026-09-16. NSWorkspace iconForFile already returned the logo while the user still saw a generic Dock tile, so that check alone was insufficient. Touch the outer bundle after metadata/icon builds and after ditto installation; Launch Services uses that modification date to detect registration updates. Verify a newly launched installed app as well as the asset. An explicit LSRegisterURL update refreshed the existing local registration.

## notcurses 3.0.7 (Ubuntu apt) is not the notcurses the TUI assumes

On 2026-11-05, porting to Ubuntu 24.04: notcurses 3.0.7 has no `eff_text`
(added in 3.0.8; `tui.c` falls back to `id`/`utf8`), and it leaves the tty's
IXON and ISIG on — Ctrl-S froze output (XOFF) and Ctrl-C killed the process
instead of arriving as keys. notcurses 3.0.17 on macOS does the same (seen
2026-12-21), so `tty_keys_raw` clears both on every version. 3.0.7
also holds a lone Esc until the next byte and then drops it, so `tty_feed.c`
sends it as `CSI 27 u` (2026-12-22). Found with the PTY harness (`glance
--keys` under `pty.fork`), which also showed asan's leak checker works on
Linux: it caught a leak in `json_test.c` that macOS never could.

## A line number good enough for the cursor is not good enough for a write

On 2026-12-21 `--edit` started finding headings through `Line.source_line`, which render.c fills to place the Reader cursor. A heading starting with an entity (`### &amp;`) had no line of its own and inherited its parent's, so `replace` deleted the parent's other sections. A comparison of 652 edits against the old build had passed, because no document held such a heading; the Codex review found it. `edit.c` now writes only to a line that is a heading of the same level and that no other heading claims, and refuses otherwise. What proved it was random documents whose right result was known beforehand, not a comparison between builds.

## Rewriting a file in place empties it first

On 2026-12-22 live reload on macOS learned to see in-place writes (kqueue reports them only on the file itself, not on its folder, so `fswatch.c` watches both and looks the file up again after each event). Reading at the first event is a trap: `open(path, "w")` empties the note before the new text arrives, so the view would flash blank and the reader would land at the top. `watch_drain` waits for a 40 ms pause, up to 320 ms.

## What the platforms hide from each other

Found on 2026-12-22. glibc hides POSIX under `-std=c11`, so plain `make` failed on Linux while macOS built (`-D_GNU_SOURCE` in the Makefile). macOS swallows Ctrl-O and Ctrl-V while the terminal's IEXTEN is on. A folder opens with `fopen` and fails only on read. ASan and notcurses each install a signal stack: run with `use_sigaltstack=0`. md4c 0.4.8 (Ubuntu) wants more than one dash in a table separator, and 0.5.2 delivers a NUL twice.

## Ask the parser where a block starts

Guessing Markdown blocks line by line lost text in the audit of 2026-12-22: `--edit` wrote inside tables, lists and quoted headings. Any code that decides where a section begins or ends must take it from md4c.

## A test made of paragraphs cannot see what is not one

On 2026-12-24 the search began to rank paragraphs, and 392 questions written from paragraphs said it was better. They could not say that headings with nothing under them had dropped out, nor the text after a list item that is a heading (`- #297 …`). Asking for every word of random odd notes, one by one, found both in a minute, and three kinds of text that no version had ever found. A measure of quality needs one of reach beside it.
