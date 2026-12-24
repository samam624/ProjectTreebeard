# PC software receiver: plan (2026-12-18, NOT STARTED)

Status: **plan only, not implemented.** Saved at the maintainer's request for later.

Goal: let someone without the hardware receiver run the receiver as a program on their PC.
It works while the PC is on and awake.

## Why it is feasible

- Probes only broadcast BLE advertisements. They need nothing back from the receiver for normal
  readings.
- The cloud already does the plant logic: moisture %, WATER NOW (`slope.ts`), water balance,
  region and History, all in `cloud/supabase/functions/receiver-snapshot/`. The Netlify app already
  shows all of it.
- `receiver-bootstrap` registers any client that sends a receiver ID + secret (+ claim code) and
  returns an upload URL and token. A PC program can be one more receiver, the same way the two
  hardware receivers are.
- Windows BLE scanning already works from Python (Bleak/WinRT): `scripts/msv3_fleet_scan.py` and
  `MSV4/scripts/msv4_adv_scan.py` decode MSV3 and MSV4 packets today.

## What the receiver does, and what the PC version needs

| Receiver job | PC version | Effort |
|---|---|---|
| Listen for probe broadcasts | Bleak; reuse the decoders in the two scanners above | Small |
| Turn each broadcast into a reading (`handleProductionAdvertisement` in `Treebeard_ESP32_Display_Runtime.ino`, about 450 lines, plus temperature compensation and autocal state) | Port line for line. There is no PC decoder for MSV2 packets yet | **Main cost** |
| Register with the cloud (`receiver-bootstrap`) | Same request, with its own receiver ID | Small |
| Upload readings in batches, with retry and backoff (`runCloudSnapshotUploader`, lossless history batching) | Plain HTTPS. The ESP32's TLS memory limits don't apply | Small |
| WATER NOW, moisture %, History, plant settings | Nothing new. The cloud and the Netlify app already do these | None |
| Screen, touch, buzzer, quiet hours | Not needed. A tray icon and a notification would replace the buzzer | Optional |
| Local setup page (192.168.4.1) | Mostly covered by the Netlify app | Optional |
| Sending commands to probes (`WaterBeacon.h`, bench identify) | Windows only offers limited control over what a PC broadcasts. Leave out at first | Later, maybe |

## Planned shape

One Python program, packaged as a single .exe that sits in the system tray:

1. Scan with Bleak, reusing the MSV3/MSV4 decoders and porting the MSV2/MSV3 decode path from the
   firmware.
2. Keep the same per-sensor state the firmware keeps (temperature compensation, autocal, history
   queue, observation IDs).
3. Register through `receiver-bootstrap` and post to `receiver-snapshot` in the same snapshot and
   history-batch format as the firmware.
4. No cloud or app changes.

## Build order

1. **Side by side, no upload.** Decode and log readings to CSV next to a running hardware
   receiver. Compare the readings row by row for a day or two. Only parity between the two counts
   as proof.
2. **Upload** under a new receiver ID, then compare the PC's cloud rows with the hardware
   receiver's rows.
3. **Package** as a tray .exe that starts at login, shows status and sends a notification for
   WATER NOW.

## Open questions and risks to settle first

1. **Duplicate readings.** If someone runs a PC receiver and a hardware receiver together, the same
   probe reading arrives through two receivers. Check whether the cloud ignores the second copy
   (uploads carry an observation ID per reading). Otherwise, limit the PC version to people who
   don't have a hardware receiver.
2. **Laptop Bluetooth and sleep.** A laptop's Bluetooth has shorter range than the receiver's
   antenna, and a sleeping PC means missed readings. The gaps would look just like the existing
   all-sensor upload gaps from the receiver's TLS stalls.
3. **Windows merges advertisement data from the same sender.** Bleak merges manufacturer data by
   company ID. MSV4's raw sweep already uses its own UUID because of this
   (see `msv4_adv_scan.py`), and the port must keep that workaround.
4. **Matching the firmware over time.** Any later change to the firmware's decode path must also be
   made in the PC version. Consider sharing test vectors between the firmware and the PC decoder.
