@echo off
rem BluntFileBrowser installer. Installs for the current user only (no admin needed).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install.ps1"
pause
