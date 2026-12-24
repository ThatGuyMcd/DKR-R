@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
 echo Install Visual Studio Build Tools with the .NET Desktop Build Tools workload and .NET Framework 4.7.2 targeting pack.
 exit /b 1
)
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD (
 echo MSBuild not found. Install .NET Desktop Build Tools.
 exit /b 1
)
"%MSBUILD%" CMC-Lab.sln /m /p:Configuration=Release
if errorlevel 1 exit /b %errorlevel%
echo Built bin\CMC-Lab.exe. Run Start-CMC-Lab.cmd.
