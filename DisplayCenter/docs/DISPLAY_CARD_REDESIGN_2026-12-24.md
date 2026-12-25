# Plant card redesign, 2026-12-24

The physical display's plant cards and title bar, redrawn after a mockup the maintainer approved ("this is much better, build
this"). First build: `card-redesign-v1`. The pictures below come from the firmware's own drawing code, run on a PC with made-up
readings.

![Cards at 6, 6 with one tapped, 2, 3, 4, 8, 12 and 16 plants](DISPLAY_CARD_REDESIGN_2026-12-24.png)

## What a card shows

| Part | Meaning |
|---|---|
| Big number and the words under it | `62% water left` (MSV4), `38% moisture` (older probes), `6% Water now`, `4 days left` (watering timer), or a dash with `not in soil`, `learning`, `uncertain`, `no reading`, `waiting` |
| `Low` / `Due` over `Water now` | below the line with no number to show / the timer has run out |
| Bar | MSV4: water left, 0 to 100 %, with a white mark at that plant's own reminder (10 % unless changed in Setup). Older probes keep the strip left of the mark for "drier than the line". Timer: time left, no mark |
| Amber card | water now. Red card: overdue (`MOISTURE_DANGER_PERCENT`), blinks as before |
| Bottom left / right | battery / temperature. With 9 or more plants the days since watering take the temperature's place, and with 13 or more only the battery icon is left |
| Title bar, right | which plant needs water, or that all are fine, over the address of the phone page |
| Tapped card | the probe's own numbers, as many as fit |

Every plant's art has the same height on a screen: 54 px (4 to 6 plants), 40 (7 or 8), 32 (9 to 12), doubled at 2 or 3 plants and tripled
at one. Wide Planter is wider than tall, so it is as wide as the others are high.

## How it is drawn

- `CardUi.h` has one painter for every size and state. `buildCard()` decides what goes where, `composeCardRow()` turns any part of
  a row into finished pixels, and `paintCard()` sends only the parts whose content changed. A full paint and a refresh therefore
  cannot differ, and nothing is cleared before it is drawn, so nothing flashes.
- Sizes and positions are the `CARD_*` tables. The words and their order are `readCardMoisture()`, the same as the phone page's
  `plantState()`.
- Text is smooth Roboto (Apache 2.0, `assets/fonts/`), turned into `UiFontData.h` by `scripts/generate_ui_fonts.py`. Names can have accents.
- `scripts/generate_plant_sprites.py` now writes the art at its three card heights instead of one 84 px square.
- The setup, WiFi, calibration and brightness screens still use the old font.

## Check

`node DisplayCenter/scripts/verify_display_card_layout.mjs` compiles the real painter on the PC and tries every grid from 1 to 16
plants in 680 states each: nothing overlaps or leaves its card, a refresh ends in exactly the pixels of a full paint, a refresh with
nothing new sends nothing, and a blink never repaints most of a card. It runs before every compile. To see a screen:

    node DisplayCenter/scripts/verify_display_card_layout.mjs picture 6 -1 cards.ppm

(6 plants, none tapped; use 0 to 5 for a tapped one.)
