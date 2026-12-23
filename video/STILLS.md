# glance launch film

Run these commands in the worktree’s `video/` directory. Install Node, npm,
Chrome, and FFmpeg with libx264 and ffprobe. The contact sheets also use
ImageMagick 7. Set `CHROME_PATH` to override the macOS Chrome executable.
Each render uses one Chrome instance and reuses one page on loopback.
Run the commands sequentially.

```sh
npm ci
npm run animatic -- 49.5 56
npm run animatic -- --review proof
npm run animatic
node tools/check_animatic.mjs
```

## Animatic

- A range in seconds rounds to the nearest frame and excludes the end.
  The example writes `out/range-1485-1680.mp4` without replacing the film.
- `--review NAME [start end]` writes JPEGs in `out/review/NAME/`.
  Each scene sheet samples every half second. Each row of an `edits-*.jpg`
  sheet shows frames −2, −1, 0 and +1 at a cut or cue, in time order.
- The full command writes `out/animatic.mp4`, a silent 960 × 540 H.264
  preview at 30 fps. Draft rendering uses the output resolution, simplified
  depth blur and no shadow maps.
- `src/timeline.js` defines cuts and cues. Every run writes the full score to
  `out/beats.json`. Frames and beats start at zero. End positions are exclusive.
  At 120 BPM one beat is 15 frames. The film lasts 160 beats.
- The checker compares the score with the timeline, checks stream metadata
  and decodes all 2,400 frames. It requires at least 200 pixels above luma 64
  in every frame, including the cursor on black. See `out/verification.json`.

## Full-resolution stills

```sh
npm run stills
npm run stills -- receipt city
```

The first command writes four 1920 × 1080 PNGs in `out/stills/`. The second
redraws a subset. The stills use a 3840 × 2160 buffer, depth-dependent blur,
shadows and grain. The central 864 × 1080 region is the 4:5 crop.
These are art direction references. Animated camera moves can frame them
differently at the same time.

| Shot | Film second | Composition |
| --- | ---: | --- |
| `storm` | 2 | Crosswinds of notes around a question |
| `receipt` | 40 | Three excerpts, response overhead and total context cost |
| `numbers` | 43 | Layered cutouts of the rounded token ratio |
| `city` | 68 | One section on the central page catches the light |

## Inputs

- `public/demo.json` supplies the question, excerpts, token counts and
  percentage. The receipt subtracts the three excerpt costs from the total
  to calculate the overhead. The ratio is rounded independently.
- The runner reads Markdown only from `vault/`, counts the files, and reads
  the median in milliseconds from `BRIEF.md`. Refresh the demo and timing
  together before rendering the final film.
- `public/terminal.json` contains the captured reader session. The renderer
  draws the recorded cells and colours on a plane and moves the camera.
- Fraunces sets the headlines and IBM Plex Mono sets the paper, receipt
  and terminal. Local Latin WOFF2 fonts and licences are in `public/fonts/`.
