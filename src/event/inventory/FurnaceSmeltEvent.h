// SPDX-License-Identifier: LGPL-3.0-or-later
// FurnaceSmeltEvent — fired when a furnace finishes cooking and is about
// to move one input into one result stack. Cancelling consumes nothing:
// the input stays and the cook timer restarts.
#pragma once
#include "cursestone/CsExport.h"
#include "InventoryEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::inventory {

class CS_API FurnaceSmeltEvent : public InventoryEvent, public Cancellable {
  public:
    int32_t x = 0, y = 0, z = 0;
    int32_t inputId = 0, inputMeta = 0;
    int32_t resultId = 0, resultMeta = 0, resultCount = 0;

    FurnaceSmeltEvent(std::shared_ptr<cursestone::inventory::Inventory> inventory, int32_t bx,
                      int32_t by, int32_t bz, int32_t iid, int32_t imeta, int32_t rid,
                      int32_t rmeta, int32_t rcount)
        : InventoryEvent(std::move(inventory)), x(bx), y(by), z(bz), inputId(iid),
          inputMeta(imeta), resultId(rid), resultMeta(rmeta), resultCount(rcount) {
    }

    const std::string& eventName() const override {
        static std::string n = "FurnaceSmeltEvent";
        return n;
    }
};

} // namespace cursestone::event::inventory
