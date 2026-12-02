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

// TestBase — plugin_api test plugin, no dependencies.
//
// The loader's marker lines make its lifecycle observable from the
// server log (the test driver greps them). Exercises the F2 base class
// (logger, config, data folder), the F3 facade (real world object,
// manager pointers) and the F5 registries (custom entity type, custom
// generator, custom effect, custom recipe, subclassed command).
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include "event/EventManager.h"
#include "event/EventPriority.h"
#include "event/network/PacketReceiveEvent.h"
#include "Server.h"                          // craftingManager()
#include "command/Command.h"
#include "command/CommandMap.h"
#include "command/CommandSender.h"
#include "inventory/CraftingManager.h"
#include "inventory/Recipe.h"
#include "world/World.h"
#include "entity/Living.h"                       // the factory-backed body type
#include "entity/EntityTypes.h"                     // deep access: World::name()/spawnMob()
#include "event/player/PlayerInteractEntityEvent.h" // F10 touch: the tap route
#include "world/generator/EmptyGenerator.h"  // the factory for "plugvoid"
#include <algorithm>
#include <memory>

namespace {

constexpr int32_t kPluginBotId = 90;
constexpr int32_t kPluginBodyId = 92;

// The factory-backed identity: every spawn builds one of these, so the
// world carries it as a BODY (entityObject) next to its transient record.
// A data-only registration (kPluginBotId) has no object layer at all.
// Living, so a tap that no listener cancels keeps the normal melee path.
class PluginBody : public cursestone::entity::Living {
  public:
    PluginBody(int64_t rid, std::shared_ptr<cursestone::world::World> w)
        : Living(rid, std::move(w)) {
        setMaxHealth(20.0f);
        setHealth(20.0f);
    }
};

// A subclassed command registered through the F5 surface.
class PlugTestCommand : public cursestone::Command {
  public:
    PlugTestCommand() : Command("plugtest", "Exercise the plugin registries", "/plugtest") {}

    bool execute(cursestone::CommandSender* sender, const std::string&,
                 const std::vector<std::string>&) override {
        cs::Plugin* self = owner_;
        if (!self)
            return false;
        auto log = [&self](const std::string& line) { self->getLogger().info("%s", line.c_str()); };

        // 1. the custom entity type spawns (consulted by spawnMob)
        auto* w = self->getServer()->getDefaultWorld();
        int64_t eid = w ? w->spawnMob(kPluginBotId, 0.0, 64.0, 0.0) : -1;
        const char* botName = cursestone::entity::mobTypeName(kPluginBotId);
        log("plugtest: spawn eid=" + std::to_string(eid) +
            " name=" + (botName ? botName : "?") +
            " health=" + std::to_string((int)cursestone::entity::mobMaxHealth(kPluginBotId)));

        // 1b. the factory-backed plugin body: an object AND a transient
        // record, the exact shape a phone tap has to reach. The tap test
        // grabs this eid from the log and clicks it over the wire.
        int64_t bodyEid = w ? w->spawnMob(kPluginBodyId, 8.5, 64.0, 8.5) : -1;
        log("plugtest: body eid=" + std::to_string(bodyEid));

        // 2. the custom recipe matches (consulted by the crafting scan)
        bool recipeOk = false;
        auto* cm = cursestone::Server::getInstance().craftingManager();
        if (cm) {
            std::vector<uint16_t> sorted = {17, 17, 17};
            std::sort(sorted.begin(), sorted.end());
            recipeOk = cm->matchShapeless(sorted) != nullptr;
        }
        log("plugtest: recipe match=" + std::string(recipeOk ? "1" : "0"));

        // 3. the custom generator loads a world (consulted by loadWorld)
        auto* plugWorld = self->getServer()->loadWorld("plugtestworld", "plugvoid");
        bool genOk = plugWorld != nullptr;
        if (plugWorld)
            self->getServer()->unloadWorld("plugtestworld");
        log("plugtest: generator world=" + std::string(genOk ? "1" : "0"));

        // 4. inter-plugin (F7): the sibling plugin object + its service.
        auto* dep = self->getServer()->getPlugin("TestDep");
        auto answer = cs::registries::getServiceAs<int>("testdep.answer");
        log("plugtest: getPlugin=" +
                std::string(dep ? dep->getName() : "null") +
                " enabled=" + std::string(dep && dep->isEnabled() ? "1" : "0") +
                " service=" + std::to_string(answer ? *answer : -1));
        return true;
    }

    // The plugin back pointer, set at registration time.
    cs::Plugin* owner_ = nullptr;
};

class TestBasePlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("onLoad: dataFolder=%s", getDataFolder().c_str());
        getConfig().set("greeting", "hello from the base plugin");
        getConfig().setInt("answer", 42);
        getConfig().setBool("flag", true);
        if (!getConfig().save())
            getLogger().warn("config.yml save failed");

        // ---- F5 registries ----
        using cursestone::entity::mobMaxHealth;
        using cursestone::entity::mobTypeName;

        // Custom entity type: id 90 does not collide with the vanilla
        // 10..48 table. A duplicate registration must be refused.
        bool etype = cs::registries::registerEntityType(this, kPluginBotId, "plugin_bot",
                                                        {"pbot", "bot"}, 30.0f);
        bool etypeDup = cs::registries::registerEntityType(this, kPluginBotId, "other_bot", {},
                                                           10.0f);
        // MSVC has no GNU elvis (a ?: b) — spell the conditional out.
        const char* zName = mobTypeName(cursestone::entity::EntityTypeId::ZOMBIE);
        getLogger().info("registry: entity=%d dupRefused=%d vanillaZombie=%s",
                         etype ? 1 : 0, etypeDup ? 0 : 1, zName ? zName : "?");

        // A FACTORY-backed type: the entity layer builds a real object for
        // every spawn, so the id is a plugin BODY (entityObject) and not
        // only a mob record. TestLuaSurface needs one for its stale-handle
        // walk and the tap test needs one for its target.
        bool ebody = cs::registries::registerEntityType(
            this, kPluginBodyId, "plugin_body", {}, 20.0f,
            [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<PluginBody>(0, w ? w->shared_from_this() : nullptr);
            },
            cs::registries::EntityWireKind::Mob);
        getLogger().info("registry: body=%d", ebody ? 1 : 0);

        // Custom generator: name must not collide with the built-ins.
        bool gen = cs::registries::registerGenerator(
            this, "plugvoid",
            []() -> std::shared_ptr<cursestone::world::generator::Generator> {
                return std::make_shared<cursestone::world::generator::EmptyGenerator>();
            });
        bool genDup = cs::registries::registerGenerator(this, "flat", nullptr);
        getLogger().info("registry: generator=%d dupRefused=%d", gen ? 1 : 0, genDup ? 0 : 1);

        // Custom effect id (vanilla range is 1..23).
        bool eff = cs::registries::registerEffect(this, 40, "plugin_glow");
        bool effValid = cs::registries::isValidEffectId(40) &&
                        cs::registries::isValidEffectId(10) /* vanilla regen */;
        getLogger().info("registry: effect=%d validIds=%d", eff ? 1 : 0, effValid ? 1 : 0);

        // Custom recipe: 3 wood logs -> one bow (shapeless; ids only, the
        // match call sorts its ingredient list).
        cursestone::item::ItemStack result;
        result.id = 261;
        result.count = 1;
        auto recipe = std::make_unique<cursestone::inventory::Recipe>(
            cursestone::inventory::RECIPE_SHAPELESS, result);
        recipe->setIngredients({17, 17, 17});
        bool rec = cs::registries::registerRecipe(this, std::move(recipe));
        getLogger().info("registry: recipe=%d", rec ? 1 : 0);

        // F6: the OPTIONAL packet hooks capability. The operator flag
        // decides; the plugin still has to opt in, and the fire points
        // stay at one atomic load when nobody is armed.
        bool hooks = cs::registries::enablePacketHooks(this);
        getLogger().info("hooks: granted=%d armed=%d", hooks ? 1 : 0,
                         cs::registries::packetHooksArmed() ? 1 : 0);
        if (hooks) {
            auto& em = cursestone::event::EventManager::get();
            em.listen<cursestone::event::network::PacketReceiveEvent>(
                this, [this](cursestone::event::network::PacketReceiveEvent& ev) {
                    // Existence proof; no client connects in the suite, so
                    // this stays silent unless real traffic arrives.
                    getLogger().debug("hook: recv pid=%u", (unsigned)ev.packetId());
                });
        }

        // F10 touch coverage: log every attack tap that reaches the
        // cancellable event, so the driver can prove the WIRE route
        // (InteractPacket action 2 -> Player::handleInteract) lands on a
        // plugin body instead of only the melee damage pipeline.
        cursestone::event::EventManager::get()
            .listen<cursestone::event::player::PlayerInteractEntityEvent>(
                this,
                [this](cursestone::event::player::PlayerInteractEntityEvent& ev) {
                    if (ev.action != 2) // 2 = left click, what a phone tap sends
                        return;
                    getLogger().info("tap: action=%u eid=%lld type=%d body=%d player=%d",
                                     (unsigned)ev.action, (long long)ev.targetEid,
                                     (int)ev.targetType, ev.target ? 1 : 0,
                                     ev.player ? 1 : 0);
                },
                cursestone::event::EventPriority::MONITOR);

        // Subclassed command through the registry surface (reload/shutdown
        // remove it before the library closes).
        auto cmd = std::make_unique<PlugTestCommand>();
        cmd->owner_ = this;
        bool cmdOk = cs::registries::registerCommand(this, std::move(cmd));
        getLogger().info("registry: command=%d", cmdOk ? 1 : 0);
        return true;
    }

    bool onEnable() override {
        // Round-trip: read back what onLoad stored (fresh load of the
        // file, not the in-memory map) and log it for the driver.
        getConfig().reload();
        getLogger().info("enabled: config.greeting=%s answer=%d flag=%d",
                         getConfig().get("greeting", "?").c_str(),
                         getConfig().getInt("answer", -1),
                         getConfig().getBool("flag", false) ? 1 : 0);
        // F3 surface: the facade hands out REAL objects. The default
        // world pointer proves world access without strings; the manager
        // pointers prove the manager surface resolves.
        if (auto* w = getServer()->getDefaultWorld())
            getLogger().info("f3: defaultWorld=%s worlds=%zu",
                             w->name().c_str(), getServer()->getWorlds().size());
        getLogger().info("f3: tps=%d tick=%llu players=%zu",
                         getServer()->getTps(), getServer()->getCurrentTick(),
                         getServer()->getOnlinePlayers().size());
        return true;
    }

    void onDisable() override {
        getLogger().info("disabled");
    }
};

} // namespace

CS_PLUGIN(TestBasePlugin, "TestBase", "1.0.0", "CurseStoneCI")
