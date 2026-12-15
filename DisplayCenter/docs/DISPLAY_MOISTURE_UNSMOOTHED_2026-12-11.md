# Display moisture shown unsmoothed (2026-12-11)

## What changed

The receiver no longer smooths the moisture value it shows. Build
`Treebeard runtime build 2026-12-11 unsmoothed-v1` removes `smoothMoistureForDisplay()` and its
per-sensor state. A card, the local `/data` and `/app` page, and the `display_moisture` column
the receiver uploads now carry the reading exactly as decoded. The one exception is an MSV3 probe
whose temperature compensation is Active, which shows its compensated equivalent. That is a
correction, not a filter.

Flashed to the main receiver (MSV2088A3104A7AC, COM16, MAC checked `28:84:85:46:70:d8`) on
2026-12-11. Verified over WiFi afterwards: `/device` reports `unsmoothed-v1`, and `/data` shows
`moisture == measuredMoisture` for sensors 1, 4, 7 and 14.

Build two (the parents' unit) was flashed the same day: COM4, MAC checked `28:84:85:27:9a:d8`. It
got the FORCED first-time setup build, without `WiFiCredentials.h`, the same mode as its previous
`default-air-v1`. Its boot log shows `unsmoothed-v1`, `forced setup mode; no saved phone setup
choice found`, the `Display-Center` setup network, and BLE deferred until setup. It still has one
stored sensor and 244 queued history rows.

## Why

The maintainer asked for it after watering the Pothos (sensor 14, MSV4 board 5). The cloud app
showed the new reading right away, while the display kept the old number for at least 15 minutes.
The filter took the median of the last five readings, so a watering only moved that median once
three of the five readings were new. The rise then had to hold for two readings in a row, so the
display jumped on the fourth reading after a watering. At the 10-minute MSV4 cadence, that is
30-40 minutes after the watering. The filter was tuned when probes reported every minute or so,
when four readings took only a few minutes.

## What is given up

- **Spike rejection.** One or two odd readings are now shown as they are. The roughly 30-step
  MSV3 FDC noise is visible on those cards.
- **The MSV4 drying hold** (2026-10-28, `MSV4_DISPLAY_DRYING_HOLD_2026-10-27.md`). It stopped an
  MSV4 card rising between waterings. On sensor 10 the evening rebound after the midday
  temperature overshoot was 3.5-19 g of water a day, and the cards will show it again.
- **A steady WATER NOW edge.** A reading sitting on the line can now flip between OK and WATER NOW
  from one reading to the next. The water chime still repeats at most once an hour
  (`BUZZER_WATER_ALERT_REPEAT_MS`).

## Unaffected

- **The cloud's watering bounds.** `receiver-snapshot` places them around the reading the receiver
  reports showing (`latestShownMoisture()`, migration 047). That is now the unsmoothed reading, so
  the receiver and the dashboard still decode the same verdict.
- **The `moisture` history column.** It was always the unsmoothed `measuredMoisture`.
- **The local page's History chart.** Its Smoothing panel still re-runs the former filter in the
  browser for comparison. Its notice now says these are the former receiver defaults.

## Tests

`verify_receiver_moisture_filter.mjs` now asserts that the firmware has no display filter and
that `displayMoisture` is the measured or compensated reading. It still tests the browser History
filter. `verify_msv4_packet_abi.mjs` dropped its "reset the filter on a generation change"
assertion. All 11 pre-flash receiver checks pass.
