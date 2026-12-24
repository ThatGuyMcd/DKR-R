@echo off
cd /d "%~dp0"
if not exist "bin\CMC-Lab.exe" (
 echo Native desktop application has not been compiled. Run Build-Windows.cmd first.
 echo Or use Start-Local-Editor.cmd for the separately included local preview editor.
 pause
 exit /b 1
)
where py >nul 2>nul
if errorlevel 1 set "CMC_LAB_PYTHON=python"
start "" "%~dp0bin\CMC-Lab.exe"
