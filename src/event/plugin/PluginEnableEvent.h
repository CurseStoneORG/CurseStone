// SPDX-License-Identifier: LGPL-3.0-or-later
// PluginEnableEvent — fired after a plugin's onEnable hook succeeded
// (every backend: class-based native, legacy C ABI and Lua). Not
// cancellable: the plugin is already live when this runs.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include <string>

namespace cursestone::event::plugin {

class CS_API PluginEnableEvent : public Event {
  public:
    std::string name;
    std::string version;
    const char* kind = "native"; // "native" or "lua"

    PluginEnableEvent(std::string n, std::string v, const char* k)
        : name(std::move(n)), version(std::move(v)), kind(k) {
    }

    const std::string& eventName() const override {
        static std::string n = "PluginEnableEvent";
        return n;
    }
};

} // namespace cursestone::event::plugin
