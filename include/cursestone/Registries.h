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

// Registries — the register() surface plugins use to ADD things the
// software does not ship: entity types, items, blocks, recipes,
// generators and effects.
//
// Everything registered here is CONSULTED by the core: EntityTypes
// lookups resolve plugin types (spawnMob by id or name), the generator
// registry feeds Server::loadWorld, CraftingManager matches plugin
// recipes, and Item::get / Block::get see plugin registrations.
//
// Ownership: every call takes the registering Plugin*; entity types,
// effects and generators are unregistered automatically when the plugin
// is disabled (/plugins reload or shutdown). Item and block ids are
// flyweight-indexed and survive the plugin (first-match wins on reload).
#pragma once

#include "CsExport.h"
#include "Forward.h"
#include "Plugin.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cursestone {
namespace block {
class Block;
}
namespace entity {
class Entity;
}
namespace inventory {
class Recipe;
}
namespace item {
class Item;
}
namespace world {
class World;
namespace generator {
class Generator;
}
}
}

namespace cs {
namespace registries {

/** @brief Builds a fresh generator instance for a registered name. */
using GeneratorFactory = std::function<std::shared_ptr<cursestone::world::generator::Generator>()>;

/** @brief How the wire presents a plugin entity type when it spawns.
 *  Mob rides the plain AddEntityPacket (vanilla mob shape),
 *  HumanNpc rides the player-list + AddPlayerPacket face (a nametagged
 *  human body with the skin the plugin chose), Item rides the
 *  item-entity packet (EntityItemDrop payloads). */
enum class EntityWireKind : uint8_t {
    Mob = 0,
    HumanNpc = 1,
    Item = 2,
};

/** @brief Builds one fresh entity object for a registered type. The
 *  world calls this on every spawn-by-type (SDK world->spawnEntity,
 *  Lua world.spawnEntity, egg / natural paths) — the plugin owns the
 *  subclass, the core owns the spawn, move, damage and despawn flow. */
using EntityFactory = std::function<std::shared_ptr<cursestone::entity::Entity>(
    cursestone::world::World*)>;

/** @brief Registers a mob type (id + name + aliases + era health).
 *  @return false when the id, name or an alias collides with a built-in
 *  or another plugin's registration. */
CS_API bool registerEntityType(Plugin* plugin, int32_t id, const std::string& name,
                        const std::vector<std::string>& aliases, float maxHealth);

/** @brief F10 overload: registers a plugin-built entity type. Every
 *  spawn of @p id constructs through @p factory and the world presents
 *  the body with @p kind on the wire. Factory-bearing types despawn all
 *  their live entities when the plugin disables or reloads. */
CS_API bool registerEntityType(Plugin* plugin, int32_t id, const std::string& name,
                        const std::vector<std::string>& aliases, float maxHealth,
                        EntityFactory factory,
                        EntityWireKind kind = EntityWireKind::Mob);

/** @brief Registers a custom item; Item::get(id) answers immediately. */
CS_API bool registerItem(Plugin* plugin, std::unique_ptr<cursestone::item::Item> item);

/** @brief Registers a plugin-authored command (cursestone::Command
 *  subclass). The core wraps it in an adapter so /plugins reload and
 *  shutdown always remove the command BEFORE the plugin library closes.
 *  @return false when the map is missing or the name is taken. */
CS_API bool registerCommand(Plugin* plugin, std::unique_ptr<cursestone::Command> command);

/** @brief Registers a custom block; block::Block::get(id) answers immediately. */
CS_API bool registerBlock(Plugin* plugin, std::unique_ptr<cursestone::block::Block> block);

/** @brief Appends a crafting recipe; every match call consults it. */
CS_API bool registerRecipe(Plugin* plugin, std::unique_ptr<cursestone::inventory::Recipe> recipe);

/** @brief Registers a world generator name for Server::loadWorld. */
CS_API bool registerGenerator(Plugin* plugin, const std::string& name, GeneratorFactory factory);

/** @brief Registers a custom effect id (vanilla 1..23 are built in). */
CS_API bool registerEffect(Plugin* plugin, int32_t id, const std::string& name);

/** @brief True for vanilla effect ids and every registered custom id. */
CS_API bool isValidEffectId(int32_t id);

/** @brief Opts the plugin into the OPTIONAL PacketReceive/PacketSend
 *  hooks. Refused while the operator has not enabled
 *  settings.plugin-packet-hooks in cursestone.yml; arming is undone
 *  automatically when the plugin is disabled. */
CS_API bool enablePacketHooks(Plugin* plugin);

CS_API bool packetHooksArmed();

/** @brief Exports a named service owned by this plugin: any other plugin
 *  can look it up by name (shared_ptr type-erased; cast at the lookup).
 *  @return false when the name is taken (case-insensitive). */
CS_API bool registerService(Plugin* plugin, const std::string& name,
                     std::shared_ptr<void> service);

/** @brief Cross-plugin service lookup; null when no plugin exports it.
 *  Services die with their owning plugin (disable / reload). */
CS_API std::shared_ptr<void> getService(const std::string& name);

/** @brief Typed convenience: getService + cast (nullptr when absent). */
template <typename T>
std::shared_ptr<T> getServiceAs(const std::string& name) {
    return std::static_pointer_cast<T>(getService(name));
}

} // namespace registries
} // namespace cs
