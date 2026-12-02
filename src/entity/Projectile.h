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
#include "Entity.h"
namespace cursestone::entity {
class CS_API Projectile : public Entity {
  public:
    using Entity::Entity;
    void setDamage(float d) {
        damage_ = d;
    }
    float damage() const {
        return damage_;
    }
    void setShooter(int64_t id) {
        shooter_id_ = id;
    }
    int64_t shooter() const {
        return shooter_id_;
    }

    // Extension point for plugin projectiles: the core calls this when
    // the projectile lands on an entity. The base answer is a no-op.
    virtual void onEntityHit(Entity& target);

  protected:
    float damage_ = 0.0f;
    int64_t shooter_id_ = 0;
};
} // namespace
