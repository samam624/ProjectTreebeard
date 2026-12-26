param(
  [ValidateSet("compile", "upload", "monitor", "board-list")]
  [string]$Action = "upload",
  [string]$Port = "COM13",
  [string]$Sketch = "DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime",
  [string]$CliPath = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe",
  [switch]$ForceWifiSetup,
  [switch]$IncludeWifiCredentials,
  # Prints every accepted probe reading on the serial port. For diagnosis only; leave it off for a receiver in use.
  [switch]$DebugReadings,
  # Diagnostic builds only. Production stays "none". "error" is enough to surface the esp32
  # core's own log_e lines - notably ssl_client.cpp's `socket error on fd %d, errno: %d`, which
  # carries the real SO_ERROR that NetworkClientSecure otherwise discards when it returns a
  # bare -1 (see DisplayCenter/docs/RECEIVER_CLOUD_UPLOAD_CONNECTION_REFUSED_2026-08-31.md).
  # Builds to its own build path so a diagnostic image never reuses production objects.
  [ValidateSet("none", "error", "warn", "info", "debug", "verbose")]
  [string]$CoreDebugLevel = "none"
)

$ErrorActionPreference = "Stop"

if (!(Test-Path $CliPath)) {
  throw "arduino-cli.exe not found at $CliPath"
}

function Invoke-ArduinoCli {
  param([string[]]$Arguments)
  & $CliPath @Arguments
  if ($LASTEXITCODE -ne 0) {
    throw "arduino-cli failed with exit code $LASTEXITCODE"
  }
}

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$SubsystemRoot = (Resolve-Path (Join-Path $ScriptDir "..")).Path
$RepoRoot = (Resolve-Path (Join-Path $SubsystemRoot "..")).Path

function Resolve-ProjectPath {
  param([string]$Path)

  $Candidates = if ([IO.Path]::IsPathRooted($Path)) {
    @($Path)
  } else {
    @(
      (Join-Path $RepoRoot $Path),
      (Join-Path $SubsystemRoot $Path),
      (Join-Path (Get-Location).Path $Path)
    )
  }

  foreach ($Candidate in $Candidates) {
    if (Test-Path -LiteralPath $Candidate) {
      return (Resolve-Path -LiteralPath $Candidate).Path
    }
  }

  throw "Display sketch not found at '$Path' (checked the repository root, DisplayCenter folder, and current directory)"
}

function Invoke-ReceiverRegressionChecks {
  $NodeCommand = Get-Command node -ErrorAction SilentlyContinue
  $UseBundledElectronNode = $false
  if ($null -ne $NodeCommand) {
    $NodeExecutable = $NodeCommand.Source
  } else {
    # Arduino IDE 2 is Electron-based and includes a full Node runtime. A clean Windows bench
    # machine may have the IDE/toolchain but no separate node.exe on PATH; use the runtime already
    # installed with the IDE instead of weakening or skipping the pre-flash regression gate.
    $NodeExecutable = Join-Path ([Environment]::GetFolderPath("ProgramFiles")) "Arduino IDE\Arduino IDE.exe"
    if (!(Test-Path -LiteralPath $NodeExecutable)) {
      throw "node (or Arduino IDE's bundled Electron/Node runtime) is required to run DisplayCenter receiver regression checks before compile/upload"
    }
    $UseBundledElectronNode = $true
  }

  # Every verify_*.mjs in DisplayCenter/tests, the same ones GitHub runs. There was a list here until 2026-12-25, and five
  # checks that ran on GitHub were missing from it.
  $ReceiverChecks = Join-Path $ScriptDir "..\tests\run_receiver_checks.mjs"
  if (!(Test-Path -LiteralPath $ReceiverChecks)) { throw "Receiver checks not found at '$ReceiverChecks'" }

  $PreviousElectronRunAsNode = $env:ELECTRON_RUN_AS_NODE
  try {
    if ($UseBundledElectronNode) { $env:ELECTRON_RUN_AS_NODE = "1" }
    & $NodeExecutable $ReceiverChecks
    if ($LASTEXITCODE -ne 0) { throw "Receiver checks failed; refusing to compile or flash" }
  } finally {
    if ($null -eq $PreviousElectronRunAsNode) {
      Remove-Item Env:ELECTRON_RUN_AS_NODE -ErrorAction SilentlyContinue
    } else {
      $env:ELECTRON_RUN_AS_NODE = $PreviousElectronRunAsNode
    }
  }
}

# 2026-09-02: PSRAM disabled -> opi. This board is an ESP32-S3-WROOM-1U-N16R8 (user-built,
# confirmed): 16MB flash + 8MB OCTAL PSRAM. PSRAM had never been enabled, so every allocation
# competed for internal RAM only - live telemetry caught minFreeHeapEverBytes at 6,368 bytes
# under load, with one cloud upload measured consuming ~45KB (104,880 -> 59,688). Large
# allocations (ArduinoJson documents, Strings, history payload) can now spill to PSRAM,
# leaving internal RAM for what genuinely needs it. "opi" NOT "enabled": the R8 part is octal;
# the QSPI setting will not boot on this module.
# Verified safe for stored data: this changes the memory map only. FlashSize is deliberately
# left at 4M - raising it to 16M would rewrite the partition table and relocate the LittleFS
# partition, orphaning /cloud.json, /wifi.json, /ui.json and /history-outbox-v1.bin.
# EraseFlash=none does NOT protect against that. Do not change FlashSize without a migration.
# Display uses GPIO 10-16, buzzer 38, LED 2 - no conflict with octal PSRAM's GPIO 33-37.
$Fqbn = "esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,UploadMode=default,CPUFreq=240,FlashMode=qio,FlashSize=4M,PartitionScheme=huge_app,DebugLevel=$CoreDebugLevel,PSRAM=opi,LoopCore=1,EventsCore=1,EraseFlash=none,JTAGAdapter=default,ZigbeeMode=default"
$BuildArgs = @()
$BuildName = if ($ForceWifiSetup) { "display-force-wifi-setup" } else { "display-normal" }
if ($CoreDebugLevel -ne "none") { $BuildName = "$BuildName-debug-$CoreDebugLevel" }
if ($IncludeWifiCredentials) { $BuildName += "-private-wifi" }
$BuildPath = Join-Path $RepoRoot ".arduino-build\$BuildName"

if ($Action -in @("compile", "upload")) {
  $Sketch = Resolve-ProjectPath $Sketch
  # First rebuild the phone page's two headers from DisplayCenter/ui/phone_page: the checks read them, and they are what gets
  # flashed. The other way round, the checks passed on the page from the build before (review of 2026-12-25).
  $Python = Get-Command python -ErrorAction SilentlyContinue
  if ($null -eq $Python) { throw "python is required to build the phone page before compile/upload" }
  & $Python.Source (Join-Path $ScriptDir "build_phone_page.py")
  if ($LASTEXITCODE -ne 0) { throw "build_phone_page.py failed; refusing to compile or flash" }
  Invoke-ReceiverRegressionChecks
  New-Item -ItemType Directory -Force -Path $BuildPath | Out-Null
}

$ExtraDefines = @()
if ($ForceWifiSetup) { $ExtraDefines += "-DTREEBEARD_FORCE_WIFI_SETUP=1" }
if ($IncludeWifiCredentials) { $ExtraDefines += "-DTREEBEARD_INCLUDE_WIFI_CREDENTIALS=1" }
if ($DebugReadings) { $ExtraDefines += "-DTREEBEARD_DEBUG_READINGS=1" }
if ($ExtraDefines.Count -gt 0) {
  $BuildArgs += @("--build-property", ("compiler.cpp.extra_flags=" + ($ExtraDefines -join " ")))
}

switch ($Action) {
  "compile" {
    Invoke-ArduinoCli (@("compile", "--fqbn", $Fqbn, "--build-path", $BuildPath) + $BuildArgs + @($Sketch))
  }
  "upload" {
    Invoke-ArduinoCli (@("compile", "--fqbn", $Fqbn, "--build-path", $BuildPath) + $BuildArgs + @($Sketch))
    Invoke-ArduinoCli @("upload", "-p", $Port, "--fqbn", $Fqbn, "--input-dir", $BuildPath, $Sketch)
  }
  "monitor" {
    # Arduino CLI otherwise defaults both modem-control lines to "on". On this ESP32-S3
    # board those lines drive the auto-program/reset circuit, so merely attaching to or
    # detaching from a read-only serial monitor visibly reboots the receiver. Keep both
    # inactive; upload still performs its own deliberate reset through esptool.
    Invoke-ArduinoCli @("monitor", "-p", $Port, "-c", "baudrate=115200,dtr=off,rts=off")
  }
  "board-list" {
    Invoke-ArduinoCli @("board", "list")
  }
}
