// SPDX-License-Identifier: LGPL-3.0-or-later
// BlockFormEvent — a block forming out of world conditions (ice over
// water, snow layer settling, stone forming). No formation system runs
// in this build yet, so nothing in the core fires it; plugins may use it
// as a custom event through the same bus.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::block {

class CS_API BlockFormEvent : public BlockEvent, public Cancellable {
  public:
    int32_t blockId = 0;        // the block forming
    const char* cause = "ice";  // "ice" / "snow" / "stone" / custom

    BlockFormEvent(int32_t x, int32_t y, int32_t z, int32_t id, const char* c)
        : BlockEvent(x, y, z), blockId(id), cause(c) {
    }

    const std::string& eventName() const override {
        static std::string n = "BlockFormEvent";
        return n;
    }
};

} // namespace cursestone::event::block
