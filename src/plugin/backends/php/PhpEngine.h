/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

 * CurseStone | Open Source server Software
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

// PhpEngine — the single include point for the embedded PHP engine.
// The engine headers drag windows.h in on MSVC, and its VOID and min/max
// macros rewrite the core's own identifiers (DamageCause::VOID, the
// min()/max() accessors): including the engine through this wrapper
// undoes those collisions the moment the headers land.
#pragma once
#include <php.h>

#ifdef VOID
#undef VOID
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
