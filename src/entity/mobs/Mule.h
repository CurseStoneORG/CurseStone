/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// Mule — protocol-84 mob id 25 ("mule"). Passive mount mob that hatches from its own creative spawn egg.
#pragma once
#include "cursestone/CsExport.h"
#include "MobType.h"
namespace cursestone::entity::mobs {

/// @brief Registry descriptor for the mule (protocol-84 id 25).
struct CS_API Mule : MobType {
    static constexpr int32_t kId = 25;
    static constexpr const char* kName = "mule";
    static constexpr MobKind kKind = MobKind::Passive;
};

} // namespace cursestone::entity::mobs
