/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source Server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
 */
// SPDX-License-Identifier: LGPL-3.0-or-later

// TestCrtDebug — W3 CRT banner regression plugin.
//
// The descriptor's crtFlags field (CS_CRT_FLAGS) lets the loader refuse
// a plugin built with a different CRT configuration than the server
// BEFORE any plugin code runs. On MSVC this TU is forced to the Debug
// banner (see test/plugin_api/CMakeLists.txt: _DEBUG +
// _ITERATOR_DEBUG_LEVEL=2 inside the otherwise-Release build) — exactly
// the poisoned configuration that once aborted the Windows loader at
// descriptor read time. The Windows CI server (Release) must refuse it
// with the code-1011 diagnostic, and its hooks must never run.
//
// On Linux the banner is empty on both sides (libstdc++ keeps one STL
// layout for debug and release), so the same binary loads and enables —
// the driver asserts the PLATFORM-SPLIT behavior.
#include "cursestone/Plugin.h"

namespace {

class TestCrtDebugPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // This marker MUST appear on Linux (plugin accepted) and MUST
        // NOT appear on Windows (plugin refused before any hook runs).
        getLogger().info("crt-guard: hooks ran (banner=%s)",
                         CS_CRT_FLAGS[0] ? CS_CRT_FLAGS : "none");
        return true;
    }
};

} // namespace

CS_PLUGIN(TestCrtDebugPlugin, "TestCrtDebug", "1.0.0", "CurseStoneCI")
