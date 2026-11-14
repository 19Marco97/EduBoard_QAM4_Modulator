@echo off
set "PIO=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"

if not exist "%PIO%" (
  echo PlatformIO wurde nicht gefunden: %PIO%
  exit /b 1
)

"%PIO%" run -t uploadfs %*
exit /b %ERRORLEVEL%
