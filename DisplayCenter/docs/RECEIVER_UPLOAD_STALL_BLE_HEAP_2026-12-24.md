# Receiver restarts: uploads starved by the Bluetooth scan's memory (2026-12-24)

Status: fix running on the main receiver since 2026-12-24 09:59 PST (`water-left-local-v2`). The heap result is measured
over 12 minutes. **A long run without a stall restart is still owed.** The parents' receiver has the same build since 12:01 PST;
before it, its lowest free heap ever was 3,996 bytes.

## What happened

The main receiver restarted itself three times: about 16:19 and 23:58 PST on 12-16, and 20:24 on 12-19. Each was the
built-in restart after 30 minutes without a successful upload. The 72 h upload test started 12-15 therefore failed.
No queued readings were dropped.

## Cause

1. The core's BLE library (arduino-esp32 3.3.11, `BLEScan.cpp`) keeps every device it hears, and appends to it on each
   repeat, until the scan session ends. Sessions are 30 s.
2. Measured on the live receiver, 12-24 09:44: free internal heap falls from 67 KB to 38 KB in 28 s, then returns to
   65 KB when the scan stops. `minFreeHeapEverBytes` was 4,632.
3. Every cloud call is skipped below 40,960 bytes free. A skip is not counted as a failure, and retries 15 s later.
   That is half a session, so retries keep landing in the same low part of each scan.

This matches the record. Around the restarts the receiver reported 0 TLS failures and 0 upload failures. The arrival
times of raw sweeps in the cloud (`msv4_raw_sweeps.received_at`) show uploads 20 to 66 minutes apart for hours, for
example 23:27 to 02:36 on 12-16/17 and 08:25 to 13:55 on 12-19.

Measured: the heap drain, the skip rule, the gaps, the zero failure counts. Inferred: that the skips caused these three
restarts, because the receiver did not record the reason. All three fell while the PC it is plugged into was asleep, but
two other nights asleep had none; that link is not explained.

It is not the 2026-10-14 TLS allocation failure ([RECEIVER_TLS_PSRAM_2026-11-10.md](RECEIVER_TLS_PSRAM_2026-11-10.md)).

## Fix

- `serviceBleScanHeap()`, once a second on the cloud task: when free heap is under 49,152 and the session is at least
  5 s old, stop the scan. The scan task then hands over the reports it holds, frees them and starts the next session.
- `/device` `health.bleScanRecycles` counts those early ends.
- `/cloud` `upload.stallRestart.lastErrorBefore` keeps the uploader's last error across a stall restart.

## Result on the main receiver

`/device` and `/cloud` polled about every 3 s, 12 minutes each:

| | Before | After |
|---|---:|---:|
| Samples | 223 | 224 |
| Samples under 40,960 bytes free | 12 | 0 |
| Lowest free heap sampled | 35,560 | 43,648 |
| Lowest free heap since boot | 4,632 | 35,460 |
| Seconds between uploads, after the first | 63 to 64 | 63 to 64 |

The second run started seconds after a reboot; the first ran on a receiver that had been up for hours, so the "since boot"
row does not compare like with like. In 13 minutes 24 sessions were ended early, no upload failed, and no probe wake was
missed. Short dips under 40,960 still happen between samples, during the uploads themselves.

On the parents' receiver, 7 minutes after its flash: 1 of 121 samples under 40,960 (39,764), and one upload skipped for low
heap. The retry went through and uploads stayed 63 to 64 s apart. So the fix does not rule out a skip; it stops them from
repeating.

## Check after the flash

- Free heap stays above 40,960 and `bleScanRecycles` rises.
- Uploads stay about 60 s apart, including overnight, and no stall restart follows.
- Probe packets are not lost to the shorter sessions: compare missed wakes before and after.
