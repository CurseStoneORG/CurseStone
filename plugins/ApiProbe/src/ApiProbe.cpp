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
// ApiProbe — the live check for the full plugin-facing surface. The
// /apiprobe command runs a suite of REAL calls through every API family
// the SDK exposes (NbtApi, NetworkApi, WorldApi, the entity/item/equipment
// surface, math) and prints one PASS/FAIL line per check plus a summary,
// so an operator verifies the exposed API on the running server instead
// of trusting the build. The /apiprobe taps sub-command reports the
// PlayerInteractEntityEvent count (both buttons) recorded since enable.
//
// Markers (greppable):
//   [ApiProbe] <family> <what>: PASS|FAIL (detail)
//   [ApiProbe] summary: <passed>/<total> checks passed
//
// Build: the cursestone-example-apiprobe target. Drop the produced
// ApiProbe.so into plugins/.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"

#include "cursestone/core/nbt/NBT.h"
#include "cursestone/core/nbt/tag/CompoundTag.h"
#include "cursestone/core/network/protocol/InteractPacket.h"
#include "cursestone/core/network/protocol/MobEquipmentPacket.h"
#include "cursestone/core/world/World.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/item/ItemStack.h"
#include "cursestone/core/item/ItemNbt.h"
#include "cursestone/core/math/Vector3.hpp"
#include "cursestone/core/event/EventManager.h"
#include "cursestone/core/event/player/PlayerInteractEntityEvent.h"
#include "cursestone/core/command/Command.h"
#include "cursestone/core/command/CommandSender.h"
#include "cursestone/core/Player.h"

#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {

// One probe body: a Human subclass riding the HumanNpc wire face, so the
// equipment + interaction checks run against a REAL spawned body.
class ProbeNpc : public cursestone::entity::Human {
  public:
    ProbeNpc(int64_t rid, cursestone::world::World* w)
        : Human(rid, w ? w->shared_from_this() : nullptr) {
        setNoAi(true);
        setSkin("ApiProbe", "");
        setNameTag("ApiProbe");
    }
};

class ApiProbePlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // The factory: every spawn of the probe type builds one body.
        bool ok = cs::registries::registerEntityType(
            this, kProbeTypeId, "apiprobe_body", {}, 20.0f,
            [](cursestone::world::World* w)
                -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<ProbeNpc>(0, w);
            },
            cs::registries::EntityWireKind::HumanNpc);
        log("registry", ok, "probe type registered");
        // Interaction monitoring: the event now fires for BOTH buttons
        // (right click and left click / phone tap, action 1 or 2).
        getServer()
            ->getEventManager()
            ->listen<cursestone::event::player::PlayerInteractEntityEvent>(
                this,
                [this](cursestone::event::player::PlayerInteractEntityEvent& ev) {
                    if (ev.targetEid != npc_eid_)
                        return;
                    taps_.fetch_add(1, std::memory_order_relaxed);
                    getLogger().info("[ApiProbe] interaction on npc eid=%lld action=%u "
                                     "(1=right 2=left/tap)",
                                     (long long)ev.targetEid,
                                     (unsigned)ev.action);
                });
        return ok;
    }

    bool onEnable() override {
        // The command that runs the suite on demand.
        class ProbeCommand : public cursestone::Command {
          public:
            explicit ProbeCommand(ApiProbePlugin* owner)
                : Command("apiprobe", "run the full plugin API probe",
                          "/apiprobe [taps]"),
                  owner_(owner) {}
            bool execute(cursestone::CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) override {
                if (!args.empty() && args[0] == "taps") {
                    sender->sendMessage("[ApiProbe] taps since enable: " +
                                        std::to_string(
                                            owner_->taps_.load(std::memory_order_relaxed)));
                    return true;
                }
                owner_->runAll(sender);
                return true;
            }

          private:
            ApiProbePlugin* owner_;
        };
        bool ok = cs::registries::registerCommand(
            this, std::make_unique<ProbeCommand>(this));
        log("command", ok, "/apiprobe registered");
        runAll(nullptr); // suite at enable: the markers land in the log
        return true;
    }

    void onDisable() override {
        despawnNpc();
        getServer()->getEventManager()->unlistenAll(this);
        getLogger().info("[ApiProbe] disabled");
    }

  private:
    static constexpr int32_t kProbeTypeId = 96; // outside the vanilla 10..48 table

    void log(const char* what, bool pass, const std::string& detail) {
        ++total_;
        passed_ += pass ? 1 : 0;
        getLogger().info("[ApiProbe] %s: %s (%s)", what, pass ? "PASS" : "FAIL",
                         detail.c_str());
    }

    // ---- NbtApi: build, serialize, parse back ----
    void probeNbt() {
        std::unique_ptr<cursestone::nbt::CompoundTag> root(
            new cursestone::nbt::CompoundTag());
        bool ok = cursestone::nbt::set_string(root.get(), "name", "probe");
        ok = ok && cursestone::nbt::set_int(root.get(), "count", 7);
        ok = ok && cursestone::nbt::set_long(root.get(), "seed", 1234567890123LL);
        log("nbt", ok, "compound fields set");
        std::vector<uint8_t> blob;
        cursestone::nbt::write(root.get(), /*little_endian=*/true, blob);
        log("nbt", !blob.empty(),
            "wrote " + std::to_string(blob.size()) + " bytes");
        std::unique_ptr<cursestone::nbt::Tag> back(
            cursestone::nbt::read(blob.data(), blob.size(), true));
        const char* round =
            back ? cursestone::nbt::get_string(back.get(), "name", "") : "";
        log("nbt", round == std::string("probe"),
            "roundtrip name=" + std::string(round));
        log("nbt", back && cursestone::nbt::get_int(back.get(), "count", -1) == 7,
            "roundtrip count");
        log("nbt",
            back && cursestone::nbt::get_long(back.get(), "seed", -1) == 1234567890123LL,
            "roundtrip seed");
    }

    // ---- NetworkApi: packet construction + encode/decode roundtrips ----
    void probeNetwork() {
        // Every packet class exports since the full-surface exposure;
        // building one here proves a plugin can construct wire objects
        // that previously could not even be NAMED from a plugin (the
        // missing vtable refused the whole .so at dlopen).
        cursestone::network::protocol::InteractPacket tap;
        tap.action = cursestone::network::protocol::InteractPacket::ACTION_LEFT_CLICK;
        tap.target = 4242;
        std::vector<uint8_t> bytes;
        tap.encode(bytes);
        cursestone::network::protocol::InteractPacket echo;
        bool ok = !bytes.empty() && echo.decode(bytes.data(), bytes.size()) &&
                  echo.target == 4242 && echo.action == tap.action;
        log("network", ok, "InteractPacket roundtrip");
        cursestone::network::protocol::MobEquipmentPacket eq;
        eq.eid = 99;
        eq.itemId = 276;
        eq.itemCount = 1;
        eq.itemDamage = 0;
        std::vector<uint8_t> eqBytes;
        eq.encode(eqBytes);
        log("network", !eqBytes.empty(),
            "MobEquipmentPacket encode " + std::to_string(eqBytes.size()) + " bytes");
    }

    // ---- math ----
    void probeMath() {
        const cursestone::math::Vec3 a{10.0, 64.0, 10.0};
        const cursestone::math::Vec3 b{13.0, 68.0, 14.0};
        const double d = a.distance(b); // delta (3,4,4) -> sqrt(41)
        const double want = std::sqrt(41.0);
        log("math", (d - want) * (d - want) < 1e-12,
            "distance=" + std::to_string(d));
        log("math", b.lengthSq() == 13.0 * 13.0 + 68.0 * 68.0 + 14.0 * 14.0,
            "lengthSq");
    }

    // ---- WorldApi + the entity/item/equipment surface ----
    void spawnNpc() {
        auto* w = getServer()->getDefaultWorld();
        if (!w) {
            log("world", false, "no default world yet");
            return;
        }
        despawnNpc();
        npc_eid_ = w->spawnMob(kProbeTypeId, 20.5, 65.0, 20.5);
        auto body = npc_eid_ >= 0 ? w->entityObject(npc_eid_) : nullptr;
        log("world", body != nullptr,
            npc_eid_ >= 0 ? "probe npc eid=" + std::to_string(npc_eid_)
                          : "spawn refused");
        if (!body)
            return;
        // Equipment on a bare NPC: the setter materializes the inventory
        // and re-sends the wire equipment to the current viewers.
        auto* human = dynamic_cast<cursestone::entity::Human*>(body.get());
        if (!human) {
            log("item", false, "body is not a Human");
            return;
        }
        cursestone::item::ItemStack sword{276, 0, 1, {}, {}};
        human->setHeldItem(sword);
        const auto held = human->heldItem();
        log("item", held.id == 276 && held.count == 1,
            "held readback id=" + std::to_string(held.id) +
                " count=" + std::to_string(held.count));
        human->setArmorAt(0, {306, 0, 1, {}, {}}); // iron helmet
        log("item", human->armorAt(0).id == 306, "armor readback");
        // The named-item helper: the display blob rides every slot packet.
        cursestone::item::ItemStack named{
            276, 0, 1, cursestone::item::buildDisplayNbt("Probe Blade"), {}};
        log("item", !named.nbt.empty(),
            "display nbt " + std::to_string(named.nbt.size()) + " bytes");
        log("world", w->refreshEntityEquipment(npc_eid_), "equipment resync");
        log("world", w->setEntityNameTag(npc_eid_, "ApiProbe"), "nametag update");
    }

    void despawnNpc() {
        auto* w = getServer()->getDefaultWorld();
        if (w && npc_eid_ >= 0)
            w->removeMob(npc_eid_, "probe-respawn");
        npc_eid_ = -1;
    }

    void runAll(cursestone::CommandSender* sender) {
        total_ = 0;
        passed_ = 0;
        probeNbt();
        probeNetwork();
        probeMath();
        spawnNpc();
        log("world", getServer()->getDefaultWorld() != nullptr, "default world");
        std::string summary = "[ApiProbe] summary: " + std::to_string(passed_) + "/" +
                              std::to_string(total_) + " checks passed";
        getLogger().info("%s", summary.c_str());
        if (sender)
            sender->sendMessage(summary);
    }

    std::atomic<int> taps_{0};
    int64_t npc_eid_ = -1;
    int total_ = 0;
    int passed_ = 0;
};

} // namespace

CS_PLUGIN(ApiProbePlugin, "ApiProbe", "1.0.0", "CurseStoneORG")
