// SPDX-License-Identifier: LGPL-3.0-or-later
// InventoryPickupItemEvent — fired when a dropped-item entity enters a
// player's pickup volume, before the stack moves into the inventory.
// Cancelling leaves the drop on the ground (its pickup delay re-arms).
#pragma once
#include "cursestone/CsExport.h"
#include "InventoryEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::inventory {

class CS_API InventoryPickupItemEvent : public InventoryEvent, public Cancellable {
  public:
    cursestone::Player* player = nullptr;
    int64_t itemEid = 0;
    int32_t itemId = 0, itemMeta = 0, itemCount = 0;

    InventoryPickupItemEvent(cursestone::Player* p,
                             std::shared_ptr<cursestone::inventory::Inventory> inventory,
                             int64_t eid, int32_t id, int32_t meta, int32_t count)
        : InventoryEvent(std::move(inventory)), player(p), itemEid(eid), itemId(id),
          itemMeta(meta), itemCount(count) {
    }

    const std::string& eventName() const override {
        static std::string n = "InventoryPickupItemEvent";
        return n;
    }
};

} // namespace cursestone::event::inventory
