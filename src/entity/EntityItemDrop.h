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
class CS_API EntityItemDrop : public Projectile {
  public:
    using Projectile::Projectile;
    EntityItemDrop(int64_t rid, std::shared_ptr<World> l) : Projectile(rid, std::move(l)) {
        setNetworkId(1);
    }
    std::string name() const {
        return "Item Drop";
    }

    // ---- Dropped-item payload (F10) ----
    // The stack this drop carries; the item-entity spawn wire reads it.
    uint16_t itemId() const {
        return item_id_;
    }
    uint8_t itemMeta() const {
        return item_meta_;
    }
    int itemCount() const {
        return item_count_;
    }
    void setItem(uint16_t id, uint8_t meta, int count) {
        item_id_ = id;
        item_meta_ = meta;
        item_count_ = count;
    }
    // Ticks before players may pick the drop up (vanilla default 10).
    int pickupDelay() const {
        return pickup_delay_;
    }
    void setPickupDelay(int ticks) {
        pickup_delay_ = ticks;
    }

    // Declared out-of-line so the SDK ships one vtable/typeinfo pair for
    // the class: external plugins subclass EntityItemDrop and cast back
    // across the boundary.
    virtual const char* entityKind() const;

  protected:
    uint16_t item_id_ = 0;
    uint8_t item_meta_ = 0;
    int item_count_ = 1;
    int pickup_delay_ = 10;
};
} // namespace
