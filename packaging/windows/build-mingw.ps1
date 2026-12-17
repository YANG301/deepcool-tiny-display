# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [string]$MingwBin,
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
$oldPath = $env:Path
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$oldTmpDir = $env:TMPDIR
Push-Location -LiteralPath (Join-Path $PSScriptRoot '..\..')
try {
    if ($MingwBin) {
        $env:Path = (Resolve-Path -LiteralPath $MingwBin).Path + ';' + $oldPath
    }
    $buildDir = (New-Item -ItemType Directory -Path build -Force).FullName
    $env:TEMP = $env:TMP = $env:TMPDIR = $buildDir

    $make = Get-Command mingw32-make.exe,make.exe -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($make) {
        $target = if ($Test) { 'test' } else { 'mingw' }
        & $make.Source 'OS=Windows_NT' 'CC=gcc' $target
        if ($LASTEXITCODE -ne 0) { throw "MinGW build or test failed ($LASTEXITCODE)." }
    } else {
        # Fallback direct build when GNU Make is not installed.
        $gcc = (Get-Command gcc.exe -CommandType Application -ErrorAction Stop).Source
        $windres = (Get-Command windres.exe -CommandType Application -ErrorAction Stop).Source
        $core = (Get-ChildItem -LiteralPath 'src\core' -Filter '*.c' | Sort-Object Name).FullName
        $win = (Get-ChildItem -LiteralPath 'src\win32' -Filter '*.c' | Sort-Object Name).FullName
        $common = @('-std=c99', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-Isrc/core')

        & $windres '-I' '.' '-i' 'src\win32\app.rc' '-O' 'coff' '-o' 'build\app.res'
        if ($LASTEXITCODE -ne 0) { throw "windres failed ($LASTEXITCODE)." }

        & $gcc @common '-Os' '-ffreestanding' '-fno-stack-protector' '-fno-ident' '-nostdlib' `
            '-mwindows' '-s' '-Wl,--entry,EntryPoint,--no-insert-timestamp' `
            @win @core 'build\app.res' '-lkernel32' '-lcfgmgr32' '-lhid' `
            '-o' 'build\deepcool-tiny-display.exe'
        if ($LASTEXITCODE -ne 0) { throw "gcc build failed ($LASTEXITCODE)." }

        if ($Test) {
            & $gcc @common '-Os' 'tests\test_core.c' @core '-o' 'build\test_core.exe'
            if ($LASTEXITCODE -ne 0) { throw "test_core build failed ($LASTEXITCODE)." }
            & '.\build\test_core.exe'
            if ($LASTEXITCODE -ne 0) { throw "test_core failed ($LASTEXITCODE)." }
            & '.\build\deepcool-tiny-display.exe' '--self-test'
            if ($LASTEXITCODE -ne 0) { throw "self-test failed ($LASTEXITCODE)." }
        }
    }

    $exe = Get-Item -LiteralPath 'build\deepcool-tiny-display.exe'
    Write-Output "$($exe.FullName) ($($exe.Length) bytes)"
} finally {
    $env:Path = $oldPath
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
    $env:TMPDIR = $oldTmpDir
    Pop-Location
}
