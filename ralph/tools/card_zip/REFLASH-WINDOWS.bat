@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem  Puts DeckOS (back) on a Cardputer over USB. Double-click it. Everything it needs is in this folder.
rem  Without questions:  REFLASH-WINDOWS.bat keep COM5 nopause      ("wipe" instead of "keep" erases everything inside)
cd /d "%~dp0"
set "PORT="
set "MODE="
set "WAIT=1"
for %%a in (%*) do (
  if /i "%%a"=="keep" set "MODE=1"
  if /i "%%a"=="wipe" set "MODE=2"
  if /i "%%a"=="nopause" set "WAIT="
  echo %%a| findstr /r /i "^COM[0-9][0-9]*$" >nul && set "PORT=%%a"
)
set "ASKED=%MODE%"
echo.
echo   DeckOS installer
echo   ----------------
for %%f in (esptool.exe DeckOS-full.bin DeckOS-update.bin start-first.bin) do if not exist "%%f" (
  echo   %%f is missing. Right-click the zip, pick "Extract All", then run this from the new folder.
  goto :fail
)

if not defined PORT (
  set /a FOUND=0
  for /f "delims=" %%p in ('powershell -NoProfile -Command "Get-CimInstance Win32_PnPEntity | Where-Object { $_.DeviceID -match 'VID_303A' -and $_.Name -match '\(COM\d+\)' } | ForEach-Object { [regex]::Match($_.Name, 'COM\d+').Value }"') do ( set /a FOUND+=1 & set "PORT=%%p" & echo   Found one on %%p )
  if !FOUND! EQU 0 (
    echo   No Cardputer found. Switch it on, plug it into this computer with a USB-C cable that carries data, try again.
    echo   Still nothing? Hold the G0 button on its top edge while you plug it in.
    goto :fail
  )
  if !FOUND! GTR 1 (
    echo   More than one device like it is plugged in. Unplug the others and try again.
    goto :fail
  )
)

if not defined MODE (
  echo.
  echo   1  Put DeckOS back and KEEP settings, Wi-Fi and everything saved. Try this first.
  echo   2  Start over: ERASES everything inside the Cardputer. Use it if 1 didn't help, or if something else
  echo      than DeckOS is on it. The SD card isn't touched.
  echo.
  set /p "MODE=  Type 1 or 2, then Enter: "
)
if not "%MODE%"=="1" if not "%MODE%"=="2" ( echo   Nothing was changed. & goto :fail )
if "%MODE%"=="2" if not defined ASKED (
  set "SURE="
  set /p "SURE=  This erases everything inside the Cardputer. Type ERASE to go on: "
  if /i not "!SURE!"=="ERASE" ( echo   Nothing was changed. & goto :fail )
)

echo.
echo   Installing on %PORT%. It takes about half a minute. Leave the cable in.
echo.
if "%MODE%"=="1" (
  "%~dp0esptool.exe" --chip esp32s3 --port %PORT% --baud 921600 write-flash 0x10000 DeckOS-update.bin 0xe000 start-first.bin
) else (
  "%~dp0esptool.exe" --chip esp32s3 --port %PORT% --baud 921600 write-flash 0x0 DeckOS-full.bin
)
if errorlevel 1 (
  echo.
  echo   That didn't work. Unplug it, hold G0 on its top edge, plug it in, let go, and run this again.
  goto :fail
)
echo.
echo   Done. If the screen stays dark, switch the Cardputer off and on.
if defined WAIT pause
exit /b 0
:fail
echo.
if defined WAIT pause
exit /b 1
