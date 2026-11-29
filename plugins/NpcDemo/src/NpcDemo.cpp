/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// NpcDemo — the F10 NPC example. One Human subclass (a greeter with its
// own skin and nametag) registered through the entity factory registry,
// a floating text over its head, and a repeating task that turns the
// body toward the nearest online player.
//
// Everything here compiles ONLY against the SDK surface — the
// <cursestone/...> facades plus the <cursestone/core/...> real-class
// mirror. No src/ access, exactly like an external plugin project.
//
// Markers (grepped by the plugin_api driver):
//   [NpcDemo] NPC spawned eid=<n> type=<n>
//   [NpcDemo] subclass ok: NpcDemoGreeter health=30.0
//   [NpcDemo] floating text id=<n>
//   [NpcDemo] lookAt task tick <n>
//   [NpcDemo] disabled, objects left in world: 0
//
// Build: the cursestone-example-npc target. Drop the produced
// NpcDemo.so into plugins/.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/Player.h"
#include "cursestone/core/world/World.h"
#include "cursestone/core/scheduler/CallbackTask.h"
#include "cursestone/core/scheduler/ServerScheduler.h"
#include <memory>
#include <string>

namespace {

// The demo NPC body: a Human subclass the factory hands to the world.
class NpcDemoGreeter : public cursestone::entity::Human {
  public:
    NpcDemoGreeter(int64_t rid, cursestone::world::World* w)
        : Human(rid, w ? w->shared_from_this() : nullptr) {
        setNoAi(true);              // stands still; lookAt turns it
        setMaxHealth(30.0f);
        setHealth(30.0f);
        // The greeter keeps the server-default silhouette with a custom
        // skin id — the example shows the skin API without shipping a
        // 2 KB PNG blob.
        setSkin("NpcDemoGreeter", "");
        setNameTag("Greeter");
    }
};

class NpcDemoPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("[NpcDemo] step: onLoad enter");
        // The factory: the world builds one greeter per spawn-by-type.
        // Kind HumanNpc = the body rides the player-list + AddPlayerPacket
        // face with this skin and nametag.
        bool ok = cs::registries::registerEntityType(
            this, kGreeterTypeId, "npcdemo_greeter", {}, 30.0f,
            [](cursestone::world::World* w)
                -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<NpcDemoGreeter>(0, w);
            },
            cs::registries::EntityWireKind::HumanNpc);
        getLogger().info("[NpcDemo] registry: greeter type=%d", ok ? 1 : 0);
        getLogger().info("[NpcDemo] step: onLoad done");
        return ok;
    }

    bool onEnable() override {
        auto* w = getServer()->getDefaultWorld();
        if (!w) {
            getLogger().warn("[NpcDemo] no default world yet; greeter will not spawn");
            return true;
        }
        // Spawn through the type: the core calls the factory and stamps
        // the real runtime id onto the body.
        getLogger().info("[NpcDemo] step: spawn begin");
        const int64_t eid = w->spawnMob(kGreeterTypeId, 8.5, 64.0, 8.5);
        getLogger().info("[NpcDemo] step: spawn returned");
        if (eid < 0) {
            getLogger().warn("[NpcDemo] greeter spawn refused (event cancelled or cap)");
            return true;
        }
        getLogger().info("[NpcDemo] NPC spawned eid=%lld type=%d", (long long)eid,
                         kGreeterTypeId);

        auto body = w->entityObject(eid);
        auto* greeter = body ? dynamic_cast<NpcDemoGreeter*>(body.get()) : nullptr;
        getLogger().info("[NpcDemo] subclass ok: NpcDemoGreeter health=%.1f",
                         greeter ? greeter->health() : -1.0f);
        getLogger().info("[NpcDemo] step: subclass checked");

        // The floating text hovers a block above the greeter's head.
        const int64_t ftid =
            w->spawnFloatingText(8.5, 65.9, 8.5, "Welcome to CurseStone\n(F10 NPC demo)", 0);
        getLogger().info("[NpcDemo] floating text id=%lld", (long long)ftid);
        getLogger().info("[NpcDemo] step: floating text done");

        // The look-at task: every 10 ticks the greeter turns toward the
        // nearest online player (no players = nothing to do).
        npc_eid_ = eid;
        task_id_ = getServer()->getScheduler()->scheduleSync(
            std::make_shared<cursestone::scheduler::CallbackTask>(
                [this] { lookAtTick(); }),
            10, 10);
        getLogger().info("[NpcDemo] step: task scheduled (id=%lld)",
                         (long long)task_id_);
        return true;
    }

    void onDisable() override {
        if (task_id_ >= 0) {
            getServer()->getScheduler()->cancel(task_id_);
            task_id_ = -1;
        }
        // The registry removes this plugin's factory types on disable
        // and the worlds despawn their live bodies — count what is left.
        size_t left = 0;
        for (auto* w : getServer()->getWorlds())
            left += w->entityObjects().size();
        getLogger().info("[NpcDemo] disabled, objects left in world: %zu", left);
        npc_eid_ = -1;
    }

  private:
    static constexpr int32_t kGreeterTypeId = 95; // outside the vanilla 10..48 table

    void lookAtTick() {
        auto* w = getServer()->getDefaultWorld();
        if (!w || npc_eid_ < 0)
            return;
        auto body = w->entityObject(npc_eid_);
        if (!body)
            return;
        // Nearest online player in the greeter's world.
        cursestone::Player* best = nullptr;
        double bestDist = 1e300;
        for (auto* p : getServer()->getOnlinePlayers()) {
            if (!p->spawned() || p->isPendingRemoval() || p->getWorld() != w)
                continue;
            const double dx = p->position().x - body->position().x;
            const double dy = p->position().y - body->position().y;
            const double dz = p->position().z - body->position().z;
            const double d = dx * dx + dy * dy + dz * dz;
            if (d < bestDist) {
                bestDist = d;
                best = p;
            }
        }
        if (best)
            body->lookAt(*best);
        // One marker per 6 task runs (~3 s) keeps the log greppable
        // without flooding it.
        if (++runs_counter_ % 6 == 0)
            getLogger().info("[NpcDemo] lookAt task tick %llu",
                             (unsigned long long)runs_counter_);
    }

    int64_t npc_eid_ = -1;
    int64_t task_id_ = -1;
    uint64_t runs_counter_ = 0;
};

} // namespace

CS_PLUGIN(NpcDemoPlugin, "NpcDemo", "1.0.0", "CurseStoneORG")
