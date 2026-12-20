$ErrorActionPreference = 'Stop'

# Rebuild dist\QingShua.exe from C source (pure Win32 + GDI+, no HTML/WebView, no Python).
# Requirements: a MinGW-w64 GCC toolchain (C11, 64-bit, with -lgdiplus) plus windres
# (included in w64devkit) to compile the application icon resource.
# If gcc is not on PATH, set the W64DEVKIT environment variable to the root folder
# of a w64devkit extraction (it must contain bin\gcc.exe and bin\windres.exe).

$root = $PSScriptRoot
Set-Location -LiteralPath $root

$gccExe = $null
$gccCmd = Get-Command gcc -ErrorAction SilentlyContinue
if ($gccCmd) {
    $gccExe = $gccCmd.Source
}
if (-not $gccExe -and $env:W64DEVKIT) {
    $candidate = Join-Path $env:W64DEVKIT 'bin\gcc.exe'
    if (Test-Path -LiteralPath $candidate) { $gccExe = $candidate }
}
if (-not $gccExe) {
    Write-Host '[ERROR] gcc was not found. Add w64devkit\bin to PATH or set W64DEVKIT to its root folder.'
    exit 1
}

$windresExe = Join-Path (Split-Path -Parent $gccExe) 'windres.exe'
if (-not (Test-Path -LiteralPath $windresExe)) {
    $windresCmd = Get-Command windres -ErrorAction SilentlyContinue
    if ($windresCmd) { $windresExe = $windresCmd.Source }
}
if (-not (Test-Path -LiteralPath $windresExe)) {
    Write-Host '[ERROR] windres was not found next to gcc or on PATH. It is needed to embed the app icon.'
    exit 1
}

$buildDir = Join-Path $root 'build'
$resObj = Join-Path $buildDir 'app_res.o'
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $root 'dist') | Out-Null

& $windresExe -I. -Isrc -i src\app.rc -o $resObj
if ($LASTEXITCODE -ne 0) {
    Write-Host '[ERROR] windres failed while compiling src\app.rc.'
    exit $LASTEXITCODE
}

$gccArgs = @(
    '-std=c11', '-O2', '-Wall', '-Wextra',
    '-Wno-unused-parameter', '-Wno-unused-function',
    '-Wno-type-limits', '-Wno-format-truncation',
    '-Isrc', '-Ithird_party\miniz',
    'src\main.c', 'src\common.c', 'src\xlsx.c', 'src\bank.c',
    'src\store.c', 'src\gui.c', 'third_party\miniz\miniz.c',
    'build\app_res.o',
    '-mwindows', '-lgdiplus', '-lcomdlg32', '-lshell32', '-lgdi32', '-luser32',
    '-o', 'dist\QingShua.exe'
)

& $gccExe @gccArgs
$gccExit = $LASTEXITCODE
if ($gccExit -ne 0) {
    Write-Host '[ERROR] gcc failed.'
    exit $gccExit
}

Remove-Item -LiteralPath $resObj -Force -ErrorAction SilentlyContinue
if ((Test-Path -LiteralPath $buildDir) -and -not (Get-ChildItem -LiteralPath $buildDir -Force)) {
    Remove-Item -LiteralPath $buildDir -Force -ErrorAction SilentlyContinue
}

Write-Host 'BUILD OK -> dist\QingShua.exe'