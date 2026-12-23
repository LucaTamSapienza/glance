# glance launch film

About 43 seconds, 16:9, 30 fps, for X and LinkedIn. No voiceover: it must work muted, on a phone.
It is an ad: a developer who has never heard of glance must know exactly what it does by the end.

**Product:** glance is a memory layer for AI agents. It lets an agent answer from a folder of Markdown
notes with 35 to 52% fewer tokens, depending on the model. The same files open in a terminal reader and
editor for people.

## Look

One material, paper. One light, the mint cursor. A dark navy world. All three come from the logo
(`public/logo.png`), a paper eye with a mint cursor as its pupil. The eye is the main character.
The approved reference is `out/hero-v1.mp4` (Luca, 2026-12-23: "so much better").

- Navy `#0E1B26` to `#142838`, warm paper `#F3EDE2`, mint `#7DDCC0`. Mint only where glance is acting.
- Paper is physical: thickness, fibre, curl, shadows, light through thin sheets. Deep 3D space, never a flat row.
- Words are printed on or cut from paper, never an overlay. Fraunces for headlines, IBM Plex Mono on pages.
- Light is light: soft edges and falloff, never a highlighter bar.
- The eye lives on the dark, never over a page: paper on paper loses it.
- Something moves in every shot. Luca on the first animatic: boring, too slow, terrible quality, no logo.
- Avoid: neon, purple gradients, particle dust, glass, floating laptops, lens flare, sci-fi HUDs.

## Film

| s | Scene | Words |
|---|---|---|
| 0-11 | The question, an avalanche of pages, the eye is born, it blinks | Your AI agent reads too much. / glance. A memory layer for AI agents |
| 11-21 | A dive into the archive: the eye finds three passages; one line answers | Ask a question. / glance searches your notes. / Get only what matters. |
| 21-27 | Two receipts unroll side by side, their lengths to scale: 75,000 and 36,000 tokens | Half the tokens. / Just as many right answers. |
| 27-35 | Real terminal: the agent writes "Wednesday", a person fixes it to "Tuesday" | Your agent writes. / You have the last word. / All in plain Markdown. |
| 35-39 | One page, one stack, a city of paper to the horizon; the eye finds one page | Thousands of notes. / One glance. |
| 39-43 | "glance" stays and becomes the wordmark; the eye blinks, then closes | glance. Give your agent a memory. |

No URL and no install command at the end, for now.

## Launch cut · 2026-12-23

- `out/glance.mp4` is the full 43-second film with the bell track and sound effects.
  `out/glance-silent.mp4` carries the same picture. `out/glance-cover.png` is the opening
  wordmark with the product description.
- The edit uses the 630 finished frames in `out/film-so-far.mp4` followed by the receipts,
  captured edit, skyline and final mark. The first 21 seconds stay intact through the join.
  See [the production notes](notes/seconds-21-43.md) and [the Blender guide](blender/README.md).
- `blender/launch.sh` builds both versions from the local masters. It runs `tools/check_film.py`
  for flicker and frozen frames, then `tools/check_launch.py` for timing, picture continuity,
  the final black frame, audio levels and the ten keyboard cues.
- The exports, rendered PNGs, dependencies and licensed audio stay local in `out/`,
  `node_modules/` and `public/audio/`. Git contains the production code and cue sheet.

## Claims

Only numbers measured on whole agent sessions, with right answers beside them. The source is "Is it cheaper?
Measured" in the repository's README (2026-12-23): 64 hard questions, two real vaults, the same agent with
glance and with plain file search. Copy from there, never from memory.

| Claude Fable 5.2, per question | File search | glance |
|---|---|---|
| Tokens | 75,000 | 36,000 (52% fewer) |
| Cost | $0.33 | $0.18 (45% less) |
| Time | 19 s | 15 s |
| Fully right | 62 of 64 | 63 of 64 |

Fable is the best of the three main models (Opus saves 35%, Sonnet 40%), so wherever "Half the tokens." appears
the small print names it: "Claude Fable 5.2, per question. 64 hard questions, two real vaults." Half is safe: the
README's 95% range for Fable is 43 to 59%. Say "just as many right answers", never "more" or "the same": 62 and
63 are a tie, and the README does not say they are the same questions. Luca chose this claim on 2026-12-23.

Retired, never to be shown: 94% saved, 18x or 19x fewer, 391 of 7,208. They compared one answer with reading
every note, which an agent would not do. For the same reason the opening says "reads too much", not "reads
everything".

## Words on the pages

- Pages show `vault/`, the notes of a fictional company. Never lorem ipsum.
- Demo question: "why do we release only on Tuesdays?". `public/answer.txt` is what the current glance answers.
  The strips are its first three passages. Never fake or reorder the result. The answer the viewer must read is one
  short line of `vault/decisions.md`: "Tuesday is the quietest day in the shops."
- Terminal shots use `public/terminal.json`, a real session filmed by `tools/capture_terminal.py`.
- Never read or show `~/.local/share/glance-testset`: it holds sealed exam questions and private notes.

## Sound

"Little Bells" by Diego Nava, Mixkit #506, 120 BPM, chosen by Luca on 2026-12-23. The licence covers online ads
and social media, not TV or radio. No beat drop, no deep hits, no risers. `audio.json` is the cue sheet,
`tools/mix_audio.py` lays it under a film. A melody note falls on every whole second from 7.0. New phrases start at
7.0 (the eye lights up), 11.0, 19.0 (brighter), 27.0 (the brightest) and 35.0 (the ending); the last note is at 39.0.

## Rules

- Every shot is a pure function of time: seeded randomness only. Render frames resumably.
- Work in the `video` worktree. One render at a time.
- Keep action and text inside the centre 4:5 area where possible, so a vertical cut is possible.
