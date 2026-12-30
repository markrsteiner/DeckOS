@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem ==================================================================
rem  DeckOS build: compiles the firmware and saves a time-stamped .bin
rem  in the Firmware folder. "build.bat test" makes a -TEST build that a PC can
rem  control over USB (keys, screenshots, log): for testing only, never share it.
rem  First run downloads the tools (~1 GB, 10-20 min).
rem ==================================================================
cd /d "%~dp0"
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
set "TOOLS=%ROOT%\tools"
set "CLI=%TOOLS%\arduino-cli.exe"
set "CONFIG=%TOOLS%\arduino-cli.yaml"
set "DATA=%LOCALAPPDATA%\DeckOS-arduino"
set "KIND="
set "BUILD=%ROOT%\build"
set "EXTRA="
for %%a in (%*) do if /i "%%~a"=="test" (
  set "KIND=-TEST"
  set "BUILD=%ROOT%\build-test"
  set "EXTRA=-DDECKOS_TEST_BUILD "
)
set "NOPAUSE="
for %%a in (%*) do if /i "%%~a"=="nopause" set "NOPAUSE=1"
set "FQBN=esp32:esp32:m5stack_cardputer:PartitionScheme=default_8MB,CDCOnBoot=cdc,FlashSize=8M"

if not exist "%TOOLS%" mkdir "%TOOLS%"

rem ---- 1. arduino-cli (command-line Arduino), downloaded once
if not exist "%CLI%" (
  echo Downloading arduino-cli...
  powershell -NoProfile -ExecutionPolicy Bypass -Command "$ProgressPreference='SilentlyContinue'; Invoke-WebRequest 'https://downloads.arduino.cc/arduino-cli/arduino-cli_1.6.0_Windows_64bit.zip' -OutFile '%TOOLS%\cli.zip'; Expand-Archive -Force '%TOOLS%\cli.zip' '%TOOLS%'; Remove-Item '%TOOLS%\cli.zip'"
  if not exist "%CLI%" ( echo ERROR: could not download arduino-cli. & goto :fail )
)

rem ---- 2. settings file (tools live in %LOCALAPPDATA% to keep paths short)
> "%CONFIG%" echo board_manager:
>>"%CONFIG%" echo   additional_urls: [https://espressif.github.io/arduino-esp32/package_esp32_index.json]
>>"%CONFIG%" echo directories:
>>"%CONFIG%" echo   data: %DATA%
>>"%CONFIG%" echo   downloads: %DATA%\staging
>>"%CONFIG%" echo   user: %ROOT%\sketchbook
>>"%CONFIG%" echo network:
>>"%CONFIG%" echo   connection_timeout: 900s

rem ---- 3. ESP32 board package, exact version DeckOS is built on
if not exist "%DATA%\packages\esp32\hardware\esp32\3.3.7" (
  echo Installing ESP32 board package 3.3.7 ^(big download, first time only^)...
  "%CLI%" --config-file "%CONFIG%" core update-index || goto :fail
  "%CLI%" --config-file "%CONFIG%" core install esp32:esp32@3.3.7 || goto :fail
)

rem ---- 4. M5Stack libraries, exact versions.
set "MISSING="
for %%l in (M5GFX@0.3.0 M5Unified@0.3.0 M5Cardputer@1.1.1) do for /f "tokens=1,2 delims=@" %%a in ("%%l") do (
  findstr /b /c:"version=%%b" "%ROOT%\sketchbook\libraries\%%a\library.properties" >nul 2>nul || set "MISSING=1"
)
if defined MISSING (
  echo Installing M5Stack libraries...
  "%CLI%" --config-file "%CONFIG%" lib update-index || goto :fail
  "%CLI%" --config-file "%CONFIG%" lib install --no-deps M5GFX@0.3.0 M5Unified@0.3.0 M5Cardputer@1.1.1 || goto :fail
)

rem ---- 5. compile. The compiler puts the names of source files into the firmware, with your Windows user name in the
rem      path. This list tells it to shorten the two folders they are in, so a firmware you share doesn't name you.
set "SHORTEN=%TOOLS%\shorten-paths.txt"
powershell -NoProfile -Command "$q=[string][char]34; $lines=foreach($pair in @(($env:DATA,'arduino'),($env:ROOT,'DeckOS'))) { $q+'-ffile-prefix-map='+$pair[0].Replace('\','\\')+'='+$pair[1]+$q }; Set-Content -LiteralPath $env:SHORTEN -Value $lines -Encoding Default" || goto :fail
echo.
echo Compiling DeckOS...
"%CLI%" --config-file "%CONFIG%" compile -b "%FQBN%" --build-property "compiler.cpp.extra_flags=%EXTRA%\"@%SHORTEN%\"" --build-property "compiler.c.extra_flags=\"@%SHORTEN%\"" --build-property "compiler.S.extra_flags=\"@%SHORTEN%\"" --build-path "%BUILD%" "%ROOT%\DeckOS"
if errorlevel 1 goto :fail
powershell -NoProfile -Command "$text=[Text.Encoding]::Default.GetString([IO.File]::ReadAllBytes($env:BUILD+'\DeckOS.ino.bin')); foreach($folder in $env:DATA,$env:ROOT) { if($text.IndexOf($folder,[StringComparison]::OrdinalIgnoreCase) -ge 0) { exit 1 } }"
if errorlevel 1 (
  echo ERROR: the firmware contains the names of your folders. It was not saved.
  goto :fail
)

rem ---- 6. name the file by date and time, e.g. DeckOS-2026-12-21_1230-merged.bin
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HHmm"') do set "STAMP=%%i"
if exist "%ROOT%\DeckOS\gift_private.h" (
  set "STAMP=!STAMP!-PRIVATE"
  echo NOTE: this firmware contains your private gift message. Don't share it.
)
if defined KIND (
  set "STAMP=!STAMP!!KIND!"
  echo NOTE: this is a TEST build. Anyone with a USB cable can control it. Don't share it.
)
if not exist "%ROOT%\Firmware\debug" mkdir "%ROOT%\Firmware\debug"
copy /y "%BUILD%\DeckOS.ino.merged.bin" "%ROOT%\Firmware\DeckOS-!STAMP!-merged.bin" >nul || goto :fail
copy /y "%BUILD%\DeckOS.ino.bin" "%ROOT%\Firmware\DeckOS-!STAMP!-app.bin" >nul || goto :fail
copy /y "%BUILD%\DeckOS.ino.elf" "%ROOT%\Firmware\debug\DeckOS-!STAMP!.elf" >nul
echo.
echo ==================================================================
echo  DONE:  Firmware\DeckOS-!STAMP!-merged.bin
echo  App-only (safe test on another unit): Firmware\DeckOS-!STAMP!-app.bin
echo  (the .elf in Firmware\debug decodes crash addresses for this build)
echo ==================================================================
if not defined NOPAUSE pause
exit /b 0

:fail
echo.
echo BUILD FAILED. Scroll up for the first error.
if not defined NOPAUSE pause
exit /b 1
