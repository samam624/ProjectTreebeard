# Builds and flashes the Bluetooth repeater (DisplayCenter/arduino/Treebeard_BLE_Repeater) on an ESP32-S3 board.
#   -Action compile | upload | monitor | board-list      upload and monitor need -Port COMx
# The receiver is an ESP32-S3 too. Its module has 16 MB of flash, so an upload to a 16 MB board is refused unless -Allow16MB.
param(
  [ValidateSet("compile", "upload", "monitor", "board-list")]
  [string]$Action = "compile",
  [string]$Port,
  [int]$LedPin = 35,
  [switch]$Allow16MB,
  [string]$CliPath = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
)

$ErrorActionPreference = "Stop"
if (!(Test-Path $CliPath)) { throw "arduino-cli.exe not found at $CliPath" }

function Invoke-ArduinoCli {
  param([string[]]$Arguments)
  & $CliPath @Arguments
  if ($LASTEXITCODE -ne 0) { throw "arduino-cli failed with exit code $LASTEXITCODE" }
}

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Sketch = Join-Path $RepoRoot "DisplayCenter\arduino\Treebeard_BLE_Repeater"
$BuildPath = Join-Path $RepoRoot ".arduino-build\ble-repeater"
# 4 MB is the smallest flash on these boards, and the image fits any larger one.
$Fqbn = "esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,UploadMode=default,CPUFreq=240,FlashMode=qio,FlashSize=4M,PartitionScheme=huge_app,DebugLevel=none,PSRAM=disabled,LoopCore=1,EventsCore=1,EraseFlash=none,JTAGAdapter=default,ZigbeeMode=default"

if ($Action -in @("upload", "monitor") -and [string]::IsNullOrEmpty($Port)) {
  throw "Give the board's port with -Port COMx. '-Action board-list' shows them; the receiver may be on one too."
}

if ($Action -eq "upload" -and -not $Allow16MB) {
  $EspTool = Get-ChildItem (Join-Path $env:LOCALAPPDATA "Arduino15\packages\esp32\tools\esptool_py") -Recurse -Filter "esptool.exe" -ErrorAction SilentlyContinue |
    Sort-Object FullName | Select-Object -Last 1
  if (!$EspTool) { throw "esptool.exe not found, so the board cannot be told from the receiver. Check the port yourself, then use -Allow16MB." }
  $Info = (& $EspTool.FullName --port $Port flash-id) -join "`n"
  if ($Info -notmatch "Detected flash size:\s*(\d+)MB") { throw "No ESP32-S3 answered on $Port.`n$Info" }
  if ([int]$Matches[1] -ge 16) {
    throw "The board on $Port has $($Matches[1]) MB of flash, like the receiver. Nothing was written. If it really is a repeater board, add -Allow16MB."
  }
}

if ($Action -in @("compile", "upload")) {
  New-Item -ItemType Directory -Force -Path $BuildPath | Out-Null
  Invoke-ArduinoCli @("compile", "--fqbn", $Fqbn, "--build-path", $BuildPath, "--build-property", "compiler.cpp.extra_flags=-DREPEATER_LED_PIN=$LedPin", $Sketch)
}
switch ($Action) {
  "upload" { Invoke-ArduinoCli @("upload", "-p", $Port, "--fqbn", $Fqbn, "--input-dir", $BuildPath, $Sketch) }
  "monitor" { Invoke-ArduinoCli @("monitor", "-p", $Port, "-c", "baudrate=115200") }
  "board-list" { Invoke-ArduinoCli @("board", "list") }
}
