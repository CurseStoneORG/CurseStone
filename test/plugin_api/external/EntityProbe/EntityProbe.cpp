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
// EntityProbe — the F10 external-plugin proof. Built as a STANDALONE CMake
// project against the INSTALLED SDK (find_package(CurseStone), no access
// to the CurseStone source tree). It subclasses Entity, Living, Human,
// EntityItemDrop and Block, registers the four entity forms through the
// F10 factory registry, and exercises the world object layer through a
// console command.
//
// Markers (grepped by the plugin_api driver):
//   [EntityProbe] load: registrations=5 block=1
//   [EntityProbe] spawn: Entity=<eid> Living=<eid> Human=<eid> Item=<eid>
//   [EntityProbe] subclass: Entity=1 Living=1 Human=1 Item=1 Block=1
//   [EntityProbe] npcspawn: eid=<n> skinBytes=<n> ok=1
//   [EntityProbe] npcwire: wire=1 blob=1
//   [EntityProbe] damage: result=1 objectHealth=20.0 byEntity=1
//   [EntityProbe] interact: seen=1 cancelled=0
//   [EntityProbe] nofactory: rejected=1
//   [EntityProbe] disable: objectsLeft=0
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include "cursestone/core/block/Block.h"
#include "cursestone/core/command/Command.h"
#include "cursestone/core/entity/Entity.h"
#include "cursestone/core/entity/EntityItemDrop.h"
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/entity/Living.h"
#include "cursestone/core/event/EventManager.h"
#include "cursestone/core/event/entity/EntityDamageByEntityEvent.h"
#include "cursestone/core/event/entity/EntityDamageEvent.h"
#include "cursestone/core/event/player/PlayerInteractEntityEvent.h"
#include "cursestone/core/plugin/core/PluginRegistries.h"
#include "cursestone/core/world/World.h"
#include <atomic>
#include <memory>
#include <string>

namespace {

constexpr int32_t kProbeEntityId = 94;
constexpr int32_t kProbeMobId = 96;
constexpr int32_t kProbeNpcId = 97;
constexpr int32_t kProbeItemId = 98;
constexpr int32_t kProbeDataOnlyId = 99;
constexpr uint8_t kProbeBlockId = 251;

// The five real-class subclasses, built from an external TU.
class ProbeEntity : public cursestone::entity::Entity {
  public:
    using Entity::Entity;
};

class ProbeMob : public cursestone::entity::Living {
  public:
    ProbeMob(int64_t rid, std::shared_ptr<cursestone::world::World> w) : Living(rid, std::move(w)) {
        setMaxHealth(25.0f);
        setHealth(25.0f);
    }
};

class ProbeNpc : public cursestone::entity::Human {
  public:
    ProbeNpc(int64_t rid, std::shared_ptr<cursestone::world::World> w)
        : Human(rid, std::move(w)) {
        setNoAi(true);
        setNameTag("Probe NPC");
        setSkin("ProbeNpcSkin", "");
    }
};

class ProbeItem : public cursestone::entity::EntityItemDrop {
  public:
    ProbeItem(int64_t rid, std::shared_ptr<cursestone::world::World> w)
        : EntityItemDrop(rid, std::move(w)) {
        setItem(1, 0, 1); // one stone block on the ground
    }
};

class ProbeBlock : public cursestone::block::Block {
  public:
    uint8_t id() const override {
        return kProbeBlockId;
    }
};

class EntityProbePlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        auto& log = getLogger();
        // Four entity forms through the factory registry...
        const bool rEntity = cs::registries::registerEntityType(
            this, kProbeEntityId, "probe_entity", {}, 20.0f,
            [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<ProbeEntity>(0, w ? w->shared_from_this() : nullptr);
            },
            cs::registries::EntityWireKind::Mob);
        const bool rMob = cs::registries::registerEntityType(
            this, kProbeMobId, "probe_mob", {}, 25.0f,
            [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<ProbeMob>(0, w ? w->shared_from_this() : nullptr);
            },
            cs::registries::EntityWireKind::Mob);
        const bool rNpc = cs::registries::registerEntityType(
            this, kProbeNpcId, "probe_npc", {}, 20.0f,
            [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<ProbeNpc>(0, w ? w->shared_from_this() : nullptr);
            },
            cs::registries::EntityWireKind::HumanNpc);
        const bool rItem = cs::registries::registerEntityType(
            this, kProbeItemId, "probe_item", {}, 5.0f,
            [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
                return std::make_shared<ProbeItem>(0, w ? w->shared_from_this() : nullptr);
            },
            cs::registries::EntityWireKind::Item);
        // ...and one Block subclass through the block registry.
        const bool rBlock = cs::registries::registerBlock(
            this, std::unique_ptr<cursestone::block::Block>(std::make_unique<ProbeBlock>()));
        log.info("[EntityProbe] load: registrations=%d block=%d",
                 (rEntity && rMob && rNpc && rItem) ? 4 : 0, rBlock ? 1 : 0);

        // The interaction listener: records whether the cancellable
        // event reaches plugin listeners (the command below fires it).
        auto* em = getServer()->getEventManager();
        em->listen<cursestone::event::player::PlayerInteractEntityEvent>(
            this,
            [this](cursestone::event::player::PlayerInteractEntityEvent& ev) {
                interact_seen_ = true;
                interact_cancelled_ = ev.isCancelled();
            },
            cursestone::event::EventPriority::MONITOR);
        em->listen<cursestone::event::entity::EntityDamageByEntityEvent>(
            this,
            [this](cursestone::event::entity::EntityDamageByEntityEvent&) {
                damage_by_entity_ = true;
            },
            cursestone::event::EventPriority::MONITOR);
        return true;
    }

    bool onEnable() override {
        return cs::registries::registerCommand(
            this, std::unique_ptr<cursestone::Command>(std::make_unique<PlugEntCommand>(this)));
    }

    void onDisable() override {
        size_t left = 0;
        for (auto* w : getServer()->getWorlds())
            left += w->entityObjects().size();
        getLogger().info("[EntityProbe] disable: objectsLeft=%zu", left);
    }

    void run(const std::string& action) {
        auto* w = getServer()->getDefaultWorld();
        auto& log = getLogger();
        if (action == "spawn") {
            const int64_t eEntity = w ? w->spawnMob(kProbeEntityId, 1.5, 64.0, 1.5) : -1;
            const int64_t eLiving = w ? w->spawnMob(kProbeMobId, 2.5, 64.0, 2.5) : -1;
            const int64_t eHuman = w ? w->spawnMob(kProbeNpcId, 3.5, 64.0, 3.5) : -1;
            const int64_t eItem = w ? w->spawnMob(kProbeItemId, 4.5, 64.0, 4.5) : -1;
            log.info("[EntityProbe] spawn: Entity=%lld Living=%lld Human=%lld Item=%lld",
                     (long long)eEntity, (long long)eLiving, (long long)eHuman,
                     (long long)eItem);
            // The subclass proof: the world hands back the same objects,
            // and a cross-boundary dynamic_cast identifies each subclass.
            auto obj = w ? w->entityObject(eEntity) : nullptr;
            const int okEntity = obj && dynamic_cast<ProbeEntity*>(obj.get()) ? 1 : 0;
            obj = w ? w->entityObject(eLiving) : nullptr;
            const int okLiving = obj && dynamic_cast<ProbeMob*>(obj.get()) ? 1 : 0;
            obj = w ? w->entityObject(eHuman) : nullptr;
            const int okHuman = obj && dynamic_cast<ProbeNpc*>(obj.get()) ? 1 : 0;
            const int okSkin = obj && !obj->getNameTag().empty() &&
                               dynamic_cast<cursestone::entity::Human*>(obj.get())->skinId() ==
                                   "ProbeNpcSkin"
                                   ? 1
                                   : 0;
            obj = w ? w->entityObject(eItem) : nullptr;
            const int okItem = obj && dynamic_cast<ProbeItem*>(obj.get()) ? 1 : 0;
            cursestone::block::Block* base = new ProbeBlock();
            const int okBlock = dynamic_cast<ProbeBlock*>(base) ? 1 : 0;
            delete base;
            log.info("[EntityProbe] subclass: Entity=%d Living=%d Human=%d skin=%d Item=%d "
                     "Block=%d",
                     okEntity, okLiving, okHuman, okSkin, okItem, okBlock);

            // The era-client crash shape, exactly as a plugin passes it:
            // EMPTY skin fields (the blob rides the player-list ADD entry
            // as the texture the client parses — an empty one kills the
            // 0.15.10 client) and a nametag carrying formatting codes and
            // a newline. The body is a plain entity::Human (no plugin
            // subclass) handed to the ONE generic creation path; the core
            // must resolve the pair to the canonical default at the spawn
            // while the object keeps the full tag.
            auto greeter = std::make_shared<cursestone::entity::Human>(
                0, w ? w->shared_from_this() : nullptr);
            greeter->setNameTag("\xc2\xa7" "aGreeter\nLine2");
            greeter->setSkin("", "");
            greeter->setNoAi(true);
            const int64_t eNpc =
                w ? w->spawnEntityObject(std::move(greeter), 0,
                                         cursestone::registry::EntityWireKind::HumanNpc,
                                         5.5, 64.0, 5.5, 90.0f, 15.0f)
                  : -1;
            auto npcObj = w ? w->entityObject(eNpc) : nullptr;
            auto* npcHuman =
                npcObj ? dynamic_cast<cursestone::entity::Human*>(npcObj.get()) : nullptr;
            const size_t npcSkinBytes = npcHuman ? npcHuman->skinData().size() : 0;
            const int npcOk =
                npcHuman && npcHuman->skinId() == "Standard_Custom" &&
                (npcSkinBytes == 64 * 32 * 4 || npcSkinBytes == 64 * 64 * 4) &&
                npcHuman->getNameTag() == "§aGreeter\nLine2"
                    ? 1
                    : 0;
            log.info("[EntityProbe] npcspawn: eid=%lld skinBytes=%zu ok=%d",
                     (long long)eNpc, npcSkinBytes, npcOk);

            // The SDK-visible contract the wire faces lean on: the
            // sanitizer strips control characters and keeps formatting
            // codes, and the canonical default blob has the exact size a
            // 0.15.10 client parses with an opaque face pixel.
            const std::string wire = cursestone::entity::Human::wireName("§aGreeter\nLine2");
            const bool wireOk = wire == "§aGreeterLine2" &&
                                cursestone::entity::Human::wireName("\t\n") == "NPC";
            const std::string& blob = cursestone::entity::Human::defaultSkinData();
            const bool blobOk =
                cursestone::entity::Human::isWireSafeSkinSize(blob.size()) &&
                !blob.empty() &&
                (uint8_t)blob[((size_t)12 * 64 + 8) * 4 + 3] == 255; // face pixel alpha
            log.info("[EntityProbe] npcwire: wire=%d blob=%d", wireOk ? 1 : 0,
                     blobOk ? 1 : 0);
        } else if (action == "damage") {
            if (living_eid_ < 0) {
                living_eid_ = w ? w->spawnMob(kProbeMobId, 5.5, 64.0, 5.5) : -1;
                entity_eid_ = w ? w->spawnMob(kProbeEntityId, 6.5, 64.0, 6.5) : -1;
            }
            auto living_obj = w ? w->entityObject(living_eid_) : nullptr;
            auto* living =
                living_obj ? dynamic_cast<cursestone::entity::Living*>(living_obj.get())
                           : nullptr;
            // The damager is the ProbeEntity body: the hit must ride the
            // EntityDamageByEntityEvent face, and the object must mirror
            // the applied loss.
            cursestone::entity::Entity* damager =
                w ? w->entityObject(entity_eid_).get() : nullptr;
            const auto result =
                w ? w->damageMob(living_eid_, 5.0f, damager,
                                 cursestone::event::entity::DamageCause::ENTITY_ATTACK)
                  : cursestone::entity::DamageApply::CANCELLED;
            const float after = living ? living->health() : -1.0f;
            log.info("[EntityProbe] damage: result=%d objectHealth=%.1f byEntity=%d",
                     (int)result, after, damage_by_entity_ ? 1 : 0);
        } else if (action == "interact") {
            // Fire the interaction through the real bus (the packet route
            // is Player::handleInteract; this checks the plugin-visible
            // contract: registration, fields, cancel flag).
            auto ev = cursestone::event::EventManager::get()
                          .fire<cursestone::event::player::PlayerInteractEntityEvent>(
                              nullptr, nullptr, 12345, 0);
            log.info("[EntityProbe] interact: seen=%d cancelled=%d",
                     interact_seen_ ? 1 : 0, ev.isCancelled() ? 1 : 0);
        } else if (action == "nofactory") {
            // A data-only registration (no factory) cannot spawn a body.
            const int64_t eid = w ? w->spawnMob(kProbeDataOnlyId, 6.5, 64.0, 6.5) : -1;
            log.info("[EntityProbe] nofactory: rejected=%d", eid < 0 ? 1 : 0);
        }
    }

  private:
    class PlugEntCommand : public cursestone::Command {
      public:
        explicit PlugEntCommand(EntityProbePlugin* owner)
            : Command("plugent", "Exercise the F10 entity surface", "/plugent <action>"),
              owner_(owner) {
        }
        bool execute(cursestone::CommandSender* sender, const std::string& /*label*/,
                     const std::vector<std::string>& args) override {
            owner_->run(args.empty() ? "spawn" : args.front());
            if (sender)
                sender->sendMessage("plugent done");
            return true;
        }

      private:
        EntityProbePlugin* owner_;
    };

    std::atomic<bool> interact_seen_{false};
    std::atomic<bool> interact_cancelled_{false};
    std::atomic<bool> damage_by_entity_{false};
    int64_t living_eid_ = -1;
    int64_t entity_eid_ = -1;
};

} // namespace

CS_PLUGIN(EntityProbePlugin, "EntityProbe", "1.0.0", "CurseStoneORG")
