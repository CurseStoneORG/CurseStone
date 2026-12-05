/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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

#include "event/Event.h"
#include "event/Cancellable.h"
#include <string>

namespace cursestone {
namespace entity {
class CS_API Entity;
}
}

namespace cursestone::event::entity {

// Fired when an attacker's Fire Aspect sets a victim on fire. Cancelling
// keeps the victim unburned; listeners may shorten or extend the burn.
class CS_API EntityCombustByEntityEvent : public Event, public Cancellable {
  public:
    cursestone::entity::Entity* combuster = nullptr;
    cursestone::entity::Entity* combustee = nullptr;

    EntityCombustByEntityEvent(cursestone::entity::Entity* combuster,
                               cursestone::entity::Entity* combustee, int seconds,
                               int fireProtectLevel = 0)
        : combuster(combuster), combustee(combustee), duration_(seconds < 0 ? 0 : seconds),
          fire_protect_level_(fireProtectLevel < 0 ? 0 : fireProtectLevel) {
    }

    const std::string& eventName() const override {
        static std::string n = "EntityCombustByEntityEvent";
        return n;
    }

    /**
     * @brief Returns the burn duration the victim would receive.
     *
     * @return The burn duration in seconds.
     */
    int getDuration() const {
        return duration_;
    }

    /**
     * @brief Overrides the burn duration the victim will receive.
     *
     * @param seconds The new burn duration in seconds.
     */
    void setDuration(int seconds) {
        duration_ = seconds < 0 ? 0 : seconds;
    }

    /**
     * @brief Returns the highest Fire Protection level of the victim's
     *        armor for the hit that produced this combustion.
     *
     * @return The Fire Protection level, or 0 when none was present.
     */
    int getFireProtectLevel() const {
        return fire_protect_level_;
    }

  private:
    int duration_ = 0;
    int fire_protect_level_ = 0;
};

} // namespace cursestone::event::entity
