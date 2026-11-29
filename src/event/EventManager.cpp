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
#include "EventManager.h"
#include <vector>

namespace cursestone::event {

EventManager& EventManager::get() {
    static EventManager instance;
    return instance;
}

HandlerList& EventManager::listFor(const std::type_index& idx) {
    std::lock_guard<std::mutex> lk(map_mtx_);
    auto it = lists_.find(idx);
    if (it == lists_.end()) {
        it = lists_.emplace(idx, std::make_unique<HandlerList>()).first;
    }
    return *it->second;
}

HandlerList* EventManager::findList(const std::type_index& idx) const {
    std::lock_guard<std::mutex> lk(map_mtx_);
    auto it = lists_.find(idx);
    return it == lists_.end() ? nullptr : it->second.get();
}

size_t EventManager::unlistenAll(void* owner) {
    if (!owner)
        return 0;
    // Snapshot de los HandlerList* bajo map_mtx_, y luego se llama a
    // unregisterOwner() en cada uno FUERA de ese lock — cada
    // HandlerList has its own mutex, so there is no need
    // mantener map_mtx_ tomado mientras tanto, y evita anidar los dos
    // dominios de lock.
    std::vector<HandlerList*> all;
    {
        std::lock_guard<std::mutex> lk(map_mtx_);
        all.reserve(lists_.size());
        for (auto& kv : lists_)
            all.push_back(kv.second.get());
    }
    size_t total = 0;
    std::vector<std::type_index> emptied;
    {
        std::lock_guard<std::mutex> lk(map_mtx_);
        for (auto& kv : lists_) {
            if (kv.second->unregisterOwner(owner) > 0) {
                total += 1;
                // An emptied list dies here instead of outliving its
                // listeners: plugin-authored event types carry
                // plugin-local typeinfo objects, and a map key pointing
                // at one must not survive the plugin's dlclose.
                if (kv.second->size() == 0)
                    emptied.push_back(kv.first);
            }
        }
        for (const auto& idx : emptied)
            lists_.erase(idx);
    }
    return total;
}

void EventManager::call(Event& event) {
    // typeid(event) resolves the DYNAMIC type (the concrete subclass)
    // because Event is polymorphic (virtual destructor).
    HandlerList* list = findList(std::type_index(typeid(event)));
    if (!list)
        return; // nadie escucha este tipo concreto todavia.
    list->dispatch(event);
}

} // namespace cursestone::event
