/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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

// Forward — forward declarations of the REAL server classes the plugin
// API hands out. The public SDK headers stay light (no core includes);
// a plugin that wants the full class surfaces includes the core headers
// it needs (src/... in-tree, or the installed SDK's headers) and calls
// the CS_API-exported members directly.
#pragma once

namespace cursestone {

class Server;
class Player;
class IPlayer;
class Command;
class CommandMap;
class CommandSender;

namespace world {
class World;
}

namespace entity {
class Entity;
}

namespace block {
class Block;
}

namespace item {
class Item;
}

// CommandMap / Command / CommandSender live directly in cursestone
// (see src/command/CommandMap.h), not in a command sub-namespace.

namespace event {
class Event;
class EventManager;
enum class EventPriority : unsigned char;
}

namespace scheduler {
class ServerScheduler;
}

namespace plugin {
class PluginManager;
}

} // namespace cursestone
