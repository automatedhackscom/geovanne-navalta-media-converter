@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title Geo Media Converter 2.0.4 - Setup
call scripts\msys-env.bat
if errorlevel 1 goto fail
echo.
echo Existing MSYS2 installation: %MSYS2_ROOT%
echo This setup uses UCRT64 and native C++20. Python is NOT required.
echo.
echo It can install missing Qt 6, CMake, Ninja and GCC through pacman.
echo Existing G++ will not be explicitly upgraded if it is present.
choice /C YN /N /M "Install missing build dependencies? [Y/N] "
if errorlevel 2 goto ffmpeg
if not exist "%UCRT%\bin\g++.exe" (
  "%MSYS2_ROOT%\usr\bin\bash.exe" -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc"
  if errorlevel 1 goto fail
)
"%MSYS2_ROOT%\usr\bin\bash.exe" -lc "pacman -S --needed mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base"
if errorlevel 1 goto fail
:ffmpeg
echo.
echo Optional: install a full FFmpeg build using WinGet.
echo If FFmpeg is already installed, choose N.
where winget >nul 2>&1
if errorlevel 1 goto done
choice /C YN /N /M "Install FFmpeg with WinGet (Gyan.FFmpeg)? [Y/N] "
if errorlevel 2 goto done
winget install --id Gyan.FFmpeg --exact --source winget --accept-source-agreements --accept-package-agreements
if errorlevel 1 echo Review the FFmpeg installer output or provide your own FFmpeg bin folder.
:done
echo.
echo Setup complete. Run build.bat, then run.bat.
echo If FFmpeg was installed just now, reopen the terminal if necessary.
pause
exit /b 0
:fail
echo Setup stopped. Check MSYS2 and pacman messages above.
echo If package databases are stale, update MSYS2 using its normal documented process before retrying.
pause
exit /b 1
