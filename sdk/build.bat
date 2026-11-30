@echo off
rem _____                     _____ _
rem/  __ \                   /  ___| |
rem| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
rem \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|
rem
rem * CurseStone | Open Source Server Software
rem *
rem * Copyright (C) 2026 CurseStoneORG
rem * Licensed under the GNU Lesser General Public License v3.0 or later.
rem * License: https://www.gnu.org/licenses/lgpl-3.0.html
rem * Repository: https://github.com/CurseStoneORG/CurseStone
rem
rem build.bat — thin shim over build.ps1 so any Windows prompt can build
rem a plugin with one command (F16):  build.bat MyPlugin.cpp [-o Name]
rem Requires the MSVC toolset on PATH (x64 Native Tools prompt) — or let
rem build.ps1 locate it through vswhere.

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
exit /b %ERRORLEVEL%
