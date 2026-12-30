# =====================================================================
#  Run self-tests on the real Cardputer over USB (the DeckOS serial test port, DeckOS/serial_commands.h).
#
#  powershell -NoProfile -ExecutionPolicy Bypass -File ralph\tools\device_test.ps1 -Commands "deckos:ping","deckos:mem"
#  Needs a test build ("build.bat test"): the normal one answers only ping and mem.
#  ... -Flash             first flash the newest app-only test build (flash.bat: keeps Wi-Fi, settings, pairing)
#  ... -TimeoutSeconds 90 how long to wait for each command's RESULT line
#  ... -LogFile path      also save every line the device printed
#
#  Prints every line from the device, then one summary line per command: "DEVICE <name> PASS|FAIL <details>".
#  Exit code 0 only if every command answered PASS. Exit 2 when no Cardputer is plugged in.
#  It never toggles DTR/RTS (that resets the chip) and reconnects if the device resets or USB re-enumerates.
# =====================================================================
param(
  [string[]]$Commands = @("deckos:ping"),
  [switch]$Flash,
  [int]$TimeoutSeconds = 60,
  [int]$BootWaitSeconds = 25,
  [string]$LogFile = ""
)
$ErrorActionPreference = "Stop"
# powershell -File passes "a","b" as one string "a,b": split it here
$Commands = @($Commands | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path

function Find-CardputerPort {
  $device = Get-CimInstance Win32_PnPEntity | Where-Object { $_.DeviceID -match 'VID_303A' -and $_.Name -match '\((COM\d+)\)' } | Select-Object -First 1
  if ($device) { return [regex]::Match($device.Name, 'COM\d+').Value }
  return $null
}

$script:port = $null
$script:pending = ""
$script:allLines = New-Object System.Collections.Generic.List[string]

function Open-Cardputer([int]$waitSeconds) {
  $deadline = (Get-Date).AddSeconds($waitSeconds)
  while ((Get-Date) -lt $deadline) {
    $name = Find-CardputerPort
    if ($name) {
      try {
        $serial = New-Object System.IO.Ports.SerialPort $name, 115200
        $serial.DtrEnable = $false; $serial.RtsEnable = $false
        $serial.ReadTimeout = 200; $serial.WriteTimeout = 1000
        $serial.Open()
        $script:port = $serial
        return $true
      } catch { Start-Sleep -Milliseconds 500 }
    } else { Start-Sleep -Milliseconds 500 }
  }
  return $false
}

# Reads what has arrived; returns complete lines. Reconnects if the port went away (device reset).
function Read-Lines {
  $lines = @()
  try {
    if (-not $script:port -or -not $script:port.IsOpen) { throw "closed" }
    $chunk = $script:port.ReadExisting()
  } catch {
    if ($script:port) { try { $script:port.Close() } catch {} }
    $script:port = $null
    [void](Open-Cardputer 15)
    return $lines
  }
  if ($chunk) {
    $script:pending += $chunk
    while ($script:pending.Contains("`n")) {
      $index = $script:pending.IndexOf("`n")
      $line = $script:pending.Substring(0, $index).TrimEnd("`r")
      $script:pending = $script:pending.Substring($index + 1)
      $script:allLines.Add($line)
      Write-Output "  | $line"
      $lines += $line
    }
  }
  return $lines
}

function Send-Line([string]$text) {
  for ($attempt = 0; $attempt -lt 3; $attempt++) {
    try { $script:port.Write("$text`n"); return $true } catch { [void](Open-Cardputer 15) }
  }
  return $false
}

# ---- flash first, if asked
if ($Flash) {
  if (-not (Find-CardputerPort)) { Write-Output "DEVICE flash FAIL no Cardputer on USB"; exit 2 }
  Write-Output "Flashing the newest app-only test build ..."
  & cmd /c "`"$projectRoot\flash.bat`" test nopause" | ForEach-Object { if ($_ -match 'Flashing|Wrote|verified|rror') { Write-Output "  $_" } }
  if ($LASTEXITCODE -ne 0) { Write-Output "DEVICE flash FAIL flash.bat exit $LASTEXITCODE"; exit 1 }
}

if (-not (Open-Cardputer 20)) { Write-Output "DEVICE connect FAIL no Cardputer on USB (plug it in, switch it on)"; exit 2 }
Write-Output "Connected on $($script:port.PortName)"

# ---- after a flash, wait for the boot to finish (the menu polls the test port)
if ($Flash) {
  $bootDeadline = (Get-Date).AddSeconds($BootWaitSeconds)
  $booted = $false
  while ((Get-Date) -lt $bootDeadline -and -not $booted) {
    foreach ($line in (Read-Lines)) { if ($line -match 'BOOT board|I BOOT =====') { $booted = $true } }
    Start-Sleep -Milliseconds 100
  }
  Start-Sleep -Seconds 3   # let the boot sequence reach the menu
  [void](Read-Lines)
}

# ---- run each command and wait for its RESULT line
$allPassed = $true
foreach ($command in $Commands) {
  $name = ($command -replace '^deckos:', '').Trim() -replace ' ', '_'   # same rule as the firmware's currentSerialTestName()
  # the device may still be busy (boot, a screen); ping first so we know it's listening
  if (-not (Send-Line $command)) { Write-Output "DEVICE $name FAIL couldn't send"; $allPassed = $false; continue }
  $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
  $result = $null
  $resent = $false
  while ((Get-Date) -lt $deadline -and -not $result) {
    foreach ($line in (Read-Lines)) {
      # the direct RESULT line, or the same result as it appears in the log ("  196s I TEST ping PASS ...")
      if ($line -match "^RESULT $([regex]::Escape($name)) (PASS|FAIL)(.*)$" -or $line -match "^\s*\d+s [IE] TEST $([regex]::Escape($name)) (PASS|FAIL)(.*)$") { $result = $Matches[1]; $details = $Matches[2].Trim() }
    }
    # if the device reset while we waited (new boot banner), send the command once more after it settles
    if (-not $result -and -not $resent -and ($script:allLines | Select-Object -Last 5 | Where-Object { $_ -match 'I BOOT =====' })) {
      Start-Sleep -Seconds 4; [void](Read-Lines); [void](Send-Line $command); $resent = $true
    }
    Start-Sleep -Milliseconds 100
  }
  if (-not $result) { Write-Output "DEVICE $name FAIL no RESULT line within $TimeoutSeconds s"; $allPassed = $false; continue }
  Write-Output "DEVICE $name $result $details"
  if ($result -ne "PASS") { $allPassed = $false }
}

if ($script:port) { try { $script:port.Close() } catch {} }
if ($LogFile) { $script:allLines | Set-Content -Path $LogFile -Encoding utf8 }
if ($allPassed) { exit 0 } else { exit 1 }
