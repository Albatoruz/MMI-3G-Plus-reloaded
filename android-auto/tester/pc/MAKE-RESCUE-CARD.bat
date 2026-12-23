@echo off
rem Double-click: makes an SD card a ready App connect rescue card. See README.txt
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make-rescue-card.ps1" %*
set r=%errorlevel%
if "%~1"=="" pause
exit /b %r%
