@echo off
setlocal
cd /d "%~dp0"

if defined CMAKE (
  set "CM=%CMAKE%"
) else (
  where cmake >nul 2>nul
  if errorlevel 1 (
    echo CMake 3.20+ not found.
    echo Install CMake and add it to PATH, or set CMAKE=C:\path\to\cmake.exe
    exit /b 1
  )
  set "CM=cmake"
)

"%CM%" -S . -B build -A x64
if errorlevel 1 exit /b 1
"%CM%" --build build --config Release --parallel
if errorlevel 1 exit /b 1
echo BUILD OK: %~dp0Voblox.exe
