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

// PluginDescriptor — the static metadata the CS_PLUGIN macro stamps
// into a native plugin. It IS the manifest (there is no plugin.yml for
// native plugins); the server reads it right after dlopen, before any
// plugin object exists.
//
// The struct is a pure C-ABI data exchange: it crosses the DLL boundary
// from a plugin built by ANY compiler into the server. Every member is
// a pointer or a POD pair — no C++ STL type, because std::vector and
// std::string layouts flip with CRT configuration and vendor (MSVC
// Debug vs Release, libstdc++ vs libc++), which turned one Debug-built
// Windows plugin into a loader abort. The CS_PLUGIN macro builds the
// PluginStringList payloads; plugin code never assembles them by hand.
//
// Load order: `depend` entries are hard requirements — a plugin whose
// dependency is missing is refused with a diagnostic, and dependencies
// always load first (cycles are refused). `softdepend` and `loadBefore`
// are ordering hints only: when the named plugin exists in plugins/ it
// is ordered around this one, when it does not nothing happens.
//
// Case-insensitive everywhere: names are matched lowercased, like the
// rest of the plugin system.
#pragma once

#include <cstdint>

namespace cs {

/** @brief A NULL-terminated-by-count list of C strings owned by the
 *  plugin's static storage. @p items is NULL when @p count is 0; the
 *  server never mutates or frees it. */
struct PluginStringList {
    const char* const* items;
    uint32_t count;
};

struct PluginDescriptor {
    /** @brief Unique plugin name; NULL/"" falls back to the file stem. */
    const char* name;
    /** @brief Plugin version string (may be ""). */
    const char* version;
    /** @brief Plugin author (may be ""). */
    const char* author;
    /** @brief Server plugin API built against; NULL/"" = this SDK (CURSESTONE_API). */
    const char* api;

    /** @brief Hard dependencies: must exist and load before this plugin. */
    PluginStringList depend;
    /** @brief Soft dependencies: load before this plugin when present. */
    PluginStringList softdepend;
    /** @brief Plugins that must load AFTER this one, when they exist. */
    PluginStringList loadBefore;

    /** @brief MD5 of the SDK headers the plugin was built against
     *  (CURSESTONE_ABI_HASH). NULL/"" = no claim (accepted without the
     *  extra validation); a mismatch refuses the load with a clear
     *  message. Appended LAST so older descriptors stay a prefix. */
    const char* abiHash;

    /** @brief CRT configuration banner of the plugin's translation unit
     *  (CS_CRT_FLAGS: "release" / "debug" on MSVC, "" elsewhere). W3:
     *  the loader refuses a Debug-built plugin against a Release server
     *  (and vice versa) BEFORE any plugin code runs — MSVC's STL layout
     *  flips with _ITERATOR_DEBUG_LEVEL and the mix aborts the process.
     *  APPEND-ONLY contract: this field is READ only when the plugin's
     *  abiHash claim equals this server's hash (i.e. built against this
     *  exact header set), so older, shorter descriptors are never read
     *  past their end. NULL/"" = no claim (accepted). */
    const char* crtFlags;
};

} // namespace cs
