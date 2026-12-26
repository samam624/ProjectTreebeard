# Receiver modules

What each part of the receiver's firmware does. The sketch,
[`Treebeard_ESP32_Display_Runtime.ino`](../arduino/Treebeard_ESP32_Display_Runtime/Treebeard_ESP32_Display_Runtime.ino), keeps only the build settings, the list of
modules, `setup()` and `loop()`, plus a bare start-up mode for testing a new board.

## Probes

| Module | Owns |
| --- | --- |
| [`ble/ProbePacket`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ProbePacket.h) | What each generation of probe sends |
| [`ble/PacketDecoder`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/PacketDecoder.h) | Bytes in, reading out. Runs on the PC in [its test](../tests/verify_packet_decoder.mjs) |
| [`ble/ReadingCalibration`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ReadingCalibration.h) | Turning a reading into moisture and battery percent |
| [`ble/BleReceiver`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/BleReceiver.h) | Scanning, dropping duplicates, storing what was heard |
| [`ble/BleScanFlush`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/BleScanFlush.h) | Handing over the reports a scan still holds when it ends |
| [`ble/Beacons`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/Beacons.h) | Sending the watering state back to the probes, bench commands, the signal-strength beacon |
| [`ble/WaterBeacon`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/WaterBeacon.h) | What that watering message looks like; the probes read the same layout |
| [`ble/BenchProbes`](../arduino/Treebeard_ESP32_Display_Runtime/src/ble/BenchProbes.h) | Boards on a bench: shown on the Bench page, never a plant's record |
| [`SensorStore`](../arduino/Treebeard_ESP32_Display_Runtime/src/SensorStore.h) | The latest reading of each probe, and when it is too old to show |
| [`TemperatureCompensation`](../arduino/Treebeard_ESP32_Display_Runtime/src/TemperatureCompensation.h) | The MSV3 probes' learned temperature correction |

## Watering

| Module | Owns |
| --- | --- |
| [`watering/Msv4Soil`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/Msv4Soil.h) | One hour of an MSV4 probe's readings, and whether it is in soil or air |
| [`watering/WaterLeft`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h) | Watering detection and water left |
| [`watering/WaterTimer`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterTimer.h) | The days timer |
| [`watering/SlopeLocal`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/SlopeLocal.h) | The hourly record behind both, kept across restarts |
| [`watering/WaterVerdict`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterVerdict.h) | The one answer: water now, overdue or neither |
| [`watering/CardAnswer`](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/CardAnswer.h) | Which answer a card shows, the cloud's or the receiver's own |

## Screen and sound

| Module | Owns |
| --- | --- |
| [`display/Panel`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/Panel.h) | The panel's pins, colors, rotation and text |
| [`display/CardSlots`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/CardSlots.h) | One slot per card: what it shows and what is already painted |
| [`display/CardRenderer`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/CardRenderer.h) | Laying the cards out and repainting only what changed |
| [`display/CardUi`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/CardUi.h) | The one painter behind every card. Runs on the PC in [its test](../tests/verify_display_card_layout.mjs) |
| [`display/DisplaySettings`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/DisplaySettings.h) | Brightness and screen on/off |
| [`display/BacklightTest`](../arduino/Treebeard_ESP32_Display_Runtime/src/display/BacklightTest.h) | A bench tool for the stripes on a dimmed screen |
| [`touch/TouchState`](../arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchState.h) | The touch timing rules and what the current touch is doing |
| [`touch/TouchCalibration`](../arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchCalibration.h) | Turning a raw touch into a place on the screen |
| [`touch/TouchInput`](../arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchInput.h) | Taps and holds, and what they do |
| [`touch/BrightnessWindow`](../arduino/Treebeard_ESP32_Display_Runtime/src/touch/BrightnessWindow.h) | The window a hold opens |
| [`SoundController`](../arduino/Treebeard_ESP32_Display_Runtime/src/SoundController.h) | The buzzer, its settings and the hourly reminder |
| [`LiveClock`](../arduino/Treebeard_ESP32_Display_Runtime/src/LiveClock.h) | The time across restarts |
| [`QuietHours`](../arduino/Treebeard_ESP32_Display_Runtime/src/QuietHours.h) | When the receiver is silent and the probes' LEDs stay dark |

## Cloud

| Module | Owns |
| --- | --- |
| [`HistoryStore`](../arduino/Treebeard_ESP32_Display_Runtime/src/HistoryStore.h) | Every reading, kept until the cloud has it |
| [`cloud/CloudState`](../arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudState.h) | The timing and what the last attempts did |
| [`cloud/CloudSettings`](../arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudSettings.h) | The saved address and key |
| [`cloud/SnapshotJson`](../arduino/Treebeard_ESP32_Display_Runtime/src/cloud/SnapshotJson.h) | What an upload says |
| [`cloud/CloudClient`](../arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudClient.h) | Sign-up, settings from the cloud, uploads, recovery |

## Network and settings

| Module | Owns |
| --- | --- |
| [`wifi/WifiSettings`](../arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiSettings.h) | The saved home network |
| [`wifi/WifiConnection`](../arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiConnection.h) | Joining at start-up, the setup hotspot, reconnecting |
| [`wifi/WifiScreens`](../arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiScreens.h) | The setup screens on the panel |
| [`web/LocalWebServer`](../arduino/Treebeard_ESP32_Display_Runtime/src/web/LocalWebServer.h) | The phone page, setup, and every address the receiver answers |
| [`web/StatusJson`](../arduino/Treebeard_ESP32_Display_Runtime/src/web/StatusJson.h) | What the page and the tools read: `/data`, `/device`, `/claim` |
| [`UiConfig`](../arduino/Treebeard_ESP32_Display_Runtime/src/UiConfig.h) | The title, layout and cards (`/ui.json`), and what the watering rules need to know about each card |
| [`DeviceIdentity`](../arduino/Treebeard_ESP32_Display_Runtime/src/DeviceIdentity.h) | This receiver's id and claim code |
| [`Storage`](../arduino/Treebeard_ESP32_Display_Runtime/src/Storage.h) | The settings files, written so a power cut cannot spoil them |
| [`BootDiagnostics`](../arduino/Treebeard_ESP32_Display_Runtime/src/BootDiagnostics.h) | Why it last restarted, the start-up watchdog, the lowest memory seen |
| [`SerialCommands`](../arduino/Treebeard_ESP32_Display_Runtime/src/SerialCommands.h) | Commands typed on the USB port |

The art, the fonts and the phone page are the other headers in the sketch folder. The phone page is built from
[ui/phone_page](../ui/phone_page/README.md).

## Adding or changing a module

- Modules are headers under `src/`, the only place where the Arduino build looks inside subfolders. The sketch includes them in one
  fixed order, and each can use only what comes before it. If a module needs a function from further down, write that function's
  declaration near the top of the module, as `cloud/CloudSettings.h` does.
- `node DisplayCenter/tests/run_receiver_checks.mjs` runs every `verify_*.mjs` in [tests/](../tests/). `arduino_display.ps1` does the same
  before each compile and upload, and GitHub on each push, so a new check only has to be put in that folder.
- Tests read the sketch with its modules put back in, through [`sketch.mjs`](../tests/sketch.mjs), so moving code between modules does
  not break them.
- To move code without changing it, compile before and after and compare the two function by function. The 2026-12-25 split was
  checked that way: 1,835 functions and variables, none different apart from the order in which variables are set up at the start. The
  packet reader was rewritten in its own commit and has its own test.
