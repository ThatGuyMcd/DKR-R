@echo off
setlocal
powershell.exe -NoProfile -File "%~dp0Build-Portable.ps1" %*
exit /b %errorlevel%
