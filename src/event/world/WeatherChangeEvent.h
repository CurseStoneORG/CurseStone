// SPDX-License-Identifier: LGPL-3.0-or-later
// WeatherChangeEvent — fired before a world's weather state moves
// (0 clear / 1 rain / 2 thunder). Cancelling keeps the current weather;
// the rain cycle re-attempts on its next tick.
#pragma once
#include "cursestone/CsExport.h"
#include "WorldEvent.h"
#include "../Cancellable.h"
#include <cstdint>

namespace cursestone::event::world {

class CS_API WeatherChangeEvent : public WorldEvent, public Cancellable {
  public:
    int32_t oldState = 0;
    int32_t newState = 0;

    WeatherChangeEvent(cursestone::world::World* w, int32_t o, int32_t n)
        : WorldEvent(w), oldState(o), newState(n) {
    }

    const std::string& eventName() const override {
        static std::string n = "WeatherChangeEvent";
        return n;
    }
};

} // namespace cursestone::event::world
