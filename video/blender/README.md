# The glance launch film

The Blender 4.4 scene uses absolute frame numbers from 0 to 1289 at 30 fps.
The 11 s opening ends with frame 329. The search uses frames 330–629.
All ranges below have exclusive end positions. A beat at 120 BPM is 15
frames. The three passages are found on frames 450, 480 and 510. They
meet again at 570. From 17 s the camera follows the decisions.md answer.
Its paper lights from within at 19.75 s, between frames 592 and 593.

## Run

From the worktree’s `video/` directory, use Node with the existing npm
dependencies, local Chrome, Blender 4.4 with Metal, ImageMagick 7, Python 3,
FFmpeg with libx264 and ffprobe. Set `BLENDER` to override the macOS app path.
`CHROME_PATH` selects Chrome. Run one render at a time.

The approved opening is stored in `out/hero.mp4` and `out/film-frames/0000.png`
through `0329.png`. Keep the opening textures in `out/hero-work/textures/` intact.
The demo vault changed after their print run. The archive has a separate
print command and only replaces its own textures. For the opening repair,
`clean.sh` uses Cycles borders for 142–166 and 172–329. `borders.py` blends
the lower margin and `verify_border.py` verifies the result. The opening
render skips the entire archive module when requested separately.

For the archive, with the opening in place, run these steps in order.

```sh
node blender/find-print.mjs
blender/render.sh stills 420 480 600
blender/play.sh
```

After the director approves the stills and playblast, run the final pass.

```sh
blender/archive.sh
```

- `blender/quotes.mjs` reads the first three passages of `public/answer.txt`
  and compares the sections against their source ranges in `vault/`.
  It verifies the quoted runs in sequence, treating the line wrap in the
  decisions paragraph as a space when typesetting. See
  `out/hero-work/textures/extracts.json` for line breaks and source offsets.
- `out/scene2b-work/` contains the key frames, proof, render log and review
  sheets. After the first complete proof, `blender/play.sh 452:512 540:630`
  redraws just those ranges. The preview uses the existing hero for its first
  330 frames.
- `blender/archive.sh` renders every fifteenth frame and frame 629 first, then
  completes the sequence and encodes both movies.
- The numbered final PNGs in `out/film-frames/` are written atomically.
  Repeat the final command to resume. To redo a section, move only the
  affected numbered frames out of the folder and run e.g.
  `blender/render.sh final 540:579`. Append logs when replacing frames.
- The archive encoder leaves the opening intact. It writes `out/scene2.mp4`
  and joins both parts to `out/film-so-far.mp4` without recompression.
  These are silent masters at 1920 × 1080, H.264 CRF 14, BT.709, 4:2:0.
  `python3 blender/review.py` checks frame timestamps, compares the full
  decoded sequence to its parts, reports duplicate frames and measures
  changes at the join. The seven `master-phone-*.jpg` sheets contain 400 × 225
  frames every quarter second, rounding half frames up. The seam sheet shows
  every frame from 324 through 335.

## Set

`hero.py` traces both eyelids from the original mark. Their cross-grain depth
tapers at the tips. Fibres in the albedo and normal, creases and transmitted
light give the paper texture. `brand.py` holds the mint insert independent of
the light it casts. The optional Blender script `mint.py` measures the AgX
response for the narrow colour correction. The eye, lights and camera move
continuously across the join.

`motion.py` keys the opening. `find.py` orbits the question and dives into
the hanging pages. The beam uses a tapered light volume, a spotlight and
small sources inside the lifted edges. Each excerpt and both parts of the
source sheet share matching tear boundaries. Shape keys bend the question,
peel the torn edges and curl each result onto a separate plane.

Cycles uses up to 13 samples, a sampling limit of 6.1 s for the opening and
4.4 s for the archive, depth of field, deformation
blur and GPU Open Image Denoise with albedo and normals. Logged times include
synchronisation, denoising and PNG output. During a final pass, FFmpeg
grades each saved PNG while Cycles starts the next frame. The master only
appears under its numbered name once the grade has completed successfully.

## The last four scenes

Run from the same directory. The following commands only print the next
textures, render the nine frames and make a silent 22 s preview. They leave
both the numbered masters and the opening print run untouched.

```sh
node blender/edition.mjs
blender/panels.sh
blender/reel.sh
```

- The panels are in `out/stills2/`, named by time in seconds. To replace one
  still use its absolute frame, e.g. `blender/panels.sh 867` for 28.9 s.
- The preview in `out/play2.mp4` starts at frame 630. The original film clock
  still controls every gesture. Give `blender/reel.sh` a range like
  `884:978` to re-render a portion after a full pass. The numbered
  `reel-*.jpg` sheets sample the edit at phone width every quarter second.
- The statistics come from the table in `BRIEF.md`. Both rolls are cut
  at the same width and share a starting height. Their centre lines are
  integrated along the curl with a length ratio of 0.48. Both estimates
  receive an ink impression at frame 750.
- `edition.mjs` uses each of the 54 × 18 recorded terminal cells. The
  edit uses all ten keystrokes, the recorded insertion cursor and the
  saved message. The reverse side of the pane shows the corrected raw
  note from insert mode with its heading marks. The print tray at
  `out/hero-work/textures/edition/` includes a manifest with source rows,
  dimensions implicit in the capture and the original values.
- `second.py` controls the lens, eyelids and lights. `receipts.py`,
  `editor.py` and `roofs.py` build the practical objects and key their
  movement. The skyline batches faceted paper stacks into one mesh with
  individually printed covers, layered edges and lifted sheets near the
  lens. The last wordmark reuses the actual extruded opening geometry.

## Temporal checks

Every run through `render.sh` first runs `curves.sh`. This builds the
complete film without invoking Cycles and runs `review.py --curves` in
Blender. Print both `find-print.mjs` and `edition.mjs` before using that
gate on a new setup. The gate samples every action channel at frames
0–1290 and rejects three consecutive reversals over 1% of the channel's
range, including the case with one repeated value between steps. Only the
impact camera tremor may oscillate in that interval.

The opening owns the shared camera, page falloff and lamps through 329.
The archive writes them from 330 through 629. From 630 the second rig
takes over. A new light pass must end the previous animation of each
property before its first key. Keep moving lamps keyed at every frame.

The master check records the full decoded grey mean for each frame and
tests local extrema differing from both neighbours by more than one
8-bit level from 384 through the penultimate picture. Only the four
directed fast moves have a four-frame tolerance either side of their
centres. It lists every peak, even in those windows, in
`out/scene2b-work/flicker/brightness.json`. Both `encode.sh` and `reel.sh`
also run `tools/check_film.py` against their outputs with Blender's Python.


## Release print

The launch cut is 1,290 frames at 30 fps. It keeps the approved 21-second
opening, including the archive, and plays the original recording on the
physical terminal. All ten edit moments in `audio.json` drive both the
terminal and the soundtrack. The tilt from screen to paper crosses the
edge of the sheet on frame 1008. A reflection runs outward across the
paper edges in the city, starting where the note lands.

After printing the textures, with `out/film-so-far.mp4` and the opening
frames in place, run these steps from the video directory. Each Blender
call skips completed PNGs. Move only stale frames aside before a retake.

```sh
blender/render.sh final 630:1035 --samples 5
blender/render.sh final 1035:1230 --samples 4
blender/render.sh final 1230:1290 --samples 7
blender/launch.sh
```

All passes run at full resolution with motion blur, depth of field and
denoising. The lower sample counts in the second half fit the launch
deadline. The original 13-sample setting remains available for stills
or a longer render.

`part.sh closing` prepares a separate print sequence under
`out/launch/print/`. The contrast adjustment in `print_grade.py` reduces
reflected light under the two rooftop titles. It fades in and out with
the skyline and keeps the original PNGs intact. The launch script then
joins the two H.264 segments without recompressing either one, mixes the
48 kHz stereo track, and checks both files before replacing the masters.
The decoded frame hashes must match the two parts in order. The audio
check looks for each of the ten recorded key sounds in the delivered AAC
and checks its alignment against the corresponding insert-mode frame.

Find the audience cut in `out/glance.mp4`, the picture master in
`out/glance-silent.mp4`, the cover in `out/glance-cover.png` and the
measurements in `out/launch/verified.json`. The licensed source sounds
are local. Keep them out of source control.
