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
// InventoryOpenEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "InventoryEvent.h"
#include "../Cancellable.h"
namespace cursestone::event::inventory {

class CS_API InventoryOpenEvent : public InventoryEvent, public Cancellable {
  public:
    cursestone::Player* who;
    InventoryOpenEvent(std::shared_ptr<cursestone::inventory::Inventory> inv, cursestone::Player* p)
        : InventoryEvent(std::move(inv)), who(p) {
    }
    cursestone::Player* getPlayer() {
        return who;
    }
    const std::string& eventName() const override {
        static std::string n = "InventoryOpenEvent";
        return n;
    }
};

} // namespace cursestone::event::inventory
