@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem ==================================================================
rem  Flash DeckOS over USB-C.
rem
rem  flash.bat                 newest build, APP ONLY (keeps Wi-Fi, settings,
rem                            the iPhone pairing, saved stations). Finds the
rem                            Cardputer's port by itself.
rem  flash.bat COM3            same, on that port
rem  flash.bat COM3 full       FULL image at 0x0: bootloader + partitions + app.
rem                            ERASES settings, Wi-Fi and pairings. Only needed
rem                            the first time, or if the partition layout changes.
rem  flash.bat test            newest -TEST build (made by "build.bat test").
rem                            Without "test", those are skipped.
rem  Add "nopause" anywhere to skip the pause at the end.
rem  If it can't connect: hold G0, tap reset, let go of G0, try again.
rem ==================================================================
cd /d "%~dp0"
set "PORT="
set "MODE=app"
set "PAUSE_AT_END=1"
set "PICK=/v"
for %%a in (%*) do (
  if /i "%%a"=="full" set "MODE=full"
  if /i "%%a"=="app" set "MODE=app"
  if /i "%%a"=="test" set "PICK="
  if /i "%%a"=="nopause" set "PAUSE_AT_END="
  echo %%a| findstr /r /i "^COM[0-9][0-9]*$" >nul && set "PORT=%%a"
)

rem ---- find the Cardputer (Espressif USB, VID 303A) if no port was given
if not defined PORT (
  for /f "delims=" %%p in ('powershell -NoProfile -Command "$d = Get-CimInstance Win32_PnPEntity | Where-Object { $_.DeviceID -match 'VID_303A' -and $_.Name -match '\((COM\d+)\)' } | Select-Object -First 1; if ($d) { [regex]::Match($d.Name, 'COM\d+').Value }"') do set "PORT=%%p"
)
if not defined PORT ( echo No Cardputer found on USB. Plug it in, or give the port: flash.bat COM3 & goto :fail )

set "ESPTOOL="
for /f "delims=" %%e in ('dir /b /s "%LOCALAPPDATA%\DeckOS-arduino\packages\esp32\tools\esptool.exe" 2^>nul') do if not defined ESPTOOL set "ESPTOOL=%%e"
if not defined ESPTOOL ( echo esptool not found. Run build.bat once first. & goto :fail )

set "BIN="
set "START="
if /i "%MODE%"=="full" (
  for /f "delims=" %%f in ('dir /b /o-d "Firmware\DeckOS-*-merged.bin" 2^>nul ^| findstr /i !PICK! /c:"-TEST-"') do if not defined BIN set "BIN=%%f"
  set "ADDRESS=0x0"
  echo FULL flash: writes DeckOS bootloader, 8MB OTA partitions, and app.
) else (
  for /f "delims=" %%f in ('dir /b /o-d "Firmware\DeckOS-*-app.bin" 2^>nul ^| findstr /i !PICK! /c:"-TEST-"') do if not defined BIN set "BIN=%%f"
  set "ADDRESS=0x10000"
  rem  There are two places for DeckOS, and a Wi-Fi update starts the second one. This writes the first, so the
  rem  small note that says which one starts (0xe000, right after the settings) must point back to it.
  for /f "delims=" %%b in ('dir /b /s "%LOCALAPPDATA%\DeckOS-arduino\packages\esp32\hardware\esp32\boot_app0.bin" 2^>nul') do set "START=%%b"
  if not defined START ( echo boot_app0.bin not found. Run build.bat once first. & goto :fail )
)
if not defined BIN ( echo No firmware found for mode %MODE%. Run build.bat first. & goto :fail )

echo Flashing %BIN% to %PORT% at %ADDRESS% (%MODE%) ...
if defined START (
  "%ESPTOOL%" --chip esp32s3 --port %PORT% --baud 921600 write-flash %ADDRESS% "Firmware\%BIN%" 0xe000 "%START%"
) else (
  "%ESPTOOL%" --chip esp32s3 --port %PORT% --baud 921600 write-flash %ADDRESS% "Firmware\%BIN%"
)
if errorlevel 1 goto :fail
echo Done. The Cardputer restarts on its own.
if defined PAUSE_AT_END pause
exit /b 0
:fail
if defined PAUSE_AT_END pause
exit /b 1
