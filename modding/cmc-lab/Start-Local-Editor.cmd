@echo off
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
 python local_editor.py
) else (
 py -3 local_editor.py
)
pause
