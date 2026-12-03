// SPDX-License-Identifier: LGPL-3.0-or-later
// FurnaceBurnEvent — fired when a furnace is about to ignite a fuel
// stack (burn_time_ was empty and the fuel is consumable). Cancelling
// keeps the furnace unlit this tick; the fuel stays in its slot.
#pragma once
#include "cursestone/CsExport.h"
#include "InventoryEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::inventory {

class CS_API FurnaceBurnEvent : public InventoryEvent, public Cancellable {
  public:
    int32_t x = 0, y = 0, z = 0; // furnace block position
    int32_t fuelId = 0;
    int32_t burnTicks = 0;       // what the fuel would provide

    FurnaceBurnEvent(std::shared_ptr<cursestone::inventory::Inventory> inventory, int32_t bx,
                     int32_t by, int32_t bz, int32_t fid, int32_t ticks)
        : InventoryEvent(std::move(inventory)), x(bx), y(by), z(bz), fuelId(fid),
          burnTicks(ticks) {
    }

    const std::string& eventName() const override {
        static std::string n = "FurnaceBurnEvent";
        return n;
    }
};

} // namespace cursestone::event::inventory
