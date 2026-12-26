---
name: display-surgical-redraw
description: Core rendering rule for the Treebeard ESP32 display firmware (DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime) - any new or changed display feature's steady-state/periodic redraw must only repaint the pixels that actually changed, never a whole card or the whole screen. Load this before writing or reviewing any paint*/render*/draw* function or CardUi.h, before adding a new touchscreen UI element (modal, card, overlay, expanded view), or when a redraw is causing visible flicker.
---

# Display: only touch the pixels that changed

## The rule

Once a display feature is on screen and just updating over time (new sensor data, a blink
tick, a periodic refresh, a value ticking up), its redraw path must only repaint the specific
regions whose content actually changed since the last draw - never re-paint a whole card's
background, never re-paint the whole screen, as the routine/steady-state behavior. A full
repaint is only acceptable as a one-time event: the feature's first paint (e.g. a card just
got expanded, a modal just opened, layout just changed).

This is a hard rule for this project, not a nice-to-have.

## Why: this isn't just about flicker

On other displays, over-repainting is merely wasteful. On this hardware it's a **correctness
risk with a documented incident**. See `DisplayCenter/docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md`
(status: RESOLVED, but read as a cautionary tale, not ancient history):

- The ST7796 display and the XPT2046 touch controller share one SPI bus (`DisplayCenter/docs/DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md`, "Shared SPI topology"). Touch polling happening at the same time as display writes was the root cause of real, user-visible corruption (stray red pixels, torn frames, one card briefly showing another card's sprite).
- More writes = more SPI transactions = more opportunities for that kind of glitch, plus more idle-touch-poll interleaving windows. Minimizing writes isn't just about looking clean; it's shrinking the actual attack surface for that bug class recurring.
- Separately, a full-panel repaint on every touch sample is *exactly* the bug that made the brightness slider look frozen/flashing before it was fixed (see the comment above `drawBrightnessLevelRow()`) - the display/touch bus is slow enough that unnecessary large writes are visible to the user as flicker, not just theoretically wasteful.

## The established patterns

**Plant cards and the title bar: one painter, compared by fingerprint.** This is `CardUi.h`, in the
sketch folder. Use it for anything on a card.

1. `buildCard()` works out everything a card shows and where it goes, as a list of fields. Each
   field has a rectangle and a fingerprint of its content (`CardView::fields`, `CardView::prints`).
2. `composeCardRow()` turns any part of a row into finished pixels, background included, and
   `paintCardRect()` sends one rectangle of them. Nothing is cleared before it is drawn, so there
   is no flash.
3. `paintCard(slot, tapped, everything)` compares the new fingerprints with `slot.paintedFields` and
   sends only the fields that changed, usually none. It sends the whole card on the first paint,
   when asked, or when the background tint changes. A tap sends the card's body once.

The full paint and the refresh share the same code, so they cannot draw different things. To add
something to a card, add a field in `buildCard()` and its fingerprint. Do not add a second draw
function. The title bar follows the same idea with one fingerprint per text (`paintHeaderStatus()`,
`paintHeaderAddress()`), and `paintCardArt()` sends only the next pose of the plant.

**A modal: a full draw, plus a function for the part that changes.** `drawBrightnessOverlay()` paints
the whole panel once when it opens. `drawBrightnessLevelRow()` then redraws only the value and the
level bar after each step. The earlier version repainted the whole panel each time and visibly
flashed.

**Periodic callers.** `renderDashboardDataOnly()` is what a data refresh and the 500 ms blink call, and
it goes through `paintCard(..., false)`. The one exception is an open card, which is fully repainted
every `DETAIL_FULL_RESYNC_MS` so that a corrupted write heals itself.

`DisplayCenter/tests/verify_display_card_layout.mjs` compiles `CardUi.h` on the PC. Run it after a change to
a card. It can also write a picture of the screen; the command is at the top of the file.

## Checklist for a new display feature

For something on a card, add a field to `buildCard()` as above and run the layout test; the steps below
do not apply. They are for a new kind of element, such as another modal.

1. Identify the region this feature owns on screen (a card's `x/y/w/h`, a modal's panel rect,
   etc.) - never assume "the whole screen" unless the feature genuinely is full-screen (a setup
   wizard screen, a WiFi-connecting screen - those already redraw fully once per screen and
   don't have a periodic-refresh path, so this rule doesn't apply to them).
2. Write the full-draw function first, unconditional, to get the visuals right. Wire it to run
   exactly once per genuine "this appeared/changed layout" event.
3. Before wiring up *any* periodic/steady-state refresh path (a `loop()` render-gate tick, a
   blink cadence, a data-change callback), write the data-only counterpart:
   - Cache whatever values the redraw depends on somewhere that survives between calls (a
     struct field, the way `PlantArtSlot::paintedFields` does for cards).
   - For each independently-updatable piece of content (a row, a label, a bar), compute the
     new value, compare to cache, and only `fillRect`-clear + redraw *that piece's own
     rectangle* when it differs. Use the smallest rect that covers the content, not the row's
     full available height/width if the text is short.
   - Update the cache after drawing.
   - A border/outline re-stroke without a preceding fill can stay unconditional if it's cheap
     and paints the same pixels either way (no visible cost) - don't over-engineer diffing for
     genuinely free operations, only for anything that would otherwise flicker or fill a region.
4. Point every periodic caller (render-gate in `loop()`, blink-only redraw passes, etc.) at the
   data-only function, never the full-draw function, once the feature is already on screen.
5. Before flashing, sanity-check by reading the new data-only function next to its full-draw
   counterpart: could any branch in the data-only path end up calling `fillRoundRect`/a
   whole-region `fillRect` unconditionally on a normal refresh tick? If yes, that's the bug this
   skill exists to catch - fix it before it reaches hardware.
