@echo off
rem Shared environment file. Do not SETLOCAL here: caller uses the settings.
if defined MSYS2_ROOT goto check
if exist "D:\msys64\ucrt64\bin\g++.exe" set "MSYS2_ROOT=D:\msys64"
if not defined MSYS2_ROOT if exist "C:\msys64\ucrt64\bin\g++.exe" set "MSYS2_ROOT=C:\msys64"
if not defined MSYS2_ROOT if exist "D:\msys64\usr\bin\bash.exe" set "MSYS2_ROOT=D:\msys64"
if not defined MSYS2_ROOT if exist "C:\msys64\usr\bin\bash.exe" set "MSYS2_ROOT=C:\msys64"
if not defined MSYS2_ROOT (
  echo MSYS2 not found. Install MSYS2 or set MSYS2_ROOT to its directory.
  exit /b 1
)
:check
if not exist "%MSYS2_ROOT%\usr\bin\bash.exe" (
  echo Invalid MSYS2_ROOT: %MSYS2_ROOT%
  exit /b 1
)
set "UCRT=%MSYS2_ROOT%\ucrt64"
set "MSYSTEM=UCRT64"
set "CHERE_INVOKING=1"
set "PATH=%UCRT%\bin;%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
exit /b 0
