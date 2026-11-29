// SPDX-License-Identifier: LGPL-3.0-or-later
// InventoryTransactionEvent — fired when the server accepts a client
// inventory transaction (slot swaps inside windows and the survival
// inventory). Cancelling rejects the transaction and resyncs the sender.
#pragma once
#include "cursestone/CsExport.h"
#include "InventoryEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::inventory {

class CS_API InventoryTransactionEvent : public InventoryEvent, public Cancellable {
  public:
    cursestone::Player* player = nullptr;
    const char* window = "player";    // window the transaction touched
    int32_t slotA = -1, slotB = -1;   // the two slots the client swapped

    InventoryTransactionEvent(cursestone::Player* p,
                              std::shared_ptr<cursestone::inventory::Inventory> inventory,
                              const char* win, int32_t a, int32_t b)
        : InventoryEvent(std::move(inventory)), player(p), window(win), slotA(a), slotB(b) {
    }

    const std::string& eventName() const override {
        static std::string n = "InventoryTransactionEvent";
        return n;
    }
};

} // namespace cursestone::event::inventory
