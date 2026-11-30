#
# _____                     _____ _
#/  __ \                   /  ___| |
#| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
# \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|
#
# * CurseStone | Open Source Server Software
# *
# * Copyright (C) 2026 CurseStoneORG
# *
# * Developed by CurseStoneORG.
# * Built for an open and extensible Minecraft server ecosystem.
# *
# * Licensed under the GNU Lesser General Public License v3.0 or later.
# * You may study, modify, and redistribute this software under its license.
# *
# * License: https://www.gnu.org/licenses/lgpl-3.0.html
# * Repository: https://github.com/CurseStoneORG/CurseStone
#
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# build.ps1 — the CurseStone portable plugin builder for Windows (F16).
#
# One command, no CMake: compile a native CurseStone plugin (.dll) from
# nothing but this folder — the headers it sits next to are the whole
# dependency. build.bat is the thin shim so any prompt can run it.
#
# Usage:
#   build.ps1 Source.cpp [More.cpp ...] [-o OutputName] [-Lib path\cursestone-sdk.lib]
#   build.ps1 -Hash             print the ABI hash this folder computes
#
# MSVC rules the loader enforces are baked in: /MD Release (the W3 CRT
# gate refuses Debug-built plugins with code 1011), C++20, both SDK
# include dirs, the CURSESTONE_ABI_HASH stamp (the same MD5 the CMake
# build computes — see tools/portable_sdk_check.sh) and a link against
# the shipped import library (lib\cursestone-sdk.lib — auto-detected,
# -Lib overrides). cl.exe is taken from PATH or located through
# vswhere + VsDevCmd, so the script runs from ANY prompt.
param()
$ErrorActionPreference = "Stop"

$root = $PSScriptRoot

function Fail([string]$m) {
    Write-Host "[portable-sdk] error: $m" -ForegroundColor Red
    exit 1
}

if (-not (Test-Path (Join-Path $root "include\cursestone\Plugin.h"))) {
    Fail "this is not an SDK folder: include\cursestone\Plugin.h not found next to build.ps1"
}

# ---- arguments ----
$srcs = @()
$out = ""
$libOverride = ""
$hashOnly = $false
$i = 0
while ($i -lt $args.Count) {
    $a = $args[$i]
    if ($a -eq "-o" -or $a -eq "-Out") {
        if ($i + 1 -ge $args.Count) { Fail "-o needs a value" }
        $out = $args[$i + 1]; $i += 2
    }
    elseif ($a -eq "-Lib") {
        if ($i + 1 -ge $args.Count) { Fail "-Lib needs a value" }
        $libOverride = $args[$i + 1]; $i += 2
    }
    elseif ($a -eq "-Hash") {
        $hashOnly = $true; $i += 1
    }
    else {
        $srcs += $a; $i += 1
    }
}

# ---- the ABI hash, computed exactly like the CMake build stamps it ----
# CMakeLists.txt "ABI hash (F8)": MD5 over every public header — the
# include/cursestone/ facades AND the include/cursestone/core/ mirror —
# sorted by RELATIVE path (byte order, i.e. StringComparer.Ordinal),
# concatenated, MD5'd. The ordinal comparer is what keeps this byte-
# identical with LC_ALL=C sort on the POSIX side and CMake's list(SORT).
function Get-AbiHash {
    $facadeDir = Join-Path $root "include\cursestone"
    $facade = @(Get-ChildItem -LiteralPath $facadeDir -File -Filter "*.h" -ErrorAction SilentlyContinue)
    $core = @()
    $coreDir = Join-Path $root "include\cursestone\core"
    if (Test-Path -LiteralPath $coreDir) {
        $core = @(Get-ChildItem -LiteralPath $coreDir -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -eq ".h" -or $_.Extension -eq ".hpp" })
    }
    $map = @{}
    foreach ($f in ($facade + $core)) {
        $rel = $f.FullName.Substring($root.Length + 1).Replace('\', '/')
        $map[$rel] = $f.FullName
    }
    if ($map.Count -eq 0) { return "" }
    $relList = [string[]]@($map.Keys)
    [System.Array]::Sort($relList, [System.StringComparer]::Ordinal)
    $md5 = [System.Security.Cryptography.MD5]::Create()
    try {
        foreach ($rel in $relList) {
            $b = [System.IO.File]::ReadAllBytes($map[$rel])
            $null = $md5.TransformBlock($b, 0, $b.Length, $null, 0)
        }
        $null = $md5.TransformFinalBlock([byte[]]@(), 0, 0)
        return ([System.BitConverter]::ToString($md5.Hash)).Replace("-", "").ToLowerInvariant()
    }
    finally {
        $md5.Dispose()
    }
}

$hash = Get-AbiHash

if ($hashOnly) {
    if (-not $hash) { Fail "no headers found to hash" }
    Write-Output $hash
    exit 0
}

if ($srcs.Count -eq 0) {
    Fail "no sources given (usage: build.ps1 Source.cpp [-o Name] [-Lib path]; try -Hash)"
}
foreach ($s in $srcs) {
    if (-not (Test-Path $s)) { Fail "missing source: $s" }
}

# ---- compiler: cl.exe from PATH, else located through vswhere ----
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        Fail "cl.exe not found — open a 'x64 Native Tools Command Prompt' or install the Visual Studio C++ toolset"
    }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) {
        Fail "no Visual Studio C++ toolset found (vswhere returned nothing) — install the 'Desktop development with C++' workload"
    }
    $vsdev = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
    $envOut = cmd /s /c "`"$vsdev`" -arch=x64 -no_logo && set"
    foreach ($line in $envOut) {
        if ($line -match '^([^=]+)=(.*)$') {
            [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
        }
    }
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        Fail "VsDevCmd ran but cl.exe is still not on PATH"
    }
}

# ---- import library: the one file a Windows plugin MUST link ----
$libFile = $libOverride
if (-not $libFile) {
    foreach ($cand in @(
        (Join-Path $root "lib\cursestone-sdk.lib"),
        (Join-Path $root "cursestone-sdk.lib"),
        (Join-Path (Split-Path $root -Parent) "cursestone-sdk.lib")
    )) {
        if (Test-Path $cand) { $libFile = $cand; break }
    }
}
if (-not $libFile) {
    Fail "no cursestone-sdk.lib found — a Windows plugin needs the import library (it ships in lib\ of the SDK folder and next to CurseStone.exe in the binary artifact); copy it here or pass -Lib path\cursestone-sdk.lib"
}

# ---- output name: the first source's stem, always .dll ----
if (-not $out) {
    $out = [System.IO.Path]::GetFileNameWithoutExtension($srcs[0])
}
if ([System.IO.Path]::GetExtension($out) -ne ".dll") {
    $out = "$out.dll"
}
$outDir = Split-Path $out -Parent
if ($outDir -and -not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}

# ---- compile: /MD Release (W3 CRT contract), C++20, both include dirs ----
$clArgs = @("/nologo", "/std:c++20", "/EHsc", "/O2", "/MD", "/LD")
$clArgs += "/I" + (Join-Path $root "include")
if (Test-Path (Join-Path $root "include\cursestone\core")) {
    $clArgs += "/I" + (Join-Path $root "include\cursestone\core")
}
if (-not $hash) {
    Write-Host "[portable-sdk] warning: no headers found to hash — building WITHOUT the ABI hash claim (the server accepts it and skips the E1010 validation)" -ForegroundColor Yellow
}
else {
    $clArgs += '/DCURSESTONE_ABI_HASH="' + $hash + '"'
}
foreach ($s in $srcs) { $clArgs += $s }
$clArgs += "/Fe:" + $out
$clArgs += "/link"
$clArgs += "/LIBPATH:" + (Split-Path $libFile -Parent)
$clArgs += (Split-Path $libFile -Leaf)

Write-Host "[portable-sdk] compiler: cl.exe (MSVC)"
Write-Host "[portable-sdk] ABI hash: $hash"
Write-Host "[portable-sdk] building: $out"
& cl @clArgs
if ($LASTEXITCODE -ne 0) {
    Fail "compilation failed (cl exit $LASTEXITCODE)"
}
Write-Host "[portable-sdk] done: $out (drop it into the server's plugins\ folder)"
