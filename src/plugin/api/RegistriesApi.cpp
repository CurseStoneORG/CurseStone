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

// RegistriesApi — cs::registries implementation. One delegation per
// function into registry::PluginRegistries with the cs::Plugin pointer
// as the owner tag (SdkPlugin::disable drops removable entries).
#include "cursestone/Registries.h"
#include "Server.h"
#include "block/Block.h"
#include "command/CommandMap.h"
#include "command/CommandSender.h"
#include "plugin/core/PluginBase.h"
#include "inventory/Recipe.h"
#include "item/Item.h"
#include "plugin/core/PluginRegistries.h"
#include "world/generator/Generator.h"
#include <memory>

namespace cs {
namespace registries {

CS_API bool registerEntityType(Plugin* plugin, int32_t id, const std::string& name,
                        const std::vector<std::string>& aliases, float maxHealth) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerEntityType(plugin, id, name, aliases,
                                                                maxHealth);
}

CS_API bool registerEntityType(Plugin* plugin, int32_t id, const std::string& name,
                        const std::vector<std::string>& aliases, float maxHealth,
                        EntityFactory factory, EntityWireKind kind) {
    if (!plugin)
        return false;
    if (!factory)
        return false; // a factory overload without a factory body is a caller bug
    return ::cursestone::registry::PluginRegistries::get().registerEntityType(
        plugin, id, name, aliases, maxHealth, std::move(factory),
        static_cast<::cursestone::registry::EntityWireKind>(kind));
}

CS_API bool registerItem(Plugin* plugin, std::unique_ptr<cursestone::item::Item> item) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerItem(plugin, std::move(item));
}

CS_API bool registerBlock(Plugin* plugin, std::unique_ptr<cursestone::block::Block> block) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerBlock(plugin, std::move(block));
}

CS_API bool registerRecipe(Plugin* plugin, std::unique_ptr<cursestone::inventory::Recipe> recipe) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerRecipe(plugin, std::move(recipe));
}

CS_API bool registerGenerator(Plugin* plugin, const std::string& name, GeneratorFactory factory) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerGenerator(plugin, name, std::move(factory));
}

CS_API bool registerEffect(Plugin* plugin, int32_t id, const std::string& name) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerEffect(plugin, id, name);
}

CS_API bool isValidEffectId(int32_t id) {
    return ::cursestone::registry::PluginRegistries::get().isValidEffectId(id);
}

CS_API bool registerService(cs::Plugin* plugin, const std::string& name,
                            std::shared_ptr<void> service) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().registerService(
        plugin, name, std::move(service));
}

CS_API std::shared_ptr<void> getService(const std::string& name) {
    return ::cursestone::registry::PluginRegistries::get().findService(name);
}

CS_API bool packetHooksArmed() {
    return ::cursestone::registry::PluginRegistries::get().packetHooksArmed();
}

CS_API bool enablePacketHooks(cs::Plugin* plugin) {
    if (!plugin)
        return false;
    return ::cursestone::registry::PluginRegistries::get().enablePacketHooks(plugin);
}

namespace {

// Wraps a plugin's Command so the CommandMap sees the registering
// PluginBase as the owner: unregisterByOwner(pluginBase) removes it
// before the plugin library closes (reload AND shutdown).
class SdkCommandAdapter : public cursestone::Command {
  public:
    SdkCommandAdapter(void* owner, std::unique_ptr<cursestone::Command> inner)
        : Command(inner->name(), inner->description(), inner->usage(), inner->permission()),
          owner_(owner), inner_(std::move(inner)) {
    }

    bool execute(cursestone::CommandSender* sender, const std::string& label,
                 const std::vector<std::string>& args) override {
        return inner_->execute(sender, label, args);
    }
    bool canUse(cursestone::CommandSender* sender) const override {
        return inner_->canUse(sender);
    }
    void* owner() const override {
        return owner_;
    }

  private:
    void* owner_;
    std::unique_ptr<cursestone::Command> inner_;
};

} // namespace

CS_API bool registerCommand(cs::Plugin* plugin,
                            std::unique_ptr<cursestone::Command> command) {
    if (!plugin || !command)
        return false;
    cursestone::CommandMap* map = cursestone::Server::getInstance().getCommandMap();
    if (!map)
        return false;
    return map->registerCommand(
        std::make_unique<SdkCommandAdapter>(plugin->getBackend(), std::move(command)));
}

} // namespace registries
} // namespace cs
