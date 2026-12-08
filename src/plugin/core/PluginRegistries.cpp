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

// PluginRegistries — implementation.
#include "plugin/core/PluginRegistries.h"
#include "Server.h"
#include "block/Block.h"
#include "entity/EntityTypes.h"
#include "world/World.h"
#include "inventory/CraftingManager.h"
#include "inventory/Recipe.h"
#include "item/Item.h"
#include "utils/MainLogger.hpp"
#include "world/generator/Generator.h"
#include <algorithm>
#include <cctype>

namespace cursestone::registry {

namespace {

utils::MainLogger& log() {
    return utils::MainLogger::get();
}

std::string lowerAscii(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The built-in effect id range (Effect.h: EFF_SPEED = 1 .. EFF_SATURATION
// = 23) and the built-in generator names Server::normalizeGenerator
// accepts. Registries extend these, never replace them.
constexpr int32_t kVanillaEffectMin = 1;
constexpr int32_t kVanillaEffectMax = 23;

bool isBuiltinGeneratorName(const std::string& n) {
    return n == "normal" || n == "flat" || n == "nether" || n == "void" || n == "empty";
}

} // namespace

PluginRegistries& PluginRegistries::get() {
    static PluginRegistries inst;
    return inst;
}

// ---- entity types ----

bool PluginRegistries::registerEntityType(void* owner, int32_t id, std::string name,
                                          std::vector<std::string> aliases, float maxHealth) {
    return registerEntityType(owner, id, std::move(name), std::move(aliases), maxHealth, nullptr,
                              EntityWireKind::Mob);
}

bool PluginRegistries::registerEntityType(void* owner, int32_t id, std::string name,
                                          std::vector<std::string> aliases, float maxHealth,
                                          EntityFactory factory, EntityWireKind kind) {
    if (id <= 0 || maxHealth <= 0.0f)
        return false;
    std::string key = lowerAscii(name);
    if (key.empty())
        return false;
    std::lock_guard<std::mutex> lk(mtx_);
    // Built-in table wins: a plugin id colliding with a vanilla network
    // id (10..48 range above) is refused, and so is any name or alias
    // the built-in mob registry already answers.
    int32_t probe = 0;
    if (entity::isValidBuiltinMobType(id) || entity::builtinMobTypeFromName(key, &probe))
        return false;
    for (const auto& a : aliases)
        if (entity::builtinMobTypeFromName(lowerAscii(a), &probe))
            return false;
    // Plugin entries must not shadow each other either.
    for (const auto& t : entityTypes_) {
        if (t.id == id || t.name == key)
            return false;
        for (const auto& a : aliases)
            if (lowerAscii(a) == t.name)
                return false;
        for (const auto& a : t.aliases)
            if (a == key)
                return false;
    }
    entityTypes_.push_back(
        EntityTypeInfo{id, key, std::move(aliases), maxHealth, owner,
                       std::move(factory), kind});
    std::string line = "[Registry] entity type '" + key + "' (id " + std::to_string(id) +
                       ") registered";
    log().info(line);
    return true;
}

const EntityTypeInfo* PluginRegistries::findEntityType(int32_t id) const {
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& t : entityTypes_)
        if (t.id == id)
            return &t;
    return nullptr;
}

const EntityTypeInfo* PluginRegistries::findEntityTypeByName(const std::string& name) const {
    const std::string key = lowerAscii(name);
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& t : entityTypes_) {
        if (t.name == key)
            return &t;
        for (const auto& a : t.aliases)
            if (lowerAscii(a) == key)
                return &t;
    }
    return nullptr;
}

// ---- items / blocks ----

bool PluginRegistries::registerItem(void* owner, std::unique_ptr<item::Item> item) {
    if (!item)
        return false;
    (void)owner; // flyweight map has no unregister path; see the header note
    item::Item::registerItem(std::move(item));
    return true;
}

bool PluginRegistries::registerBlock(void* owner, std::unique_ptr<block::Block> block) {
    if (!block)
        return false;
    (void)owner; // flyweight map has no unregister path; see the header note
    block::Block::registerBlock(std::move(block));
    return true;
}

// ---- recipes ----

bool PluginRegistries::registerRecipe(void* owner, std::unique_ptr<inventory::Recipe> recipe) {
    if (!recipe)
        return false;
    inventory::CraftingManager* mgr = Server::getInstance().craftingManager();
    if (!mgr)
        return false;
    mgr->registerPluginRecipe(std::move(recipe));
    return true;
}

// ---- generators ----

bool PluginRegistries::registerGenerator(void* owner, std::string name,
                                         GeneratorFactory factory) {
    std::string key = lowerAscii(name);
    if (key.empty() || !factory)
        return false;
    std::lock_guard<std::mutex> lk(mtx_);
    if (isBuiltinGeneratorName(key))
        return false;
    for (const auto& g : generators_)
        if (g.name == key)
            return false;
    generators_.push_back(GeneratorInfo{key, std::move(factory), owner});
    log().info("[Registry] generator '" + key + "' registered");
    return true;
}

bool PluginRegistries::hasGenerator(const std::string& name) const {
    const std::string key = lowerAscii(name);
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& g : generators_)
        if (g.name == key)
            return true;
    return false;
}

std::shared_ptr<world::generator::Generator> PluginRegistries::createGenerator(
    const std::string& name) const {
    const std::string key = lowerAscii(name);
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& g : generators_)
        if (g.name == key)
            return g.factory();
    return nullptr;
}

// ---- effects ----

bool PluginRegistries::registerEffect(void* owner, int32_t id, std::string name) {
    std::string key = lowerAscii(name);
    if (id < kVanillaEffectMin || key.empty())
        return false;
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& e : effects_)
        if (e.id == id || e.name == key)
            return false;
    effects_.push_back(EffectInfo{id, key, owner});
    log().info("[Registry] effect '" + key + "' (id " + std::to_string(id) + ") registered");
    return true;
}

bool PluginRegistries::isValidEffectId(int32_t id) const {
    if (id >= kVanillaEffectMin && id <= kVanillaEffectMax)
        return true;
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& e : effects_)
        if (e.id == id)
            return true;
    return false;
}

const char* PluginRegistries::effectName(int32_t id) const {
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& e : effects_)
        if (e.id == id)
            return e.name.c_str();
    return nullptr;
}

std::vector<std::pair<int32_t, std::string>> PluginRegistries::customEffects() const {
    std::vector<std::pair<int32_t, std::string>> out;
    std::lock_guard<std::mutex> lk(mtx_);
    out.reserve(effects_.size());
    for (const auto& e : effects_)
        out.emplace_back(e.id, e.name);
    return out;
}

// ---- inter-plugin services ----

bool PluginRegistries::registerService(void* owner, std::string name,
                                       std::shared_ptr<void> service) {
    std::string key = lowerAscii(name);
    if (key.empty() || !service || !owner)
        return false;
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& s : services_)
        if (s.name == key)
            return false;
    services_.push_back(ServiceEntry{key, std::move(service), owner});
    log().info("[Registry] service '" + key + "' exported");
    return true;
}

std::shared_ptr<void> PluginRegistries::findService(const std::string& name) const {
    std::string key = lowerAscii(name);
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& s : services_)
        if (s.name == key)
            return s.service;
    return nullptr;
}

// ---- packet hooks capability ----

bool PluginRegistries::enablePacketHooks(void* owner) {
    if (!owner)
        return false;
    // Operator gate: the capability exists only when the server config
    // turned the hooks on (settings.plugin-packet-hooks).
    if (!Server::getInstance().packetHooksEnabled()) {
        log().warn("[Registry] packet hooks refused: settings.plugin-packet-hooks is off");
        return false;
    }
    std::lock_guard<std::mutex> lk(mtx_);
    for (void* o : hookOwners_)
        if (o == owner)
            return true; // already armed
    hookOwners_.push_back(owner);
    armed_hooks_.fetch_add(1, std::memory_order_relaxed);
    log().info("[Registry] packet hooks armed for a plugin");
    return true;
}

// ---- cleanup ----

size_t PluginRegistries::removeOwner(void* owner) {
    size_t removed = 0;
    // F10: factory-bearing types first collect the ids of their live
    // entities so the worlds can despawn the objects BEFORE the type
    // (and its factory) vanishes — otherwise a plugin entity would
    // outlive its own class past the dlclose.
    std::vector<int32_t> factoryTypeIds;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        for (const auto& t : entityTypes_)
            if (t.owner == owner && t.factory)
                factoryTypeIds.push_back(t.id);
    }
    if (!factoryTypeIds.empty()) {
        for (World* w : Server::getInstance().getWorlds())
            if (w)
                w->despawnEntitiesOfTypes(factoryTypeIds);
    }
    std::lock_guard<std::mutex> lk(mtx_);
    auto it = entityTypes_.begin();
    while (it != entityTypes_.end()) {
        if (it->owner == owner) {
            log().info("[Registry] entity type '" + it->name + "' unregistered");
            it = entityTypes_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    auto git = generators_.begin();
    while (git != generators_.end()) {
        if (git->owner == owner) {
            log().info("[Registry] generator '" + git->name + "' unregistered");
            git = generators_.erase(git);
            ++removed;
        } else {
            ++git;
        }
    }
    auto eit = effects_.begin();
    while (eit != effects_.end()) {
        if (eit->owner == owner) {
            eit = effects_.erase(eit);
            ++removed;
        } else {
            ++eit;
        }
    }
    auto hit = hookOwners_.begin();
    while (hit != hookOwners_.end()) {
        if (*hit == owner) {
            hit = hookOwners_.erase(hit);
            armed_hooks_.fetch_sub(1, std::memory_order_relaxed);
            ++removed;
        } else {
            ++hit;
        }
    }
    auto sit = services_.begin();
    while (sit != services_.end()) {
        if (sit->owner == owner) {
            log().info("[Registry] service '" + sit->name + "' retired");
            sit = services_.erase(sit);
            ++removed;
        } else {
            ++sit;
        }
    }
    return removed;
}

} // namespace cursestone::registry
