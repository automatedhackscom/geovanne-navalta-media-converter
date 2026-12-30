@echo off
setlocal EnableExtensions
cd /d "%~dp0"
call scripts\msys-env.bat
if errorlevel 1 goto fail
if not exist "%UCRT%\bin\g++.exe" goto fail
if not exist "%UCRT%\bin\cmake.exe" goto fail
if not exist "%UCRT%\bin\ninja.exe" goto fail
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\prepare-build.ps1" -ProjectRoot "%~dp0."
if errorlevel 1 goto fail
rem Use a separate build tree and configure on every invocation.
"%UCRT%\bin\cmake.exe" -S . -B build-tests -G Ninja "-DCMAKE_CXX_COMPILER=%UCRT%/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=%UCRT%/bin/ninja.exe" "-DCMAKE_PREFIX_PATH=%UCRT%" -DCMAKE_BUILD_TYPE=Release -DCMAKE_SUPPRESS_REGENERATION=ON -DGEO_BUILD_GUI=OFF -DGEO_BUILD_TESTS=ON
if errorlevel 1 goto fail
"%UCRT%\bin\cmake.exe" --build build-tests --target GeoEngineTests
if errorlevel 1 goto fail
if exist "tools\ffmpeg\ffmpeg.exe" (
  "build-tests\GeoEngineTests.exe" "%~dp0tools\ffmpeg"
) else (
  "build-tests\GeoEngineTests.exe"
)
if errorlevel 1 goto fail
echo Integration tests passed.
pause
exit /b 0
:fail
echo Tests failed or dependencies are missing.
pause
exit /b 1
