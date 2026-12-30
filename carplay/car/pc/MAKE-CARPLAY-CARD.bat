@echo off
rem Double-click: makes an SD card a ready CarPlay test card. See README.txt
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make-carplay-card.ps1" %*
set r=%errorlevel%
if "%~1"=="" pause
exit /b %r%
