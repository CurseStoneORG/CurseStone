// SPDX-License-Identifier: LGPL-3.0-or-later
// PluginDisableEvent — fired after a plugin's onDisable hook ran
// (/plugins reload, discard, or server shutdown). Observers only.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include <string>

namespace cursestone::event::plugin {

class CS_API PluginDisableEvent : public Event {
  public:
    std::string name;
    const char* kind = "native";

    PluginDisableEvent(std::string n, const char* k) : name(std::move(n)), kind(k) {
    }

    const std::string& eventName() const override {
        static std::string n = "PluginDisableEvent";
        return n;
    }
};

} // namespace cursestone::event::plugin
