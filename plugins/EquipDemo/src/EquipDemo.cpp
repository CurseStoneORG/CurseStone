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
// EquipDemo — the live-equipment NPC demo. Spawns a guard NPC already
// carrying a diamond sword + iron armor, then lets the operator swap the
// stacks LIVE through Human::setHeldItem / setArmorAt: every change is
// re-sent to the current viewers as MobEquipmentPacket /
// MobArmorEquipmentPacket (no respawn needed). This is the regression
// demo for the swallowed-item bug: before the fix a bare NPC had no
// inventory and the setter was a no-op.
//
// Commands:
//   /eqhand <itemId> [count]   — swap the NPC's held stack live
//   /eqarmor <iron|diamond>    — swap the NPC's armor set live
//   /eqguard                   — respawn the NPC
//
// Markers (greppable):
//   [EquipDemo] npc spawned eid=<n> held=<id> armor=<ids>
//   [EquipDemo] hand: eid=<n> item=<id> count=<n>
//   [EquipDemo] armor: eid=<n> set=<name>
//   [EquipDemo] disabled
//
// Build: the cursestone-example-equipdemo target. Drop EquipDemo.so into
// plugins/.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"

#include "cursestone/core/world/World.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/command/Command.h"
#include "cursestone/core/command/CommandSender.h"
#include "cursestone/core/Player.h"

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {

class GuardNpc : public cursestone::entity::Human {
  public:
    GuardNpc(int64_t rid, cursestone::world::World* w)
        : Human(rid, w ? w->shared_from_this() : nullptr) {
        setNoAi(true);
        setSkin("EquipDemo", "");
        setNameTag("Guard");
        // Spawn-time equipment: the add face carries held item + armor
        // (AddPlayerPacket slot fields + the equipment packets).
        setHeldItem({276, 0, 1, {}, {}});              // diamond sword
        setArmorAt(0, {306, 0, 1, {}, {}});            // iron helmet
        setArmorAt(1, {307, 0, 1, {}, {}});            // iron chestplate
        setArmorAt(2, {308, 0, 1, {}, {}});            // iron leggings
        setArmorAt(3, {309, 0, 1, {}, {}});            // iron boots
    }
};

class EquipDemoPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        bool ok = cs::registries::registerEntityType(
            this, kGuardTypeId, "equipdemo_guard", {}, 20.0f,
            [](cursestone::world::World* w)
                -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<GuardNpc>(0, w);
            },
            cs::registries::EntityWireKind::HumanNpc);
        getLogger().info("[EquipDemo] registry: %d", ok ? 1 : 0);
        return ok;
    }

    bool onEnable() override {
        class HandCommand : public cursestone::Command {
          public:
            explicit HandCommand(EquipDemoPlugin* owner)
                : Command("eqhand", "swap the guard's held stack live",
                          "/eqhand <itemId> [count]"), owner_(owner) {}
            bool execute(cursestone::CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) override {
                if (args.empty()) {
                    sender->sendMessage("usage: /eqhand <itemId> [count]");
                    return true;
                }
                const uint16_t id = (uint16_t)std::strtoul(args[0].c_str(), nullptr, 10);
                const int count =
                    args.size() > 1 ? std::atoi(args[1].c_str()) : 1;
                owner_->setHand(id, count, sender);
                return true;
            }

          private:
            EquipDemoPlugin* owner_;
        };
        class ArmorCommand : public cursestone::Command {
          public:
            explicit ArmorCommand(EquipDemoPlugin* owner)
                : Command("eqarmor", "swap the guard's armor set live",
                          "/eqarmor <iron|diamond|none>"), owner_(owner) {}
            bool execute(cursestone::CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) override {
                owner_->setArmor(args.empty() ? "iron" : args[0], sender);
                return true;
            }

          private:
            EquipDemoPlugin* owner_;
        };
        class RespawnCommand : public cursestone::Command {
          public:
            explicit RespawnCommand(EquipDemoPlugin* owner)
                : Command("eqguard", "respawn the equipment NPC", "/eqguard"),
                  owner_(owner) {}
            bool execute(cursestone::CommandSender*, const std::string&,
                         const std::vector<std::string>&) override {
                owner_->spawnNpc();
                return true;
            }

          private:
            EquipDemoPlugin* owner_;
        };
        cs::registries::registerCommand(this, std::make_unique<HandCommand>(this));
        cs::registries::registerCommand(this, std::make_unique<ArmorCommand>(this));
        cs::registries::registerCommand(this, std::make_unique<RespawnCommand>(this));
        spawnNpc();
        return true;
    }

    void onDisable() override {
        auto* w = getServer()->getDefaultWorld();
        if (w && npc_eid_ >= 0)
            w->removeMob(npc_eid_, "plugin-disable");
        npc_eid_ = -1;
        getLogger().info("[EquipDemo] disabled");
    }

  private:
    static constexpr int32_t kGuardTypeId = 98; // outside the vanilla 10..48 table

    // Resolves the live body once per call: the shared_ptr from the world
    // keeps the NPC alive across the command.
    cursestone::entity::Human* body() {
        auto* w = getServer()->getDefaultWorld();
        if (!w || npc_eid_ < 0)
            return nullptr;
        auto obj = w->entityObject(npc_eid_);
        return obj ? dynamic_cast<cursestone::entity::Human*>(obj.get()) : nullptr;
    }

    void setHand(uint16_t id, int count, cursestone::CommandSender* sender) {
        auto* h = body();
        if (!h) {
            sender->sendMessage("[EquipDemo] npc not spawned - /eqguard first");
            return;
        }
        // The setter materializes the inventory on a bare NPC and
        // broadcasts the new stack to the viewers immediately.
        h->setHeldItem({id, 0, (uint8_t)(count > 0 ? count : 1), {}, {}});
        const auto held = h->heldItem();
        const std::string line = "[EquipDemo] hand: eid=" + std::to_string(npc_eid_) +
                                 " item=" + std::to_string(held.id) +
                                 " count=" + std::to_string(held.count);
        getLogger().info("%s", line.c_str());
        sender->sendMessage(line);
    }

    void setArmor(const std::string& set, cursestone::CommandSender* sender) {
        auto* h = body();
        if (!h) {
            sender->sendMessage("[EquipDemo] npc not spawned - /eqguard first");
            return;
        }
        const uint16_t base = set == "diamond" ? 310   // diamond helmet
                              : set == "none"   ? 0
                                                : 306; // iron
        for (int slot = 0; slot < 4; ++slot) {
            const uint16_t id = base ? (uint16_t)(base + slot) : 0;
            h->setArmorAt(slot,
                          id ? cursestone::item::ItemStack{id, 0, 1, {}, {}}
                             : cursestone::item::ItemStack::EMPTY());
        }
        const std::string line = "[EquipDemo] armor: eid=" + std::to_string(npc_eid_) +
                                 " set=" + set;
        getLogger().info("%s", line.c_str());
        sender->sendMessage(line);
    }

    void spawnNpc() {
        auto* w = getServer()->getDefaultWorld();
        if (!w) {
            getLogger().warn("[EquipDemo] no default world yet");
            return;
        }
        if (npc_eid_ >= 0)
            w->removeMob(npc_eid_, "respawn");
        npc_eid_ = w->spawnMob(kGuardTypeId, 28.5, 65.0, 28.5);
        if (npc_eid_ >= 0) {
            if (auto* h = body()) {
                getLogger().info("[EquipDemo] npc spawned eid=%lld held=%d armor=%d,%d,%d,%d",
                                 (long long)npc_eid_, (int)h->heldItem().id,
                                 (int)h->armorAt(0).id, (int)h->armorAt(1).id,
                                 (int)h->armorAt(2).id, (int)h->armorAt(3).id);
            }
        } else {
            getLogger().warn("[EquipDemo] spawn refused");
        }
    }

    int64_t npc_eid_ = -1;
};

} // namespace

CS_PLUGIN(EquipDemoPlugin, "EquipDemo", "1.0.0", "CurseStoneORG")
