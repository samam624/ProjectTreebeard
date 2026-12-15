# Receiver reliability review, 2026-12-11

An outside review asked for changes "before calling this receiver reliable for unattended use".
Each claim was checked against the source before anything was changed. The fixes are in the receiver
build `reliability-v1`, flashed to the main receiver only (COM16, MAC 28:84:85:46:70:d8). Build two
(the parents' unit) stays on `unsmoothed-v1`.

## Fixed

| Claim | Confirmed in the code | Change |
|---|---|---|
| A router outage at boot stops collection | Yes. With saved credentials, after 2 retry reboots `setupWifi()` entered the setup portal, BLE was deferred and `maintainWifiConnection()` returns early in the portal. Nothing was collected until a power cycle. | When the saved network fails, the portal runs as AP+station and BLE starts as usual. The saved network is retried every 60 s, but never while a phone is on the hotspot. A join switches to normal mode in place, with no reboot, so readings queued meanwhile keep their ages. `/wifi` reports `setupPortalRetryingSavedNetwork` and `setupPortalRetryAttempts`. First-time setup and forced setup are unchanged. |
| Journal recovery discards good records | Yes. `initializeHistoryJournal()` stopped at the first invalid record and truncated the file there. | Every fixed-size record is checked on its own, and every valid one is kept, in order. The head is remapped to the valid records before the old head. The new head is persisted before the rename, as `compactHistoryJournal()` does. A read error leaves the file untouched and retries later. |
| A mount failure erases data | Yes. `LittleFS.begin(true)` formats on any mount failure. | The mount is retried 3 times without formatting. The only automatic format is of a never-used partition: the first 8 KB of the `spiffs` partition must read all 0xFF. Otherwise the data is kept and `/device` reports `cloud.littleFsMountFailed`. `POST /format-storage?confirm=erase-all` erases it on purpose, and needs the admin window. |
| False stall reboot | Yes. Only a snapshot upload stamps `cloudLastSuccessMs`, and uploads run once per `cloudSyncIntervalSeconds` (60 to 86400 s). A fixed 30 min threshold rebooted a healthy receiver on a 30 min or longer interval. | The threshold is now 3 sync intervals, never under 30 min (`cloudStallRestartAfterMs()`). `/device` reports the live value. |
| The admin window reopens | Yes. The signed 32-bit `(now - deadline)` test wraps 2^31 ms (24.9 days) after the window closed. | The deadline is kept in 64-bit `esp_timer` milliseconds and compared directly. |
| Compact uploads hide freshness and faults | Yes. The compact row sent `ageMs` but not `moistureAgeMs`, `sensorFault` or `moistureStale`. The backend merge kept the stored values. | The compact row sends all three. The age is clamped at 0 for a reading newer than the serialization time. The prefix reserve went from 480 to 560 bytes per sensor. |
| A saved setting reverts (display settings) | Yes. `persistDisplaySettings()` took its snapshot before waiting for the file mutex. | The snapshot is now taken inside the mutex. |
| A saved setting reverts (ui.json truncated) | Yes. Every settings file was opened with `"w"`, which truncates, then written in place. | The file is written to a temp file, its size is checked, then it is renamed over the original. ui.json uses one temp file per writer (boot migration, local `/ui`, cloud pull). The same change covers `display.json`, `wifi.json`, `device.json` (receiver identity), `cloud.json`, `wifi-retry.json`, `sound.json`, `orientation.json` and `touch-calibration.json`. |
| Bench view shows activity after a probe goes silent | Partly. `deliverStoredResults()` re-reports every device a scan heard when the scan ends. That counted a packet twice and stamped `lastSeenMs` up to one scan late. It does not continue after the scan. | During that end-of-scan pass only, a packet identical to the one already counted (same wake, counts, battery and status) is skipped. A probe that repeats an unchanged payload while live still counts as live. |
| Slope checkpoint forgets a failed save | Yes. `dirty` was cleared before a `void` save. | `slopeSaveSlot()` returns whether a complete copy is on flash. On failure, `dirty` is set again and the save is retried at the next fold or hourly run. |
| A stale value outlives its freshness | Yes. Staleness depends only on the clock. The render gate ran only on new data, a blink or an open detail view, so a quiet receiver kept showing the last number. | Once a second the loop compares every sensor's stale state and requests a data-only redraw when one changes. |

## Follow-up, 2026-12-12 (`touch-press-v2`, flashed to the main receiver 20:21)

A second outside review found two faults in the changes above:

- **Blank-partition check.** It read only the first 8 KB, so erased superblocks with records still in
  later blocks counted as blank and were formatted. It now reads the whole partition.
- **Backlight test sweep.** Replacing a running radio sweep with another one skipped the cleanup that
  resumes Bluetooth scanning, so collection stayed paused. The radio state is now restored when the
  running sweep is replaced.

Neither path has been exercised on hardware. The touch changes from the same review are in
[DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md](DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md).

## Not changed

- **Partial acknowledgement mismatch.** This can't happen with the current firmware. The receiver
  always sends `historyBatch` with at most 96 rows, under the server's 128-row limit. That batch path
  in `receiver-snapshot` is all-or-nothing and returns 500 on error. The prefix-counting path is only
  used by a request without `historyBatch`. The test `verify_receiver_cloud_recovery.mjs` still checks
  the exact-count acknowledgement.
- **Offline readings dated wrongly across a reboot.** This is real. A row queued in an earlier boot
  is sent with `queuedAgeMs` 0, because millis() from that boot means nothing now. A real fix needs a
  wall-clock or boot-sequence field in the record and backend schema work, so it is deferred. The
  Wi-Fi change above removes the most common cause, the reboot after a router outage.
- **160 ms tap latency and 246 ms full-screen clear.** (Superseded for `-` / `+` on 2026-12-12: they
  now act at the press.) These come from the architecture (shared SPI,
  full repaint on a layout change), not a defect with a local fix.
- **Red pixels on the shared bus.** These need a logic-analyser capture of the TFT and touch chip
  selects to settle.

## Verification

- All the regression scripts pass inside `arduino_display.ps1 -Action compile`.
  `verify_receiver_cloud_recovery.mjs` now asserts the interval-aware stall threshold.
  `verify_slope_rule_cpp.mjs` and the `SlopeLocal.h` host test pass.
- After the flash, `/device` showed:
  - `build` = `reliability-v1`
  - `networkMode` = `station`
  - `historyJournalReady` = true, with 0 storage errors
  - `littleFsMountFailed` = false
  - the journal head equal to its length, so the outbox is draining
- Not exercised on hardware: the router-down boot path, a corrupt-record recovery, a mount failure,
  and a sync interval of 30 min or longer. These paths only compiled and passed static checks.
