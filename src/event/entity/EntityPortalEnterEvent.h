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
// EntityPortalEnterEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "EntityEvent.h"
#include "../Cancellable.h"
namespace cursestone {
namespace entity {
class CS_API Entity;
}
}
namespace cursestone::event::entity {
class CS_API EntityPortalEnterEvent : public EntityEvent, public Cancellable {
  public:
    int dimension = 0;

    EntityPortalEnterEvent(cursestone::entity::Entity* e, int dim)
        : EntityEvent(e), dimension(dim) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityPortalEnterEvent";
        return n;
    }
};
} // namespace
