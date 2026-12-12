@echo off
rem _____                     _____ _
rem /  __ \                   /  ___| |
rem | /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
rem | |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
rem | \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
rem  \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/
rem
rem * CurseStone | Open Source Server Software
rem *
rem * Copyright (C) 2026 CurseStoneORG
rem *
rem * Developed by CurseStoneORG.
rem * Built for an open and extensible Minecraft server ecosystem.
rem *
rem * Licensed under the GNU Lesser General Public License v3.0 or later.
rem * You may study, modify, and redistribute this software under its license.
rem *
rem * License: https://www.gnu.org/licenses/lgpl-3.0.html
rem * Repository: https://github.com/CurseStoneORG/CurseStone
rem
rem CurseStone server build for Windows (x64, MSVC + Ninja + vcpkg zlib).
rem Mirrors the Windows CI job: split layout (exe + cursestone-sdk.dll
rem side by side) and the C standard at 17 (MSVC has no full C23 yet).
rem Requires Visual Studio 2019 or newer, Ninja (choco install ninja),
rem and vcpkg with the zlib:x64-windows-static-md triplet.
setlocal

rem Locate a Visual Studio dev environment so Ninja can drive cl.exe,
rem unless the script already runs from a developer prompt.
if not defined VCINSTALLDIR (
    for /f "usebackq tokens=*" %%i in (
        `"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`
    ) do set "VSPATH=%%i"
    if not defined VSPATH (
        echo error: no Visual Studio installation found; run from a developer prompt or install VS 2019+. 1>&2
        exit /b 1
    )
    call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
)

rem vcpkg toolchain: the GitHub-hosted runner exports
rem VCPKG_INSTALLATION_ROOT, a local checkout usually sets VCPKG_ROOT.
set "VCPKG_DIR=%VCPKG_INSTALLATION_ROOT%"
if not defined VCPKG_DIR set "VCPKG_DIR=%VCPKG_ROOT%"
if not defined VCPKG_DIR (
    echo error: set VCPKG_ROOT to a vcpkg checkout and install zlib:x64-windows-static-md. 1>&2
    exit /b 1
)
set "VCPKG_TOOLCHAIN=%VCPKG_DIR%\scripts\buildsystems\vcpkg.cmake"
if not exist "%VCPKG_TOOLCHAIN%" (
    echo error: vcpkg toolchain not found at %VCPKG_TOOLCHAIN% 1>&2
    exit /b 1
)
if exist "%VCPKG_DIR%\vcpkg.exe" "%VCPKG_DIR%\vcpkg.exe" install zlib:x64-windows-static-md
if %errorlevel% neq 0 exit /b 1

cmake -B build\windows-release -G Ninja ^
    -DCMAKE_TOOLCHAIN_FILE="%VCPKG_TOOLCHAIN%" ^
    -DVCPKG_TARGET_TRIPLET=x64-windows-static-md ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DCURSESTONE_MONOLITHIC=OFF ^
    -DCMAKE_C_STANDARD=17 ^
    -DCMAKE_CXX_STANDARD=20 || exit /b 1

cmake --build build\windows-release --parallel || exit /b 1
echo Built build\windows-release\CurseStone.exe
endlocal
