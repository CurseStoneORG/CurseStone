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

// PluginNpc - an NPC implementation owned by a plugin, built entirely on
// the generic entity APIs (the core ships no NPC class of its own).
//
//   sh build.sh examples/PluginNpc.cpp -o PluginNpc.so
//   build.bat examples\PluginNpc.cpp -o PluginNpc.dll
//
// Two shapes, both plugin-owned:
//
//   - A "Guard": the plugin's own Human subclass registered through the
//     factory registry with the HumanNpc wire kind. The body rides the
//     protocol-84 player-list burst (PlayerList ADD feeds the skin cache,
//     AddPlayerPacket draws the body, PlayerList REMOVE retires the
//     pause-menu row) - the only channel that renders a remote human with
//     a CUSTOM skin. The world persists the body as chunk state, so it
//     survives chunk unload/reload and restarts with its skin, nametag,
//     orientation and health.
//
//   - A "Sentinel": a plain entity::Human handed straight to the generic
//     creation path with a Mob-kind wire - one plain AddEntityPacket
//     whose model is the record's type (the zombie here). Never a
//     PlayerListPacket, never an AddPlayerPacket, so the pause menu is
//     untouched by construction; the texture is the client's fixed mob
//     one (a custom skin has no wire channel on this face - protocol 84
//     delivers skins only through the player-list ADD entry).
//
// Orientation (yaw/pitch) rides the same generic creation call, and a
// player's own skin can be copied through Player::getPlayerSkin().
// The full protocol analysis lives in docs/plugin-api/npc-wire-modes.md.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include "cursestone/core/Player.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/plugin/core/PluginRegistries.h"
#include "cursestone/core/world/World.h"

namespace {
// mobs::Villager::kId is the era NPC silhouette; 32 is the zombie.
constexpr int32_t kZombieModel = 32;
constexpr int32_t kGuardTypeId = 210;

// The plugin owns its NPC behavior: a Human subclass is a real entity
// the core tracks, ticks, damages, moves and despawns like any other.
class Guard : public cursestone::entity::Human {
  public:
    Guard(int64_t rid, std::shared_ptr<cursestone::world::World> w)
        : Human(rid, std::move(w)) {
        setNoAi(true);
    }
};
} // namespace

class PluginNpcPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // The registry entry: every spawn of this type constructs through
        // the factory and the world presents the body with the chosen
        // wire kind. Factory-bearing types despawn with the plugin.
        const bool ok = cs::registries::registerEntityType(
            this, kGuardTypeId, "plugin_npc_guard", {}, 20.0f,
            [](cursestone::world::World* w)
                -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<Guard>(0, w ? w->shared_from_this()
                                                    : nullptr);
            },
            cs::registries::EntityWireKind::HumanNpc);
        getLogger().info("[PluginNpc] registry: guard=%d", ok ? 1 : 0);
        return ok;
    }

    bool onEnable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world) {
            getLogger().warn("no default world yet; spawn the NPCs later");
            return true;
        }
        const double x = 8.5, y = 64.0, z = 8.5;

        // The factory guard: spawn through the type. The skin pair rides
        // the body (custom bytes on the player-list face; blank fields
        // resolve to the canonical default at the spawn), and yaw/pitch
        // stamp the starting orientation - persisted with the body.
        auto guard = std::make_shared<Guard>(0, world->shared_from_this());
        guard->setNameTag("Guard");
        guard->setSkin("Standard_Custom", ""); // "" = the canonical default blob.
        guard_ = world->spawnEntityObject(std::move(guard), kGuardTypeId,
                                          cursestone::registry::EntityWireKind::HumanNpc,
                                          x, y, z, /*yaw=*/180.0f, /*pitch=*/0.0f);
        if (guard_ > 0)
            getLogger().info("guard spawned: eid=%lld", (long long)guard_);

        // The sentinel: a plain Human body through the generic creation
        // path with a Mob-kind wire - the record's type (the zombie id)
        // is the model the AddEntityPacket draws.
        auto sentinel = std::make_shared<cursestone::entity::Human>(
            0, world->shared_from_this());
        sentinel->setNameTag("The Sentinel");
        sentinel->setNoAi(true);
        sentinel_ = world->spawnEntityObject(std::move(sentinel), kZombieModel,
                                             cursestone::registry::EntityWireKind::Mob,
                                             x + 2.0, y, z,
                                             /*yaw=*/90.0f, /*pitch=*/0.0f);
        if (sentinel_ > 0)
            getLogger().info("sentinel spawned: eid=%lld", (long long)sentinel_);

        // A player's own skin, reused for a plugin body: the view is
        // non-owning, so copy the strings out (the documented contract).
        for (cursestone::Player* p : getServer()->getOnlinePlayers()) {
            const auto skin = p->getPlayerSkin();
            const std::string skinId(skin.id);
            const std::string skinData(skin.data);
            getLogger().info("player '%s' carries skin '%s' (%zu bytes)",
                             p->getName().c_str(), skinId.c_str(),
                             skinData.size());
            break; // The example only demonstrates the read.
        }
        return true;
    }

    void onDisable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world)
            return;
        // Both shapes despawn the same generic way; the player-list face
        // also retires its list row, the mob face has none to retire.
        if (guard_ > 0)
            world->removeMob(guard_);
        if (sentinel_ > 0)
            world->removeMob(sentinel_);
    }

  private:
    int64_t guard_ = -1;
    int64_t sentinel_ = -1;
};

CS_PLUGIN(PluginNpcPlugin, "PluginNpc", "1.0.0", "Dr1xyDev")
