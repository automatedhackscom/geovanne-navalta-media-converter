@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title Geo Media Converter 2.0.4 - Release Build
call scripts\msys-env.bat
if errorlevel 1 goto fail
if not exist "%UCRT%\bin\g++.exe" goto missing
if not exist "%UCRT%\bin\cmake.exe" goto missing
if not exist "%UCRT%\bin\ninja.exe" goto missing
echo.
echo Compiler:
"%UCRT%\bin\g++.exe" --version
echo Checking project timestamps against the local Windows clock...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\prepare-build.ps1" -ProjectRoot "%~dp0."
if errorlevel 1 goto fail
echo Configuring C++20 with Qt 6, Ninja and Release optimizations...
echo CMake regeneration loop prevention: enabled.
"%UCRT%\bin\cmake.exe" -S . -B build -G Ninja "-DCMAKE_CXX_COMPILER=%UCRT%/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=%UCRT%/bin/ninja.exe" "-DCMAKE_PREFIX_PATH=%UCRT%" -DCMAKE_BUILD_TYPE=Release -DCMAKE_SUPPRESS_REGENERATION=ON -DGEO_BUILD_GUI=ON -DGEO_BUILD_TESTS=ON
if errorlevel 1 goto fail
"%UCRT%\bin\cmake.exe" --build build --parallel
if errorlevel 1 goto fail
if not exist dist mkdir dist
copy /Y "build\GeoMediaConverter.exe" "dist\GeoMediaConverter.exe" >nul
if errorlevel 1 goto fail
echo Deploying Qt and UCRT64 runtime dependencies...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\deploy.ps1" -Ucrt "%UCRT%" -Dist "%~dp0dist"
if errorlevel 1 goto fail
if not exist dist\tools\ffmpeg mkdir dist\tools\ffmpeg
if exist tools\ffmpeg\ffmpeg.exe copy /Y tools\ffmpeg\ffmpeg.exe dist\tools\ffmpeg\ffmpeg.exe >nul
if exist tools\ffmpeg\ffprobe.exe copy /Y tools\ffmpeg\ffprobe.exe dist\tools\ffmpeg\ffprobe.exe >nul
if exist tools\ffmpeg\LICENSE* copy /Y tools\ffmpeg\LICENSE* dist\tools\ffmpeg\ >nul
echo.
echo Build succeeded: dist\GeoMediaConverter.exe
echo Run run.bat or open the EXE directly.
pause
exit /b 0
:missing
echo Required UCRT64 tools not found. Run setup.bat.
:fail
echo Build or deployment failed. See the messages above.
echo If Ninja reports a dirty manifest, verify Windows date and time settings.
echo The script does not modify MSYS2 dependencies or the Windows system clock.
pause
exit /b 1
