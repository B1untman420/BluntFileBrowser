@echo off
rem Removes BluntFileBrowser and restores Windows File Explorer.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Uninstall.ps1"
pause
