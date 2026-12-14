/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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

#pragma once
#include "cursestone/CsExport.h"

// Standard C++ headers.
#include <cstddef>
#include <cstdint>
#include <string>
#include <memory>
#include <vector>
#include <unordered_map>
#include <map>
#include <set>
#include <optional>
#include <functional>
#include <atomic>
#include <mutex>
#include <chrono>

// Pure-C math headers (global scope; C++ wrappers would break otherwise).
#include "math/Vector2.h"
#include "math/Vector3.h"
#include "math/AxisAlignedBB.h"

// The two version constants of the tree. CURSESTONE_VERSION is the
// CurseStone release version: it moves with every software change and is
// what the identity surfaces (/version, boot banner, logs, crash dumps)
// report. CURSESTONE_API is the plugin API version: it only moves when the
// plugin-facing surface changes (SDK headers, C API table, Lua bindings),
// so plugins built against an older API keep loading across releases that
// do not touch it. CMake derives the project version from CURSESTONE_VERSION.
#define CURSESTONE_VERSION "2.0.2"
#define CURSESTONE_API "2.0.1"
#define CURSESTONE_NAME "CurseStone"

// Minecraft compatibility.
#define MINECRAFT_VERSION "1.1.x"
#define PROTOCOL_VERSION 113

// Server tick configuration.
#define CURSESTONE_TICK_RATE 20 // Ticks per second (server tick loop).
#define CURSESTONE_TICK_MS 50   // Milliseconds per tick.

namespace cursestone {

// Common forward declarations to break circular dependencies.
class CS_API Server;
class CS_API Player;
class CS_API IPlayer;
class CS_API Block;
class CS_API Item;
class CS_API Entity;
class CS_API Network;
class CS_API CommandMap;
class CS_API ServerScheduler;
class CS_API MainLogger;

// World namespace.
namespace world {
class CS_API World;
class CS_API Position;
class CS_API Location;
}

// Alias for legacy code referencing cursestone::World without the
// world:: qualifier. Both refer to cursestone::world::World.
using World = world::World;

// Block namespace.
namespace block {
class CS_API Block;
}

// Item namespace.
namespace item {
class CS_API Item;
}

// Entity namespace.
namespace entity {
class CS_API Entity;
}

// Network namespace.
namespace network {
class CS_API Network;
class CS_API RakLibInterface;
class CS_API SourceInterface;

namespace protocol {
class CS_API DataPacket;
class CS_API BatchPacket;
}
}

// Inventory namespace.
namespace inventory {
class CS_API Inventory;
class CS_API PlayerInventory;
}

// Tile namespace.
namespace tile {
class CS_API Tile;
}

// NBT namespace.
namespace nbt {
class CS_API NBT;

namespace tag {
class CS_API Tag;
class CS_API CompoundTag;
}
}

// Math namespace.
namespace math {
// C++ namespace aliases for the C struct types defined in the
// global-scope headers above.
using Vector2 = ::mcp_vector2_t;
using Vector3 = ::mcp_vector3_t;
using AxisAlignedBB = ::mcp_aabb_t;
}

// Utilities namespace.
namespace utils {
class CS_API BinaryStream;
class CS_API Config;
class CS_API MainLogger;
class CS_API UUID;
}

// Scheduler namespace.
namespace scheduler {
class CS_API ServerScheduler;
class CS_API Task;
class CS_API AsyncTask;
}

// Permission namespace.
namespace permission {
class CS_API Permission;
class CS_API Permissible;
}

// Command namespace.
namespace command {
class CS_API Command;
class CS_API CommandSender;
class CS_API CommandMap;
}

// Event namespace.
namespace event {
class CS_API Event;
class CS_API HandlerList;
}

} // namespace cursestone