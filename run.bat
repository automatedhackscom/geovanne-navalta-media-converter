@echo off
setlocal
cd /d "%~dp0"
if not exist "dist\GeoMediaConverter.exe" (
  echo Release executable has not been built.
  echo Run setup.bat if required, then build.bat.
  pause
  exit /b 1
)
set "PATH=%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
start "" "%~dp0dist\GeoMediaConverter.exe"
