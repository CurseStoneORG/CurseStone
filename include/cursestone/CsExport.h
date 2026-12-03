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

// CsExport — the symbol-visibility contract of the CurseStone SDK.
//
// The whole server core is compiled with -fvisibility=hidden (see the
// cursestone-sdk target in CMakeLists.txt): every symbol stays local to
// libcursestone-sdk unless a declaration is explicitly marked CS_API.
// That is what keeps the exported surface exactly the documented plugin
// API instead of "everything that happened to be public".
//
// Rules:
//   - CS_API goes ONLY on the public SDK surface (the classes and free
//     functions under include/cursestone/ plus the core classes plugins
//     receive pointers to: Server, World, Player, Entity, CommandMap,
//     EventManager, ServerScheduler, PluginManager, registries...).
//   - Internal machinery never gets CS_API; hidden visibility lets the
//     linker drop and inline it freely.
//   - When the core itself is compiled (CURSESTONE_SDK_BUILD defined by
//     the cursestone-sdk target) CS_API expands to an export; when a
//     plugin or the launcher compiles against the installed SDK it
//     expands to an import (MSVC) or stays a default-visibility
//     attribute (GNU: the attribute only matters inside the producing
//     build, it is a no-op on the consumer side).
#pragma once

#if defined(_WIN32)
    #if defined(CURSESTONE_SDK_BUILD)
        /** @brief Building the SDK itself: export the symbol. */
        #define CS_API __declspec(dllexport)
    #else
        /** @brief Compiling against the installed SDK: import the symbol. */
        #define CS_API __declspec(dllimport)
    #endif
#else
    /** @brief GNU/Clang/Android: default visibility escapes the -fvisibility=hidden core. */
    #define CS_API __attribute__((visibility("default")))
#endif

// CS_PLUGIN_EXPORT — the export attribute PLUGINS put on their OWN entry
// symbols (the CS_PLUGIN macro applies it). This is the consumer side of
// CS_API: a plugin builds without CURSESTONE_SDK_BUILD, so CS_API alone
// would expand to dllimport on MSVC, which is the wrong direction for a
// symbol the plugin DEFINES. GNU builds just need default visibility.
#if defined(_WIN32)
    #define CS_PLUGIN_EXPORT __declspec(dllexport)
#else
    #define CS_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

// CS_CRT_FLAGS — the CRT configuration banner of the translation unit
// that stamps a descriptor (W3). The CS_PLUGIN macro writes it into the
// descriptor and the loader refuses a plugin whose banner disagrees
// with the server's BEFORE any plugin code runs.
//
// MSVC's C++ STL layout flips with _ITERATOR_DEBUG_LEVEL (Release /MD =
// 0, Debug /MDd = 2): a Debug-built plugin DLL inside a Release server
// (or the reverse) reads the other side's std::string/std::vector as
// garbage — the exact failure that once aborted the Windows loader and
// turned the descriptor into pure C-ABI. The banner turns that crash
// into an actionable diagnostic (code 1011).
//   "release" — no _DEBUG and _ITERATOR_DEBUG_LEVEL is 0/absent
//   "debug"   — _DEBUG defined or _ITERATOR_DEBUG_LEVEL > 0
// Non-Windows CRTs keep one STL layout for debug and release, so the
// banner is empty there and the loader skips the check entirely.
#if defined(_WIN32)
    #if defined(_DEBUG) || (defined(_ITERATOR_DEBUG_LEVEL) && _ITERATOR_DEBUG_LEVEL > 0)
        #define CS_CRT_FLAGS "debug"
    #else
        #define CS_CRT_FLAGS "release"
    #endif
#else
    #define CS_CRT_FLAGS ""
#endif
