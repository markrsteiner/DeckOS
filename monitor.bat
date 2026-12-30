@echo off
rem Shows the Cardputer's live log over USB (the same lines that go to radio-log.txt).
rem Usage: monitor.bat COM5     Ctrl+C to stop.
cd /d "%~dp0"
set "PORT=%~1"
if "%PORT%"=="" set /p "PORT=COM port (like COM5): "
"%~dp0tools\arduino-cli.exe" --config-file "%~dp0tools\arduino-cli.yaml" monitor -p %PORT% -c baudrate=115200
