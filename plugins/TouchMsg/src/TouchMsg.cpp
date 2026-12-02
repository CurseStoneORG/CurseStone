/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| |  | |__| | (_) |  __/\__ \ |_| | |  __/
 \____/\__,_|_|  \__,_|\___/|_|  \___/\__,_|_| |___/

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
// TouchMsg — the tap-message NPC demo. Spawns one NPC and answers EVERY
// interaction on it: right click ("use", action 1), left click ("attack",
// action 2) and the tap a phone client sends (touch clients reach plugin
// entities through the same two actions). This is the regression demo for
// the swallowed left-click / phone-tap path: before the fix, only the
// right click reached plugins.
//
// Markers (greppable):
//   [TouchMsg] npc spawned eid=<n>
//   [TouchMsg] <player> <right-click|left-click/tap> the npc
//   [TouchMsg] disabled
//
// Build: the cursestone-example-touchmsg target. Drop TouchMsg.so into
// plugins/.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"

#include "cursestone/core/world/World.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/event/EventManager.h"
#include "cursestone/core/event/player/PlayerInteractEntityEvent.h"
#include "cursestone/core/command/Command.h"
#include "cursestone/core/command/CommandSender.h"
#include "cursestone/core/Player.h"

#include <memory>
#include <string>

namespace {

class TouchNpc : public cursestone::entity::Human {
  public:
    TouchNpc(int64_t rid, cursestone::world::World* w)
        : Human(rid, w ? w->shared_from_this() : nullptr) {
        setNoAi(true);
        setSkin("TouchMsg", "");
        setNameTag("Tap me!");
    }
};

class TouchMsgPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        bool ok = cs::registries::registerEntityType(
            this, kNpcTypeId, "touchmsg_npc", {}, 20.0f,
            [](cursestone::world::World* w)
                -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<TouchNpc>(0, w);
            },
            cs::registries::EntityWireKind::HumanNpc);
        getLogger().info("[TouchMsg] registry: %d", ok ? 1 : 0);
        return ok;
    }

    bool onEnable() override {
        // One listener, both buttons. Cancelling is respected implicitly:
        // the server swallows cancelled interactions before we get them.
        getServer()
            ->getEventManager()
            ->listen<cursestone::event::player::PlayerInteractEntityEvent>(
                this,
                [this](cursestone::event::player::PlayerInteractEntityEvent& ev) {
                    if (ev.targetEid != npc_eid_ || !ev.player)
                        return;
                    const bool left = ev.action == 2; // attack / phone tap
                    const char* kind = left ? "left-click/tap" : "right-click";
                    const std::string line = std::string("[TouchMsg] ") +
                                             ev.player->getName() + " " + kind +
                                             " the npc";
                    getLogger().info("%s", line.c_str());
                    ev.player->sendMessage(left
                                               ? "You tapped the NPC (left click) - touch clients work!"
                                               : "You right-clicked the NPC");
                });
        class SpawnCommand : public cursestone::Command {
          public:
            explicit SpawnCommand(TouchMsgPlugin* owner)
                : Command("touchmsg", "respawn the tap NPC", "/touchmsg"), owner_(owner) {}
            bool execute(cursestone::CommandSender*, const std::string&,
                         const std::vector<std::string>&) override {
                owner_->spawnNpc();
                return true;
            }

          private:
            TouchMsgPlugin* owner_;
        };
        cs::registries::registerCommand(this,
                                        std::make_unique<SpawnCommand>(this));
        spawnNpc();
        return true;
    }

    void onDisable() override {
        auto* w = getServer()->getDefaultWorld();
        if (w && npc_eid_ >= 0)
            w->removeMob(npc_eid_, "plugin-disable");
        getServer()->getEventManager()->unlistenAll(this);
        npc_eid_ = -1;
        getLogger().info("[TouchMsg] disabled");
    }

  private:
    static constexpr int32_t kNpcTypeId = 97; // outside the vanilla 10..48 table

    void spawnNpc() {
        auto* w = getServer()->getDefaultWorld();
        if (!w) {
            getLogger().warn("[TouchMsg] no default world yet");
            return;
        }
        if (npc_eid_ >= 0)
            w->removeMob(npc_eid_, "respawn");
        npc_eid_ = w->spawnMob(kNpcTypeId, 24.5, 65.0, 24.5);
        getLogger().info("[TouchMsg] npc spawned eid=%lld", (long long)npc_eid_);
    }

    int64_t npc_eid_ = -1;
};

} // namespace

CS_PLUGIN(TouchMsgPlugin, "TouchMsg", "1.0.0", "CurseStoneORG")
