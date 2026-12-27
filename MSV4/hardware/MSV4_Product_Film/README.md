# MSV4 product film

A 14.5 second render of the MSV4 probe: parts land on the board, the assembly opens up with labels,
then it closes and the solar panel tilts into place.

![MSV4 exploded view](MSV4_exploded_loop.gif)

| File | What it is |
| --- | --- |
| `MSV4_product_film.mp4` | The film, 1080 x 1350 (4:5), 60 fps, no sound |
| `MSV4_exploded_loop.gif` | Assembly closing and opening, loops without a jump |
| `MSV4_board_assembly.gif` | Parts landing on the board |
| `*_small.gif` | Lighter copies of both GIFs (448 px, 15 fps), shown in the main README |
| `MSV4_still_*.png` | Three full-size stills |

## What is real and what is illustrative

From the design files: every part position and body (`../MSV4.step`), the case, arms and panel frame
(`../MSV4_Probe_Enclosures`, minimum-profile arm version), and the copper, solder mask, silkscreen and
drill holes (the Gerbers the boards were ordered from).

Changed to match the built boards: 1.6 mm board thickness (the STEP export is thinner), an empty DNP
pad, black solder mask, and the markings on the radio module and inductor.

Illustrative: the solar cell pattern, the battery shape and position, the wire paths, the pivot screws,
the solder fillets and the metal ends on the resistors and capacitors (plain blocks in the STEP file).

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

The GIFs use every third `film_labels.py --clean` frame (20 fps), renumbered from 0000, with a short hold
at each end of the motion. The `_small` copies are made from the same frames with:

```powershell
ffmpeg -framerate 20 -i %04d.png -vf "fps=15,scale=448:-2:flags=lanczos,split[a][b];[a]palettegen=max_colors=200:stats_mode=full[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle" out.gif
```

(`max_colors=256` for the exploded loop.)

The render took about 9 minutes on an RTX 4070, split into four frame ranges running at once. Label
text and timing are the `L` list in `tools/film_labels.py`; changing them does not need a new render.
Camera moves are the `K` list in `tools/film_scene.py`.
