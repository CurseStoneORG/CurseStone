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
#pragma once
#include "cursestone/CsExport.h"
#include "Projectile.h"
#include <string>
namespace cursestone::entity {
class CS_API EntityFallingSand : public Projectile {
  public:
    using Projectile::Projectile;
    // Protocol 84 FallingSand network type (the reference server FallingSand
    // NETWORK_ID = 66; the old value 10 is the chicken type).
    EntityFallingSand(int64_t rid, std::shared_ptr<World> l) : Projectile(rid, std::move(l)) {
        setNetworkId(66);
    }
    std::string name() const {
        return "Falling Sand";
    }
};
} // namespace
