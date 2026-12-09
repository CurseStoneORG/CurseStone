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

// Version — the server plugin API version the SDK publishes to plugins.
//
// Single source for plugin-side code: the CS_PLUGIN macro stamps this
// value into the descriptor's `api` field, and the server compares it
// against its own CURSESTONE_API at load time. Guarded so including the
// core's src/CurseStone.h (same values) never redefines anything.
#pragma once

#ifndef CURSESTONE_API
    /** @brief Server plugin API this SDK is built against, e.g. "2.0.1". */
    #define CURSESTONE_API "2.0.1"
#endif

// The macro stays defined (empty) so external plugin projects that
// reference CURSESTONE_ABI_HASH keep compiling: no ABI hash is computed
// or validated anymore, and an empty value is exactly what the loader
// always accepted as "no claim".
#ifndef CURSESTONE_ABI_HASH
    /** @brief Kept empty for source compatibility; the loader no longer
     *  computes or validates an ABI hash. */
    #define CURSESTONE_ABI_HASH ""
#endif
