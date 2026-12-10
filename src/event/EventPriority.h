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
// EventPriority.h — order in which listeners of the same
// event are called. Lower priorities run first, letting higher ones have the last
// word on the event's outcome.
//
// Call order: LOWEST -> LOW -> NORMAL -> HIGH -> HIGHEST -> MONITOR
//
// MONITOR listeners are meant only for observing the final result:
// they run last, after every other priority had a chance to cancel or modify
// the event, and should not
// alter the event state themselves.
#pragma once
#include <cstdint>

namespace cursestone::event {

enum class EventPriority : uint8_t {
    LOWEST = 0,
    LOW = 1,
    NORMAL = 2,
    HIGH = 3,
    HIGHEST = 4,
    MONITOR = 5,
};

// Number of priority slots — used by HandlerList to size
// its bucket array. Keep in sync with the enum above.
constexpr int kEventPriorityCount = 6;

} // namespace cursestone::event
