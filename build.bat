@echo off
setlocal
cd /d "%~dp0"

rem Rebuild dist\QingShua.exe from C source (pure Win32 + GDI+, no HTML/WebView, no Python).
rem Requirements: a MinGW-w64 GCC toolchain (C11, 64-bit, with gdiplus) and windres (for the icon).
rem If gcc is not on PATH, set W64DEVKIT to the root folder of w64devkit.

set "GCC=gcc"
if defined W64DEVKIT if exist "%W64DEVKIT%\bin\gcc.exe" set "GCC=%W64DEVKIT%\bin\gcc.exe"
"%GCC%" --version >nul 2>nul
if errorlevel 1 (
  echo [ERROR] gcc was not found. Add w64devkit\bin to PATH or set W64DEVKIT to its root folder.
  exit /b 1
)

set "WINDIRES=windres"
for %%I in ("%GCC%") do if exist "%%~dpIwindres.exe" set "WINDIRES=%%~dpIwindres.exe"
"%WINDIRES%" --version >nul 2>nul
if errorlevel 1 (
  echo [ERROR] windres was not found next to gcc or on PATH. It is needed to embed the app icon.
  exit /b 1
)

if not exist dist mkdir dist
if not exist build mkdir build

"%WINDIRES%" -I. -Isrc -i src\app.rc -o build\app_res.o
if errorlevel 1 (
  echo [ERROR] windres failed while compiling src\app.rc.
  exit /b 1
)

"%GCC%" -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-type-limits -Wno-format-truncation -Isrc -Ithird_party\miniz src\main.c src\common.c src\xlsx.c src\bank.c src\store.c src\gui.c third_party\miniz\miniz.c build\app_res.o -mwindows -lgdiplus -lcomdlg32 -lshell32 -lgdi32 -luser32 -o dist\QingShua.exe
if errorlevel 1 (
  echo [ERROR] gcc failed.
  exit /b 1
)

del /q build\app_res.o >nul 2>nul
rmdir build >nul 2>nul

echo BUILD OK -^> dist\QingShua.exe
endlocal