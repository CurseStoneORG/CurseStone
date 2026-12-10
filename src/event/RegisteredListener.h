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
// RegisteredListener.h — a single listener subscription to
// a HandlerList (that is, to ONE concrete event type). Stores the
// type-erased callback together with the metadata needed for
// priority-ordered dispatch and for bulk unregistration.
//
// `owner` identifies who registered this callback (usually the
// `this` pointer of an object implementing Listener, but it can be
// any stable address the caller controls. The event system NEVER
// dereferences it: it is only used as a comparison key
// for unregisterOwner()/unlistenAll(), so that when an object is
// destroyed it can clean up all of its subscriptions without leaving
// dangling callbacks pointing at freed memory.
#pragma once
#include "cursestone/CsExport.h"
#include "Event.h"
#include "EventPriority.h"
#include <functional>
#include <cstdint>

namespace cursestone::event {

struct CS_API RegisteredListener {
    uint64_t id = 0;
    void* owner = nullptr;
    EventPriority priority = EventPriority::NORMAL;
    bool ignoreCancelled = false;
    std::function<void(Event&)> callback;
};

} // namespace cursestone::event
