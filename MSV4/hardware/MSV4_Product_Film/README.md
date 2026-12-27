# MSV4 product film

Renders of the MSV4 probe, made with AI-written scripts from the board and case design files:

- **The loop**, shown in the main README: the probe turns while its case opens and closes. It has no
  start or end, so it repeats without a jump.
- **The film** (14.5 s): parts land on the board, the assembly opens up with labels, then it closes and
  the solar panel tilts into place.

![MSV4 loop](MSV4_loop.webp)

| File | What it is |
| --- | --- |
| `MSV4_loop.webp` | The loop for web pages, 1280 x 640, 30 fps, 10 s |
| `MSV4_loop.mp4` | The same loop as video |
| `MSV4_product_film.mp4` | The film, 1080 x 1350 (4:5), 60 fps, no sound |
| `MSV4_exploded_loop.gif` | Clip from the film: assembly closing and opening, with a pause at each end |
| `MSV4_board_assembly.gif` | Clip from the film: parts landing on the board, then a cut back to the bare board |
| `MSV4_still_*.png` | Three full-size stills |
| `renders/*.webp` | Five pictures for the main README, 1660 x 830: probe and receiver, four stages of a probe, the receiver opened up, the four board generations, and the depth test |

## What is real and what is illustrative

From the design files: every part position and body (`../MSV4.step`), the case, arms and panel frame
(`../MSV4_Probe_Enclosures`, minimum-profile arm version), and the copper, solder mask, silkscreen and
drill holes (the Gerbers the boards were ordered from).

Changed to match the built boards: 1.6 mm board thickness (the STEP export is thinner), an empty DNP
pad, black solder mask, and the markings on the radio module and inductor.

Illustrative: the solar cell pattern, the battery shape and position, the wire paths, the pivot screws,
the solder fillets and the metal ends on the resistors and capacitors (plain blocks in the STEP file).

In `renders/`, the receiver is its current case (prototype 10) with the controller where it really sits,
and its screen shows [this picture](../../../DisplayCenter/docs/DISPLAY_CARDS_SIX_PLANTS_2026-12-24.png), drawn by
the receiver's own code with made-up readings. The boards use the Gerbers they were ordered from. Drawn
without a record to go by: black solder mask on MSV1, MSV2 and the receiver's controller (photos confirm it only
for MSV3 and MSV4), and the receiver's case color. The receiver's external antenna is left out. The pot, plant
and soil are illustrative.

## Rebuild

Needs Python 3.13 and an NVIDIA GPU with OptiX. Use two environments and a work folder outside Git:

```powershell
python -m venv cad; cad\Scripts\pip install cadquery-ocp==8.0.1.2.0 gerbonara==1.6.3 resvg-py==0.6.0 numpy pillow
python -m venv bl;  bl\Scripts\pip install bpy==5.3.1
$env:FILM_WORK = "C:\film_work"; $env:FPS = "60"
cad\Scripts\python tools\prepare.py
bl\Scripts\python tools\film_scene.py C:\film_work\frames 0-869 100 96
cad\Scripts\python tools\film_labels.py C:\film_work\frames C:\film_work\out 60
ffmpeg -framerate 60 -i C:\film_work\out\%04d.png -c:v libx264 -crf 17 -pix_fmt yuv420p MSV4_product_film.mp4
```

The loop uses the same scene with `LOOP` set to its number of frames:

```powershell
$env:LOOP = "300"
bl\Scripts\python tools\film_scene.py C:\film_work\loop 0-299 100 96
cad\Scripts\python tools\loop_encode.py C:\film_work\loop MSV4_loop.webp 30
cad\Scripts\python tools\loop_encode.py C:\film_work\loop MSV4_loop.mp4 30
```

Its motion is `loop_state` in `tools/film_scene.py`, and its framing is the `C` settings just below it.
In the loop the solar panel has a duller surface than in the film, because it turns through every light.

The pictures in `renders/` need one extra preparation step and take under a minute:

```powershell
cad\Scripts\python tools\prepare_stills.py
bl\Scripts\python tools\stills.py C:\film_work\stills system,states,receiver,generations,depth 100 256
cad\Scripts\python tools\stills_finish.py C:\film_work\stills renders system,states,receiver,generations,depth
```

The two GIFs are cut from the film's `--clean` frames at 20 fps.

The film took about 9 minutes on an RTX 4070, split into four frame ranges running at once. Label
text and timing are the `L` list in `tools/film_labels.py`; changing them does not need a new render.
Camera moves are the `K` list in `tools/film_scene.py`.
