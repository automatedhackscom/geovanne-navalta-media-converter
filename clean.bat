@echo off
setlocal
cd /d "%~dp0"
echo This removes only generated build, build-tests and dist folders within this project.
echo Source, assets, personal files and installed dependencies are preserved.
choice /C YN /N /M "Delete generated build, build-tests and dist folders? [Y/N] "
if errorlevel 2 exit /b 0
if exist "build\" rmdir /s /q "build"
if exist "build-tests\" rmdir /s /q "build-tests"
if exist "dist\" rmdir /s /q "dist"
echo Clean complete.
pause
