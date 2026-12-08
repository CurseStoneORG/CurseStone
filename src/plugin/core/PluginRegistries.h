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

// PluginRegistries — the extension registries plugins register into.
//
// The core CONSULTS these registries in its normal code paths instead of
// asking fixed lists only: EntityTypes lookups fall through to plugin
// entity types, Server::normalizeGenerator and World's generator
// selection accept registered generator names, CraftingManager scans
// plugin recipes together with the built-ins, and Item::get / Block::get
// see whatever a plugin registered through item::Item::registerItem /
// block::Block::registerBlock.
//
// Every entry carries its owner (the cs::Plugin pointer). removeOwner()
// drops what is safely removable on /plugins reload (entity types,
// effects, generators). Recipes live inside CraftingManager and are
// dropped through it; item and block registrations are deliberately NOT
// removable: Item::get and Block::get are direct-index flyweight maps
// without an unregister path, and a stale id is harmless (the plugin
// re-registers it on reload; first-match wins).
//
// THREADING: register/remove run on the main thread (plugin lifecycle);
// the lookups are hot paths on the tick loop and take the same mutex.
#pragma once
#include "cursestone/CsExport.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace cursestone {
namespace block {
class CS_API Block;
}
namespace entity {
class CS_API Entity;
}
namespace inventory {
class CS_API Recipe;
}
namespace item {
class CS_API Item;
}
namespace world {
class CS_API World;
namespace generator {
class CS_API Generator;
}
}
}

namespace cursestone::registry {

// How the wire presents one plugin entity type (mirrors the public
// cs::registries::EntityWireKind).
enum class EntityWireKind : uint8_t { Mob = 0, HumanNpc = 1, Item = 2 };

/** @brief Builds one fresh entity object for the type (F10 factory). */
using EntityFactory = std::function<std::shared_ptr<entity::Entity>(world::World*)>;

struct CS_API EntityTypeInfo {
    int32_t id = 0;
    std::string name;                  // canonical lowercase name
    std::vector<std::string> aliases;  // extra accepted spellings
    float maxHealth = 20.0f;
    void* owner = nullptr;
    // F10: when set, every spawn-by-type of this id constructs through
    // the factory and the world tracks the object (see World's plugin
    // object layer). Null = data-only registration (health/egg lookups).
    EntityFactory factory;
    EntityWireKind kind = EntityWireKind::Mob;
};

class CS_API PluginRegistries {
  public:
    /** @brief Generator factory: builds a fresh generator instance. */
    using GeneratorFactory = std::function<std::shared_ptr<world::generator::Generator>()>;

    static PluginRegistries& get();

    // ---- entity types ----
    /** @brief Registers a mob type; false when the id or a name/alias collides. */
    bool registerEntityType(void* owner, int32_t id, std::string name,
                            std::vector<std::string> aliases, float maxHealth);
    /** @brief F10 overload with a factory: the core constructs plugin
     *  subclasses at spawn-by-type. */
    bool registerEntityType(void* owner, int32_t id, std::string name,
                            std::vector<std::string> aliases, float maxHealth,
                            EntityFactory factory, EntityWireKind kind);
    /** @brief Registry fall-through for EntityTypes lookups; null when unknown. */
    const EntityTypeInfo* findEntityType(int32_t id) const;
    /** @brief Name/alias resolution (case-insensitive); null when unknown. */
    const EntityTypeInfo* findEntityTypeByName(const std::string& name) const;

    // ---- items / blocks (owner-tracked wrappers over the flyweight maps) ----
    /** @brief Registers an item (item::Item::registerItem); false on null. */
    bool registerItem(void* owner, std::unique_ptr<item::Item> item);
    /** @brief Registers a block (block::Block::registerBlock); false on null. */
    bool registerBlock(void* owner, std::unique_ptr<block::Block> block);

    // ---- recipes ----
    /** @brief Appends a recipe to CraftingManager (consulted by every match). */
    bool registerRecipe(void* owner, std::unique_ptr<inventory::Recipe> recipe);

    // ---- generators ----
    /** @brief Registers a generator name; false on collision with built-ins. */
    bool registerGenerator(void* owner, std::string name, GeneratorFactory factory);
    /** @brief Consulted by Server::normalizeGenerator and World. */
    bool hasGenerator(const std::string& name) const;
    /** @brief Builds the generator for @p name, or null when unregistered. */
    std::shared_ptr<world::generator::Generator> createGenerator(const std::string& name) const;

    // ---- effects ----
    /** @brief Registers a custom effect id; false on collision. */
    bool registerEffect(void* owner, int32_t id, std::string name);
    /** @brief Vanilla ids plus every registered custom id. */
    bool isValidEffectId(int32_t id) const;
    /** @brief Effect display name for an id (registry or built-in), or nullptr. */
    const char* effectName(int32_t id) const;
    /** @brief Snapshot of every registered custom effect as (id, name). */
    std::vector<std::pair<int32_t, std::string>> customEffects() const;

    // ---- inter-plugin services (F7) ----
    /** @brief Exports a named service owned by @p owner; false on collision. */
    bool registerService(void* owner, std::string name, std::shared_ptr<void> service);
    /** @brief Cross-plugin lookup (any owner); null when unknown. */
    std::shared_ptr<void> findService(const std::string& name) const;

    // ---- packet hooks capability (F6) ----
    /** @brief Opts @p owner into PacketReceive/PacketSend hooks. Refused
     *  unless the operator enabled settings.plugin-packet-hooks. */
    bool enablePacketHooks(void* owner);
    /** @brief True when at least one armed plugin exists (the fire points'
     *  cheap gate). */
    bool packetHooksArmed() const {
        return armed_hooks_.load(std::memory_order_relaxed) > 0;
    }

    // ---- cleanup ----
    /** @brief Drops every removable entry owned by @p owner; returns the count. */
    size_t removeOwner(void* owner);

  private:
    PluginRegistries() = default;

    mutable std::mutex mtx_;
    std::vector<EntityTypeInfo> entityTypes_;
    struct GeneratorInfo {
        std::string name;
        GeneratorFactory factory;
        void* owner = nullptr;
    };
    std::vector<GeneratorInfo> generators_;
    struct EffectInfo {
        int32_t id = 0;
        std::string name;
        void* owner = nullptr;
    };
    std::vector<EffectInfo> effects_;
    std::vector<void*> hookOwners_;
    std::atomic<size_t> armed_hooks_{0};
    struct ServiceEntry {
        std::string name;
        std::shared_ptr<void> service;
        void* owner = nullptr;
    };
    std::vector<ServiceEntry> services_;
};

} // namespace cursestone::registry
