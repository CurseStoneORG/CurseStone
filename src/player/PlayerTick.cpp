/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
#include "Player.h"
#include "player/PlayerInternal.h"
#include "event/entity/EntityDamageByEntityEvent.h"
#include "event/entity/EntityCombustByEntityEvent.h"
#include "world/World.h"
#include "entity/EntityTypes.h"
#include "item/ItemIds.h"
#include "item/Item.h"
#include "item/ItemTool.h"
#include "world/format/Chunk.h"
#include "utils/CRaii.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/MoveEntityPacket.h"
#include "network/protocol/FullChunkDataPacket.h"
#include "network/protocol/PlayerActionPacket.h"
#include "network/protocol/InteractPacket.h"
#include "network/protocol/SetEntityDataPacket.h"
#include "network/protocol/TakeItemEntityPacket.h"
#include "event/EventManager.h"
#include "event/inventory/InventoryPickupItemEvent.h"
#include "network/protocol/RemoveEntityPacket.h"
#include "command/CommandMap.h"
#include "block/BlockIds.h"
#include "inventory/PlayerInventory.h"
#include "event/EventManager.h"
#include "event/player/PlayerMoveEvent.h"
#include "event/player/PlayerChatEvent.h"
#include "event/player/PlayerInteractEvent.h"
#include "event/player/PlayerInteractEntityEvent.h"
#include "event/player/PlayerToggleSneakEvent.h"
#include "event/player/PlayerToggleSprintEvent.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "redstone/RedstoneManager.h"
#include "nbt/tag/CompoundTag.h"
#include "utils/TextColor.h"
#include "utils/Utils.h"
#include "utils/MainLogger.hpp"
#include <chrono>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace cursestone {

// Wears the held tool after a landed melee hit, following the reference
// Tool::useOn entity branch: one durability point for swords and hoes,
// two for pickaxes, axes and shovels, gated by the Unbreaking roll, and
// a depleted tool breaks. Non-tools keep no wear from punching.
void applyMeleeToolWear(Player& attacker, const item::ItemStack& held, item::Item* heldDef) {
    if (!attacker.getInventory())
        return;
    auto* tool = heldDef ? dynamic_cast<item::ItemTool*>(heldDef) : nullptr;
    if (!tool)
        return;
    // The reference Unbreaking roll caps the level at 3 and only lets a
    // 1-in-(level+1) roll wear the tool.
    int unbreaking = held.enchantmentLevel(item::enchantment::ENCH_UNBREAKING);
    if (unbreaking > 3)
        unbreaking = 3;
    if (std::rand() % (unbreaking + 1) != 0)
        return;
    const item::ToolType type = tool->type();
    const int wear = (type == item::ToolType::SWORD || type == item::ToolType::HOE) ? 1 : 2;
    item::ItemStack next = held;
    next.meta = (uint8_t)(held.meta + wear);
    if (next.meta >= tool->maxDurability())
        next = item::ItemStack::EMPTY(); // A depleted tool breaks.
    attacker.getInventory()->setItemInHand(next);
}

// Broadcasts the pose state (sneak/sprint/bow/on-fire/invisible/breathing)
// to every viewer and to the player itself, riding the complete metadata
// set (buildFullEntityData) with the pose word as the DATA_FLAGS entry. A
// flags-only packet would replace the flag value client-side and clear the
// nametag-show bits (14/15) the spawn metadata set, hiding the nametag
// until the next rejoin. The word is cached, so a call whose state has not
// changed since the last broadcast never touches the wire — that keeps the
// per-tick extinguish paths free of traffic. On the 1.1.x table DATA_FLAGS
// is the LONG property, and bit 33 (BREATHING) is what decides whether the
// local client draws the oxygen bar.
//
// The self copy carries BOTH ids: the client registers the local entity
// under its real runtime id and resolves SetEntityDataPacket against that
// registry (the eid 0 alias exists for UpdateAttributes/EntityEvent,
// not for metadata), so packets addressed to eid 0 are silently dropped
// for it. Sending the real id is what makes the burning overlay and the
// oxygen bar track the server state; the eid 0 alias rides along for
// clients that special-case it — the exact compatibility pattern of the
// sleeping metadata (broadcastSleepMetadata).
void Player::broadcastPoseFlags() {
    if (!srv_)
        return;

    const int64_t flags =
        poseFlagByte(sneaking_, sprinting_, bow_pose_active_, isOnFire(), invisible_,
                     breathing_);
    if (pose_flags_sent_ && flags == last_sent_pose_flags_)
        return; // Nothing changed since the last broadcast.
    pose_flags_sent_ = true;
    last_sent_pose_flags_ = flags;

    // Local player: real runtime id (the packet the client actually
    // applies) plus the eid 0 alias for compatibility.
    auto pk = buildFullEntityData(runtimeId());
    sendPacket(pk);
    sendPacket(buildFullEntityData(0));

    // Remote viewers always resolve the full entity registry, so the
    // runtime id is the only id they need.
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval())
            continue;
        if (!other->spawned())
            continue;
        if (other->getWorld() != getWorld())
            continue; // Same world: a viewer of another world must not
                      // keep receiving pose updates for a body it cannot
                      // see (the ghost's "movement particles").
        other->sendPacket(pk);
    }
}

void Player::setSneaking(bool v) {
    if (sneaking_ == v)
        return; // No state change, no event: listeners never see dup toggles.
    // Let plugins veto the pose change before it lands.
    auto ev = event::EventManager::get().fire<event::player::PlayerToggleSneakEvent>(this, v);
    if (ev.isCancelled())
        return; // Previous sneak state stays.
    sneaking_ = v;
    broadcastPoseFlags();
}

// Parses a UUID string into 16 raw bytes; empty input yields zeros.

// Phase 7: Validate movement and broadcast accepted positions.
void Player::handleMovePlayer(double x, double y, double z, float yaw, float pitch,
                              bool mp_onGround) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    if (isDead())
        return; // Wait for ACTION_SPAWN_SAME_DIMENSION before allowing movement.

    // Reject invalid coordinates and rotations.
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return;
    if (!std::isfinite(yaw) || !std::isfinite(pitch))
        return;
    if (y < -64.0 || y > 320.0)
        return;

    // Convert the reported eye position to feet coordinates.
    double ny = y - kEyeHeight;

    // Apply a generous movement speed limit.
    double dx = x - pos_.x, dy = ny - pos_.y, dz = z - pos_.z;
    double d2 = dx * dx + dy * dy + dz * dz;
    if (d2 > 400.0) {
        // Restore the player's last accepted position.
        auto mp = std::make_shared<network::protocol::MovePlayerPacket>();
        mp->eid = runtimeId();
        mp->x = (float)pos_.x;
        mp->y = (float)(pos_.y + kEyeHeight);
        mp->z = (float)pos_.z;
        mp->yaw = yaw_;
        mp->bodyYaw = yaw_;
        mp->pitch = pitch_;
        mp->mode = network::protocol::MovePlayerPacket::MODE_RESET;
        sendPacket(mp);
        return;
    }

    // Store the client's ground state for fall-damage checks.
    on_ground_fall_check_ = mp_onGround;

    // Fire a movement event so plugins can cancel movement.
    {
        auto ev = event::EventManager::get().fire<event::player::PlayerMoveEvent>(
            this, pos_.x, pos_.y, pos_.z, x, ny, z);
        if (ev.isCancelled()) {
            // Restore the previous position when movement is cancelled.
            auto mp = std::make_shared<network::protocol::MovePlayerPacket>();
            mp->eid = runtimeId();
            mp->x = (float)pos_.x;
            mp->y = (float)(pos_.y + kEyeHeight);
            mp->z = (float)pos_.z;
            mp->yaw = yaw_;
            mp->bodyYaw = yaw_;
            mp->pitch = pitch_;
            mp->mode = network::protocol::MovePlayerPacket::MODE_RESET;
            sendPacket(mp);
            return;
        }
    }

    pos_.x = x;
    pos_.y = ny;
    pos_.z = z;
    yaw_ = yaw;
    pitch_ = pitch;

    // Per-packet velocity estimate (blocks per tick). MovePlayerPacket
    // arrives at the 20 Hz tick rate, so the accepted delta IS the vanilla
    // per-tick motion the throwables inherit (Throwable::shoot adds
    // &thrower.motion to the projectile speed). Clamped to a sane envelope
    // so teleports/lag spikes do not fling bottles.
    vel_est_x_ = dx;
    vel_est_y_ = dy;
    vel_est_z_ = dz;
    constexpr double kMaxVelComponent = 2.0;
    vel_est_x_ = std::max(-kMaxVelComponent, std::min(kMaxVelComponent, vel_est_x_));
    vel_est_y_ = std::max(-kMaxVelComponent, std::min(kMaxVelComponent, vel_est_y_));
    vel_est_z_ = std::max(-kMaxVelComponent, std::min(kMaxVelComponent, vel_est_z_));

    // Track downward movement while airborne — the reference
    // updateFallState semantics: the distance grows while the reported
    // motion descends and only clears once a rise passes the apex it was
    // measured from. A hover frame (dy == 0, which the client reports
    // while it is caught on a block seam) neither grows nor clears the
    // distance, so the landing after the seam still sees the full fall.
    if (!mp_onGround) {
        landing_dust_sent_ = false;
        if (dy < 0.0)
            fall_distance_ += (float)(-dy); // Accumulate falling distance.
        else if (dy > 0.0) {
            // Rising: shrink toward the apex, clear past it.
            if ((float)dy >= fall_distance_)
                fall_distance_ = 0.0f; // Reset the baseline past the apex.
            else
                fall_distance_ -= (float)dy;
        }
    } else if (!landing_dust_sent_ && fall_distance_ > 3.0f) {
        // Hard-landing dust (vanilla Entity::checkFallDamage): a mob that
        // hits a block after a fall over three blocks throws the ground
        // block's particle burst at its feet. The GROUND_DUST entity event
        // used here before is silently ignored by the 0.15.10 client, so
        // the burst now travels as the protocol-84 break-particle
        // LevelEvent — the same event block breaking uses, which also
        // plays the landing thud. The distance itself stays for the
        // hunger/damage tick, which applies fall damage and clears it.
        auto* lvl = getWorld();
        if (lvl) {
            int bx = (int)std::floor(pos_.x);
            int gy = (int)std::floor(pos_.y);
            int bz = (int)std::floor(pos_.z);
            // The landing cell must not be air (the feet cell, or the
            // surface directly below it), like the vanilla onBlock check.
            uint8_t ground = lvl->getBlockId(bx, gy, bz);
            if (ground == 0 && gy > 0)
                ground = lvl->getBlockId(bx, --gy, bz);
            if (ground != 0) {
                lvl->broadcastBlockParticles(bx, gy, bz, ground,
                                             lvl->getBlockData(bx, gy, bz));
                landing_dust_sent_ = true;
            }
        }
    }

    // Track horizontal distance for sprint and swim exhaustion.
    tick_move_dist_ += (float)std::sqrt(dx * dx + dz * dz);
    moved_this_tick_ = true;

    // Broadcast movement only to spawned players in the same world.
    if (srv_) {
        auto me = std::make_shared<network::protocol::MoveEntityPacket>();
        me->eid = runtimeId();
        me->x = (float)pos_.x;
        me->y = (float)(pos_.y + kEyeHeight);
        me->z = (float)pos_.z;
        me->yaw = yaw_;
        me->headYaw = yaw_;
        me->pitch = pitch_;
        for (auto& other : srv_->playersSnapshotRef()) {
            if (other.get() == this)
                continue;
            if (!other->spawned())
                continue;
            if (other->getWorld() != getWorld())
                continue; // Ignore players in other worlds.
            other->sendPacket(me);
        }
    }
}

void Player::handleChat(const std::string& message) {
    if (message.empty())
        return;

    // Strip formatting codes for command parsing but preserve them in chat.
    std::string stripped = TC::clean(message);
    if (stripped.empty())
        return;
    if (stripped.size() > 256)
        stripped.resize(256);

    // Dispatch commands through the command map.
    if (stripped[0] == '/') {
        std::string cmd_line = stripped.substr(1);
        if (srv_ && srv_->getCommandMap()) {
            srv_->getCommandMap()->dispatch(this, cmd_line);
        }
        return;
    }

    // Messages are not rate-gated: fast typing and lag-burst deliveries
    // all reach the broadcast as long as they survive the guards above.
    // Fire the chat event before broadcasting the original message.
    if (srv_) {
        auto ev = event::EventManager::get().fire<event::player::PlayerChatEvent>(this, message);
        if (!ev.isCancelled()) {
            // The client formats chat from its own lang table
            // (chat.type.text = "<%s> %s"), so the broadcast carries the
            // name and the text as parameters — the vanilla "<Steve> hi"
            // look in every client language. The console keeps the plain
            // "name: text" line it has always logged.
            srv_->broadcastTranslation("chat.type.text", {getDisplayName(), ev.message},
                                       getDisplayName() + ": " + ev.message);
        }
    }
}

void Player::handlePlayerAction(int action, int x, int y, int z, int face) {
    // Forward block-breaking animation states to nearby viewers.
    if (action == network::protocol::PlayerActionPacket::ACTION_START_BREAK ||
        action == network::protocol::PlayerActionPacket::ACTION_ABORT_BREAK ||
        action == network::protocol::PlayerActionPacket::ACTION_STOP_BREAK) {
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info(
                "[ACTION] " + cfg_.username + " break action=" + std::to_string(action) + " at " +
                std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z));
        }

        // Reject break actions outside the allowed distance or world height.
        double dx = pos_.x - (x + 0.5);
        double dy = pos_.y - (y + 0.5);
        double dz = pos_.z - (z + 0.5);
        double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > 10000.0 || y < 0 || y >= 256)
            return;

        // Track the earliest un-aborted break start on this block for the
        // vanilla break-speed validation in handleBlockBreak(): a repeated
        // START_BREAK for the same cell keeps the original timestamp, a new
        // cell or an abort restarts the clock.
        if (action == network::protocol::PlayerActionPacket::ACTION_START_BREAK) {
            int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now().time_since_epoch())
                                 .count();
            if (!mining_tracked_ || mining_x_ != x || mining_y_ != y || mining_z_ != z) {
                mining_tracked_ = true;
                mining_start_ms_ = now_ms;
                mining_x_ = x;
                mining_y_ = y;
                mining_z_ = z;
            }
        } else if (action == network::protocol::PlayerActionPacket::ACTION_ABORT_BREAK) {
            mining_tracked_ = false;
        }

        // Fire the left-hand interact for EVERY break start. Some 0.15
        // clients punch with a face outside 0..5 (touch devices aim at a
        // cell, not at a face) — gating the whole event on a valid face
        // made wand-style plugins deaf to those taps (pos1 never set).
        // Only the fire-extinguish lookup below needs a real face.
        if (action == network::protocol::PlayerActionPacket::ACTION_START_BREAK) {
            auto* lvl = getWorld();
            if (lvl) {
                item::ItemStack held{};
                if (inv_)
                    held = inv_->getHeldItem();
                bool inAir = lvl->getBlockId(x, y, z) == 0;
                auto ev = event::EventManager::get().fire<event::player::PlayerInteractEvent>(
                    this,
                    inAir ? event::player::PlayerInteractEvent::LEFT_CLICK_AIR
                          : event::player::PlayerInteractEvent::LEFT_CLICK_BLOCK,
                    x, y, z, face, held);
                if (ev.isCancelled()) {
                    // Restore the held item after a cancelled interaction.
                    if (inv_)
                        sendSlot(inv_->heldSlot());
                } else if (face >= 0 && face < 6) {
                    static const int8_t fx[6] = {0, 0, 0, 0, -1, 1};
                    static const int8_t fy[6] = {-1, 1, 0, 0, 0, 0};
                    static const int8_t fz[6] = {0, 0, -1, 1, 0, 0};
                    int32_t sx = x + fx[face], sy = y + fy[face], sz = z + fz[face];
                    if (sy >= 0 && sy < 256 && lvl->getBlockId(sx, sy, sz) == block::FIRE) {
                        lvl->setBlock(sx, sy, sz, 0, 0);

                        // Notify all viewers that the fire was removed.
                        auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
                        ubp->x = sx;
                        ubp->z = sz;
                        ubp->y = (uint8_t)sy;
                        ubp->blockId = 0;
                        ubp->blockData = 0;
                        ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
                        if (srv_) {
                            for (auto& other : srv_->playersSnapshotRef()) {
                                if (!other || other->getWorld() != lvl)
                                    continue;
                                if (!other->canSeeBlock(sx >> 4, sz >> 4))
                                    continue;
                                if (!other->spawned())
                                    continue;
                                other->sendPacket(ubp);
                            }
                        }
                        cursestone::redstone::notifyNeighbors(lvl, srv_, sx, sy, sz);
                    }
                }
            }
        }

        auto pa = std::make_shared<network::protocol::PlayerActionPacket>();
        pa->eid = runtimeId();
        pa->action = action;
        pa->x = x;
        pa->y = y;
        pa->z = z;
        int32_t bcx = x >> 4, bcz = z >> 4;
        int32_t sent = 0;
        for (auto& other : srv_->playersSnapshotRef()) {
            if (!other || other.get() == this)
                continue;
            if (other->isPendingRemoval())
                continue;
            if (!other->spawned())
                continue;
            if (other->getWorld() != getWorld())
                continue; // Chunk coordinates repeat across worlds; the
                          // world match decides visibility, not the
                          // chunk alone.
            if (!other->canSeeBlock(bcx, bcz))
                continue;
            other->sendPacket(pa);
            ++sent;
        }
        if (srv_ && srv_->debugMode() &&
            action == network::protocol::PlayerActionPacket::ACTION_START_BREAK) {
            utils::MainLogger::get().info("[BREAK-ANIM] " + cfg_.username + " started crack at " +
                                          std::to_string(x) + "," + std::to_string(y) + "," +
                                          std::to_string(z) +
                                          " -> viewers=" + std::to_string(sent));
        }
        return;
    }

    // Handle sprint toggles and synchronize entity flags.
    if (action == network::protocol::PlayerActionPacket::ACTION_START_SPRINT) {
        // Require more than six food points unless the player is creative.
        if (foodLevel() > 6 || isCreative()) {
            if (!sprinting_) {
                // Plugins may hold the sprint off; re-broadcast the truth so
                // the client's prediction resyncs instead of drifting.
                auto ev =
                    event::EventManager::get().fire<event::player::PlayerToggleSprintEvent>(
                        this, true);
                if (ev.isCancelled()) {
                    broadcastPoseFlags();
                    return;
                }
                sprinting_ = true;
                broadcastPoseFlags();
            }
        }
    } else if (action == network::protocol::PlayerActionPacket::ACTION_STOP_SPRINT) {
        if (sprinting_) {
            auto ev = event::EventManager::get().fire<event::player::PlayerToggleSprintEvent>(
                this, false);
            if (ev.isCancelled()) {
                broadcastPoseFlags();
                return;
            }
            sprinting_ = false;
            broadcastPoseFlags();
        }
    }

    // Handle crouching and synchronize the player's pose.
    if (action == network::protocol::PlayerActionPacket::ACTION_START_SNEAK) {
        setSneaking(true);
    } else if (action == network::protocol::PlayerActionPacket::ACTION_STOP_SNEAK) {
        setSneaking(false);
    }

    if (action == network::protocol::PlayerActionPacket::ACTION_SPAWN_SAME_DIMENSION) {
        respawn();
    }

    // Release a drawn bow when the player releases the item.
    if (action == network::protocol::PlayerActionPacket::ACTION_RELEASE_ITEM) {
        releaseBow();
    }

    // Stop sleeping when requested by the client.
    if (action == network::protocol::PlayerActionPacket::ACTION_STOP_SLEEPING) {
        stopSleep();
    }

    // Log crafting table interactions when advanced logging is enabled.
    if (srv_ && srv_->debugMode() && x != 0 && y != 0 && z != 0) {
        auto* lvl = getWorld();
        if (lvl && lvl->getBlockId(x, y, z) == block::WORKBENCH) {
            utils::MainLogger::get().info("[CRAFT] " + cfg_.username + " used crafting table at " +
                                          std::to_string(x) + "," + std::to_string(y) + "," +
                                          std::to_string(z));
        }
    }
}

// Handles melee attacks against player entities and world mobs following
// the reference attack path: the held item sources the base damage
// (per-type tool table plus Sharpness / Smite / Bane), the Knockback
// level scales the shove, the reach and peaceful-difficulty guards
// cancel out-of-range or forbidden hits before the event fires, and a
// landed hit pays the tool durability, the victim's armor wear, the
// thorns retaliation, the Fire Aspect combustion and the attack
// exhaustion. Mob AI goal damage and projectile damage use the victim
// pipeline directly.
void Player::handleInteract(int action, int64_t targetEid) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    if (!srv_)
        return;
    if (isDead())
        return; // Dead players cannot attack.

    // F10: the right-click (use) interaction fires the cancellable
    // PlayerInteractEntityEvent before anything else — listeners can
    // refuse it entirely. The left-click (attack) route keeps its own
    // path: the melee hit lands in EntityDamageByEntityEvent, and a
    // left click (a phone tap on touch clients) on a plugin entity body
    // — which has no damage pipeline of its own — fires the same event
    // with the attack action so plugins see every tap.
    if (action == network::protocol::InteractPacket::ACTION_RIGHT_CLICK) {
        // Resolve the clicked body: connected players first, then the
        // world's records, then the world's plugin entity objects.
        std::shared_ptr<Player> target;
        for (auto& other : srv_->playersSnapshotRef()) {
            if (!other || other.get() == this)
                continue;
            if (other->runtimeId() == targetEid) {
                target = other;
                break;
            }
        }
        if (target && (!target->spawned() || target->isDead()))
            return;
        world::World* lvl = getWorld();
        int32_t recType = 0;
        if (!target && lvl) {
            world::MobEntity* rec = lvl->mob(targetEid);
            if (rec)
                recType = rec->type;
        }
        std::shared_ptr<entity::Entity> body;
        if (lvl) {
            if (auto obj = lvl->entityObject(targetEid))
                body = std::move(obj);
        }
        if (!target && recType == 0 && !body)
            return; // nothing clicked
        auto ev = event::EventManager::get().fire<event::player::PlayerInteractEntityEvent>(
            this, body.get(), targetEid, recType,
            network::protocol::InteractPacket::ACTION_RIGHT_CLICK);
        if (ev.isCancelled())
            return;
        return; // the era has no further vanilla use-on-entity action
    }
    if (action != network::protocol::InteractPacket::ACTION_LEFT_CLICK)
        return;

    // F10 (touch compatibility): on a touch client a plain TAP on an
    // entity IS the left-click (attack) action — the right-click action
    // only arrives on a held press. So the tap has to reach the same
    // cancellable PlayerInteractEntityEvent the right-click route fires,
    // for EVERY body the world carries for this id: a plugin subject
    // created through spawnEntityObject is registered both as a body
    // (entityObject) and as a transient record (mob), and gating on "no
    // record" used to send those taps down the melee pipeline instead,
    // where the plugin could only see them as damage to cancel.
    //   - body present  -> fire the event with the attack action. A
    //     cancellation swallows the whole click: no damage, no knockback,
    //     no hurt animation.
    //   - body + record -> the click may still continue into the vanilla
    //     melee pipeline below when no listener took it (a plugin mob that
    //     wants to be hittable keeps vanilla damage).
    //   - body only     -> nothing else can react: the event was the
    //     interaction, so the click ends here.
    // No attack cooldown is charged for the event itself — the cooldown
    // below only throttles the melee pipeline, and a plugin interaction
    // must not be rate-limited by a damage window it never used.
    {
        world::World* lvl = getWorld();
        std::shared_ptr<entity::Entity> body = lvl ? lvl->entityObject(targetEid) : nullptr;
        if (body) {
            world::MobEntity* rec = lvl->mob(targetEid);
            auto ev = event::EventManager::get()
                          .fire<event::player::PlayerInteractEntityEvent>(
                              this, body.get(), targetEid, rec ? rec->type : 0,
                              network::protocol::InteractPacket::ACTION_LEFT_CLICK);
            if (ev.isCancelled())
                return;
            if (!rec)
                return; // plugin body with no damage pipeline: it owns the reaction
        }
    }

    // Resolve the target runtime ID: connected players first, then the
    // world's mob records (spawn eggs / plugin spawns share the id space).
    std::shared_ptr<Player> target;
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->runtimeId() == targetEid) {
            target = other;
            break;
        }
    }
    if (target && (!target->spawned() || target->isDead()))
        return;

    world::World* lvl = getWorld();
    world::MobEntity* mobTarget = nullptr;
    if (!target && lvl) {
        mobTarget = lvl->mob(targetEid);
        if (mobTarget && (mobTarget->death_tick != 0 || mobTarget->health <= 0.0f))
            mobTarget = nullptr; // A dying body has no more hits to take.
    }
    if (!target && !mobTarget)
        return;

    // The held item sources the base damage: getModifyAttackDamage covers
    // the per-type tool table, the fist default of 1 for everything else,
    // and the Sharpness / Smite / Bane victim bonuses. The Knockback
    // level scales the shove (0.4 base + 0.15 per level).
    item::ItemStack held{};
    item::Item* heldDef = nullptr;
    if (inv_) {
        held = inv_->getHeldItem();
        heldDef = item::Item::get(held.id);
    }
    const float base = heldDef
                           ? heldDef->getModifyAttackDamage(
                                 target ? 0 : (mobTarget ? mobTarget->type : 0), held.ench)
                           : BASE_ATTACK_DAMAGE; // Empty hand: the fist default.
    const float knockback = 0.4f + (float)held.ench.level(item::enchantment::ENCH_KNOCKBACK) * 0.15f;

    if (target) {
        // Spectator attackers cannot attack; creative victims are immune
        // without firing an event (their client would desync on hurt
        // feedback).
        if (isSpectator())
            return;
        if (target->isCreative())
            return;
        // Out-of-reach hits and peaceful-difficulty PvP cancel the event
        // before it fires, exactly like the reference. The era `pvp`
        // server.properties key does not exist here, so only the
        // difficulty guard applies.
        const bool forbidden =
            !canInteract(target->position(), 8.0, 0.5) || srv_->difficulty() == 0;

        event::entity::EntityDamageByEntityEvent ev(
            target.get(), base, this, event::entity::DamageCause::ENTITY_ATTACK);
        ev.setKnockBack(knockback);
        ev.applyReferenceModifiers();
        ev.addAttackerModifiers();
        if (forbidden)
            ev.setCancelled();

        // The victim pipeline fires the event, enforces the 10-tick
        // damage-immunity window, applies the rounded final damage, and
        // shoves the victim away with the event's knockback.
        const entity::DamageApply applied = target->attack(ev.getFinalDamage(), ev);
        if (applied != entity::DamageApply::CANCELLED) {
            // Fire Aspect combusts the victim for four seconds per level.
            const int fireLevel = held.ench.level(item::enchantment::ENCH_FIRE_ASPECT);
            if (fireLevel > 0) {
                event::entity::EntityCombustByEntityEvent combust(
                    this, target.get(), fireLevel * 4, ev.getFireProtectLevel());
                event::EventManager::get().call(combust);
                if (!combust.isCancelled())
                    target->setOnFire(combust.getDuration());
            }
            // Thorns retaliation (survival attackers): the victim's armor
            // strikes back through the attacker's own attack pipeline.
            if (isSurvival()) {
                ev.createThornsDamage();
                if (ev.getThornsDamage() > 0.0f) {
                    event::entity::EntityDamageByEntityEvent thorns(
                        this, ev.getThornsDamage(), target.get(),
                        event::entity::DamageCause::ENTITY_ATTACK);
                    thorns.setKnockBack(0.0f);
                    thorns.applyReferenceModifiers();
                    thorns.addAttackerModifiers();
                    if (attack(thorns.getFinalDamage(), thorns) != entity::DamageApply::CANCELLED) {
                        thorns.useArmors();
                        ev.setThornsArmorUse();
                    }
                }
            }
            // The victim's used armors wear.
            ev.useArmors();
        }
        if (!ev.isCancelled() && isSurvival()) {
            // A landed hit wears the tool (one point for swords and hoes,
            // two for the rest) and costs 0.3 exhaustion.
            applyMeleeToolWear(*this, held, heldDef);
            addExhaustion(0.3f, event::player::PlayerExhaustEvent::CAUSE_ATTACK);
        }

        if (srv_->debugMode()) {
            utils::MainLogger::get().info(
                "[COMBAT] " + cfg_.username + " hit " + target->getName() + " for " +
                std::to_string(base) + " (health now " + std::to_string((int)target->health()) + ")" +
                (applied == entity::DamageApply::KILLED ? " — killed"
                                                        : (applied == entity::DamageApply::CANCELLED
                                                               ? " — CANCELLED (plugin, immunity or reach)"
                                                               : "")));
        }
        return;
    }

    // World mob record victim: the record pipeline fires the event with
    // the same melee damage and knockback, enforces the same immunity
    // window, and runs the era death sequence on lethal hits. Mob records
    // carry no fire state, so Fire Aspect has no effect on them.
    const entity::DamageApply applied =
        lvl->damageMob(targetEid, base, this, event::entity::DamageCause::ENTITY_ATTACK,
                       knockback);
    if (applied != entity::DamageApply::CANCELLED && isSurvival()) {
        applyMeleeToolWear(*this, held, heldDef);
        addExhaustion(0.3f, event::player::PlayerExhaustEvent::CAUSE_ATTACK);
    }

    if (srv_->debugMode()) {
        const char* mobName = entity::mobTypeName(mobTarget->type);
        utils::MainLogger::get().info(
            "[COMBAT] " + cfg_.username + " hit " + (mobName ? mobName : "mob") + " #" +
            std::to_string(targetEid) + " for " + std::to_string(base) + " (health now " +
            std::to_string((int)mobTarget->health) + ")" +
            (applied == entity::DamageApply::KILLED ? " — killed"
                                                    : (applied == entity::DamageApply::CANCELLED
                                                           ? " — CANCELLED (plugin or immunity)"
                                                           : "")));
    }
}

// Returns the player's normalized direction vector.
math::Vector3 Player::getDirectionVector() const {
    const double kDegToRad = M_PI / 180.0;
    double y = -std::sin((double)yaw_ * kDegToRad);
    double xz = std::cos((double)pitch_ * kDegToRad);
    double x = -xz * std::sin((double)yaw_ * kDegToRad);
    double z = xz * std::cos((double)yaw_ * kDegToRad);
    double len = std::sqrt(x * x + y * y + z * z);
    if (len > 0) {
        x /= len;
        y /= len;
        z /= len;
    }
    return math::Vector3{x, y, z};
}

// Phase 8: Stream chunks, maintain the connection, and save player data.
void Player::onUpdate(uint64_t current_tick) {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    if (!logged_in_.load(std::memory_order_relaxed))
        return;

    // Stream chunks continuously, including before the player fully spawns.
    bool awaiting_spawn = awaiting_first_spawn_.load(std::memory_order_relaxed);
    if ((spawned_.load(std::memory_order_relaxed) || awaiting_spawn) && getWorld()) {
        int cx = (int)pos_.x >> 4;
        int cz = (int)pos_.z >> 4;

        // Ordered payloads the transport had to discard are gone for
        // good: the MCPE client never re-requests terrain it did not
        // receive, so a rising drop total means the view has holes the
        // streaming loop would otherwise consider delivered. Clear the
        // sent set and let the spiral below re-send everything; the
        // existing congestion gates pace the refill like any other
        // full re-stream.
        if (adv_iface_) {
            const uint64_t drops = adv_iface_->orderedPayloadDrops(cfg_.ip, cfg_.port);
            if (drops > last_ordered_drops_seen_) {
                last_ordered_drops_seen_ = drops;
                {
                    std::lock_guard<std::mutex> lk(chunks_mtx_);
                    used_chunks_.clear();
                }
                utils::MainLogger::get().info(
                    "[NET] Ordered payload dropped for " + cfg_.username + " (" + cfg_.ip + ":" +
                    std::to_string(cfg_.port) + "), total " + std::to_string(drops) +
                    " - re-streaming view");
            }
        }

        // Detect movement only when crossing a chunk boundary.
        int last_cx, last_cz;
        {
            std::lock_guard<std::mutex> lk(queue_mtx_);
            if (!chunk_queue_.empty()) {
                last_cx = chunk_queue_.front().first;
                last_cz = chunk_queue_.front().second;
            } else {
                last_cx = -999999;
                last_cz = -999999;
            }
        }
        bool moved = (cx != last_cx || cz != last_cz);

        // Build the chunk order for the radius the client last asked for
        // (falls back to the configured distance until the first radius
        // packet arrives). Streaming beyond the client radius would waste
        // bandwidth and let used_chunks_ drift away from what the client
        // actually keeps, so both sides must agree on the same square.
        int vd = client_chunk_radius_.load(std::memory_order_relaxed);
        if (vd <= 0 || vd > cfg_.view_distance)
            vd = cfg_.view_distance;
        if (spiral_cache_radius_ != vd) {
            spiral_cache_ = buildChunkSpiral(vd);
            spiral_cache_radius_ = vd;
        }
        const auto& order = spiral_cache_;
        auto& chunks = getWorld()->chunks();

        // Limit network sends while requesting generation for all visible chunks.
        // Two caps per tick: a chunk COUNT (so one slow generator can never
        // starve the client of variety) and a chunk BYTE budget. The byte
        // budget is the anti-congestion half: an unpaced stream can push
        // several MB/s of reliable datagrams at the client, which overwhelms
        // a real phone link, drives the RakLib inflight window into its
        // ceiling and (before the congestion backlog existed) silently
        // discarded chunk payloads — terrain holes while exploring. Pacing
        // the feed keeps the window under the ceiling on any link that can
        // sustain ~5 MB/s, and the congestion backlog absorbs the rest.
        //
        // The count cap is ADAPTIVE (the "visual chunk loading lag" fix):
        // a 0.15.10 phone remeshes every chunk it receives on its render
        // thread, so N chunks arriving in one tick mean N chunk remeshes
        // inside one client frame — at a constant 3/tick a flying player's
        // client spends every frame remeshing 3 chunks, which is exactly
        // the "visual lag when generating chunks" report. Two regimes:
        //   - steady state (exploring at any legit 0.15 pace: sprint-fly
        //     10.9 m/s ≈ 11.6 chunks/s demand): 1 chunk/tick = 20 chunks/s,
        //     each client frame carries at most ONE remesh and supply still
        //     covers demand with ~70% headroom;
        //   - deep backlog (login, teleports, ring re-streams, post-hitch
        //     recovery, or a faster-than-vanilla flyer): once more than two
        //     full view rows are missing, burst up to 8/tick so the visible
        //     square fills fast — the client is filling a mostly empty
        //     square there and burst remeshing is expected. With the
        //     generation pool at its default width the square usually
        //     generates faster than that, so the SEND pace is what bounds
        //     a teleport fill; 8/tick (160 chunks/s) keeps the fill
        //     generation-bound instead of stream-bound.
        // The transition is self-regulating: if 1/tick cannot keep up with
        // the demand, pending grows past the threshold and bursts drain it.
        // Sizing note: a full overworld column serializes to ~83 KB raw on
        // the wire path (~3 KB after the batch zlib), so 768 KB still lets
        // the 8-chunk burst (~664 KB) go through unimpeded — roughly
        // 24 KB/tick of compressed wire, well under the 5 MB/s figure the
        // window math below assumes — and the budget only bites on
        // extreme payloads.
        constexpr size_t MAX_CHUNK_BYTES_PER_TICK = 768 * 1024;
        const size_t deep_backlog_rows = (size_t)(2 * vd + 1) * 2; // two full view rows

        // Generate missing chunks asynchronously to avoid blocking the main thread.
        auto* pool = srv_ ? srv_->getAsyncPool() : nullptr;

        // Find the unsent chunks under a single lock; the steady state has none.
        std::vector<std::pair<int32_t, int32_t>> pending;
        {
            std::lock_guard<std::mutex> lk(chunks_mtx_);
            for (const auto& pr : order) {
                int32_t chX = cx + pr.first, chZ = cz + pr.second;
                int64_t hash = ((int64_t)chX << 32) | ((uint32_t)chZ);
                if (used_chunks_.count(hash) == 0)
                    pending.emplace_back(chX, chZ);
            }
        }
        // Adaptive count cap — see the streaming comment above: 1 chunk/tick
        // in steady state (one client remesh per frame), 8/tick while the
        // backlog is deeper than two view rows (login, teleport, ring
        // re-stream, recovery, faster-than-vanilla flight). The cap now
        // paces the ENCODE submissions; flushChunkEncodes() below applies
        // the same cap plus the byte budget at SEND time, so arrival
        // pacing at the client is unchanged.
        int max_chunks_this_tick = pending.size() > deep_backlog_rows ? 8 : 1;
        int submitted_this_tick = 0;
        for (const auto& pc : pending) {
            int32_t chX = pc.first, chZ = pc.second;

            // Request chunk generation even when the encode limit has been reached.
            mcp_chunk_t* ch = chunks.getChunkOrRequestAsync(chX, chZ, pool);
            if (!ch)
                continue; // Generation is pending.
            if (submitted_this_tick >= max_chunks_this_tick)
                continue; // The encode submission limit has been reached.

            // Finalize this chunk's queued light work BEFORE snapshotting:
            // a protocol 84 client keeps whatever light came in the
            // FullChunkDataPacket, so sending before the border pass would
            // freeze the seam into the client until the chunk re-streams.
            // The border pass is cheap; on a fresh view it just runs the
            // entry a few ticks earlier than the world-tick drain would.
            getWorld()->flushLightForChunk(chX, chZ);

            // Snapshot (memcpy-bound, main thread) and hand the wire
            // transposition to an AsyncPool worker. The per-tick byte
            // budget below is applied where the wire size is known — at
            // flush time — exactly like the inline serialize path applied
            // it. used_chunks_ marks the chunk only once its packet has
            // actually been handed to the network layer.
            submitChunkEncode(ch, chX, chZ);
            submitted_this_tick++;
        }

        // Send ready encodes strictly in submission order (per-player
        // reorder buffer): tiles ride each chunk packet, mobs ride each
        // chunk, and later encodes that finished first wait for the head
        // slot — the client must never see a chunk's tile NBT before the
        // chunk itself.
        flushChunkEncodes(max_chunks_this_tick, MAX_CHUNK_BYTES_PER_TICK);

        // Start the player once enough chunks have reached the client.
        if (awaiting_spawn) {
            size_t sent_count;
            {
                std::lock_guard<std::mutex> lk(chunks_mtx_);
                sent_count = used_chunks_.size();
            }
            if (sent_count >= (size_t)FIRST_SPAWN_CHUNK_THRESHOLD) {
                awaiting_first_spawn_.store(false, std::memory_order_relaxed);
                doFirstSpawn();
            }
        }

        // Post-spawn tile resync — armed by doFirstSpawn, fires ONE TICK
        // later so the client has processed PLAYER_SPAWN and is in-world
        // when the tiles land. See resendTrackedTiles() for why this is
        // the only delivery a normal 0.15 session ever gets for the
        // pre-spawn chunks' block actors.
        if (tile_resync_pending_) {
            if (tile_resync_at_tick_ == 0) {
                tile_resync_at_tick_ = current_tick + 1;
            } else if (current_tick >= tile_resync_at_tick_) {
                tile_resync_pending_ = false;
                tile_resync_at_tick_ = 0;
                resendTrackedTiles();
            }
        }

        // Complete dimension switching after all visible chunks are sent or timed out.
        if (dimension_spawn_pending_) {
            bool all_sent = true;
            {
                std::lock_guard<std::mutex> lk(chunks_mtx_);
                for (auto& pr : order) {
                    int64_t h = ((int64_t)(cx + pr.first) << 32) | ((uint32_t)(cz + pr.second));
                    if (used_chunks_.count(h) == 0) {
                        all_sent = false;
                        break;
                    }
                }
            }
            bool timed_out = mcp_utils_time_ms() - dimension_switch_ms_ > 10000;
            if (all_sent || timed_out)
                finishDimensionSwitch();
        }

        // Remove out-of-view chunks only after crossing a chunk boundary.
        if (moved) {
            std::unordered_set<int64_t> still_in_view;
            still_in_view.reserve(order.size());
            for (const auto& pr : order)
                still_in_view.insert(((int64_t)(cx + pr.first) << 32) |
                                     ((uint32_t)(cz + pr.second)));
            {
                std::lock_guard<std::mutex> lk(chunks_mtx_);
                for (auto it = used_chunks_.begin(); it != used_chunks_.end();) {
                    if (still_in_view.count(*it) == 0)
                        it = used_chunks_.erase(it);
                    else
                        ++it;
                }
            }
            {
                std::lock_guard<std::mutex> lk(queue_mtx_);
                chunk_queue_.clear();
                chunk_queue_.emplace_back(cx, cz);
            }
        }
    }

    // Update hunger and environmental damage every tick.
    tickHungerAndDamage(current_tick);
    moved_this_tick_ = false; // Reset the movement flag.
    tick_move_dist_ = 0.0f;   // Reset accumulated movement distance.

    // Check whether the player should travel through a Nether portal.
    checkPortal();

    // Food/drink pose safety net: a client that releases the use button
    // mid-bite sends no packet, so the using-item pose raised by the
    // air/block-use path would otherwise stick for viewers. Eating takes
    // 1.6s and re-sent use packets refresh the timer, so a 5s ceiling is
    // generous; the bow draw keeps its manual release path and is never
    // expired here.
    if (srv_ && inv_ && bow_pose_active_ &&
        (int64_t)current_tick - bow_start_action_ > 100) {
        item::ItemStack held = inv_->getHeldItem();
        item::Item* heldDef = item::Item::get(held.id);
        if (heldDef && heldDef->isFood(held.meta))
            broadcastBowPose(false);
    }

    // Pick up nearby dropped items using the vanilla MCPE 0.15.10 pickup volume.
    // Dead players are excluded: the body keeps lying at the death spot
    // while the death screen is open, and without this guard it would
    // re-absorb its own death drops once the pickup delay expires — the
    // drops would vanish for everyone else and the respawned player would
    // find the "dropped" inventory back in its slots.
    if (spawned_.load(std::memory_order_relaxed) && getWorld() && inv_ && !isDead()) {
        auto* lvl = getWorld();
        bool any_picked_up = false;

        // Repeat scans because each pickup changes the inventory state.
        for (int pass = 0; pass < 32; ++pass) {
            auto dropped = lvl->droppedItems();
            bool picked_this_pass = false;

            for (world::DroppedItem* di : dropped) {
                if (!di || di->taken)
                    continue;
                if (di->pickup_delay_ticks > 0)
                    continue;

                // Check overlap with the player's expanded bounding box.
                if (!world::itemWithinPickupVolume(*di, pos_.x, pos_.y, pos_.z))
                    continue;

                cursestone::item::ItemStack pickup;
                pickup.id = di->itemId;
                pickup.count = di->count;
                pickup.meta = (uint8_t)(di->damage & 0xFF);
                pickup.nbt = di->nbt; // Preserve custom item names.

                // Cancellable pickup (F4): cancelling leaves the drop on
                // the ground; the next pass re-checks the same volume.
                {
                    event::inventory::InventoryPickupItemEvent ev(
                        this, inv_, di->eid, (int32_t)di->itemId,
                        (int32_t)(di->damage & 0xFF), (int32_t)di->count);
                    event::EventManager::get().call(ev);
                    if (ev.isCancelled())
                        continue;
                }

                bool can_pickup;
                if ((cfg_.gamemode & 1) != 0) {
                    can_pickup = true;
                } else {
                    can_pickup = inv_->canAddItem(pickup);
                }
                if (!can_pickup)
                    continue;

                // Add items before claiming the dropped entity.
                std::vector<cursestone::item::ItemStack> leftovers = inv_->addItem({pickup});
                int leftover_count = leftovers.empty() ? 0 : leftovers[0].count;
                int absorbed = pickup.count - leftover_count;
                if (absorbed <= 0)
                    continue;

                // Atomically claim the item to prevent duplicate pickups.
                if (!lvl->tryClaimDroppedItem(di->eid)) {
                    // Roll back the inventory change if another player claimed it.
                    cursestone::item::ItemStack rollback;
                    rollback.id = pickup.id;
                    rollback.meta = pickup.meta;
                    rollback.count = absorbed;
                    rollback.nbt = pickup.nbt;
                    inv_->removeItem({rollback});
                    continue;
                }

                // Broadcast removal only when the entire stack is collected.
                if (leftover_count == 0) {
                    int32_t pk_cx = (int32_t)std::floor(di->x) >> 4;
                    int32_t pk_cz = (int32_t)std::floor(di->z) >> 4;
                    int viewers = 0;
                    sendPickupSequence(lvl, di->eid, pk_cx, pk_cz, &viewers);
                    lvl->removeDroppedItem(di->eid);
                    if (srv_ && srv_->debugMode()) {
                        utils::MainLogger::get().info(
                            "[PICKUP] " + cfg_.username +
                            " picked up eid=" + std::to_string(di->eid) + " at chunk " +
                            std::to_string(pk_cx) + "," + std::to_string(pk_cz) +
                            " -> viewers_notified=" + std::to_string(viewers));
                    }
                } else {
                    // Keep partially collected items available for later pickup.
                    di->count = (uint8_t)leftover_count;
                    di->taken = false;
                }

                any_picked_up = true;
                picked_this_pass = true;
                break; // Rescan after the inventory changes.
            }
            if (!picked_this_pass)
                break;
        }
        if (any_picked_up) {
            sendInventory();
        }

        // Collect stuck arrows, but ignore arrows still in flight.
        auto stuckArrows = lvl->arrows();
        for (world::ArrowEntity* a : stuckArrows) {
            if (!a || a->taken || !a->stuck)
                continue;

            // Same vanilla pickup volume as dropped items: the player box
            // grown by 0.5 on every axis (see World.h constants).
            if (!world::itemWithinPickupVolume(a->x, a->y, a->z, pos_.x, pos_.y, pos_.z))
                continue;

            bool can_pickup;
            if ((cfg_.gamemode & 1) != 0) {
                can_pickup = true; // Creative mode ignores inventory capacity.
            } else {
                item::ItemStack arrowIt;
                arrowIt.id = item::ITEM_ARROW;
                arrowIt.count = 1;
                can_pickup = inv_->canAddItem(arrowIt);
            }
            if (!can_pickup)
                continue;

            // Atomically claim the arrow to prevent duplicate pickups.
            if (!lvl->tryClaimArrow(a->eid))
                continue;

            if ((cfg_.gamemode & 1) == 0) {
                item::ItemStack arrowIt;
                arrowIt.id = item::ITEM_ARROW;
                arrowIt.count = 1;
                inv_->addItem({arrowIt});
            }

            // Notify viewers and remove the collected arrow entity, the same
            // Take+Remove sequence the item scan sends.
            int32_t a_cx = (int32_t)std::floor(a->x) >> 4;
            int32_t a_cz = (int32_t)std::floor(a->z) >> 4;
            sendPickupSequence(lvl, a->eid, a_cx, a_cz);
            sendInventory();
            if (srv_ && srv_->debugMode()) {
                utils::MainLogger::get().info("[ARROW] " + cfg_.username +
                                              " collected stuck arrow eid=" +
                                              std::to_string(a->eid));
            }
            break; // Collect at most one arrow per tick.
        }
    }

    // Save player data every 6000 ticks.
    if (spawned_.load(std::memory_order_relaxed) && srv_ &&
        current_tick - last_save_tick_ >= 6000) {
        last_save_tick_ = current_tick;
        if (named_tag_) {
            // Update position and rotation before saving player data.
            cursestone::nbt::set_double(named_tag_.get(), "PosX", pos_.x);
            cursestone::nbt::set_double(named_tag_.get(), "PosY", pos_.y);
            cursestone::nbt::set_double(named_tag_.get(), "PosZ", pos_.z);
            cursestone::nbt::set_float(named_tag_.get(), "Yaw", yaw_);
            cursestone::nbt::set_float(named_tag_.get(), "Pitch", pitch_);
            cursestone::nbt::set_short(named_tag_.get(), "Health", (int16_t)health());
            cursestone::nbt::set_short(named_tag_.get(), "Hunger", (int16_t)foodLevel());
            cursestone::nbt::set_float(named_tag_.get(), "FoodSaturation", food_saturation_);
            cursestone::nbt::set_float(named_tag_.get(), "FoodExhaustion", food_exhaustion_);
            cursestone::nbt::set_int(named_tag_.get(), "playerGameType", cfg_.gamemode);
            cursestone::nbt::set_long(named_tag_.get(), "lastPlayed", (int64_t)mcp_utils_time_ms());
            srv_->saveOfflinePlayerData(cfg_.username, named_tag_);
        }
    }
}

// Client-initiated pickup claim: the real 0.15.10 client adds a dropped
// item to its inventory the moment the entity touches its pickup volume
// and reports the new slot with a ContainerSetSlotPacket — it knows
// nothing about the server's own pickup delay (40 ticks by default).
// For ~2 seconds after every drop the survival floating-buffer validation
// rejects that slot write (the item is not in the cursor buffer); a bare
// rejection makes the server re-assert the slot as EMPTY, the client's
// freshly picked item vanishes, and the client re-picks the still-visible
// drop in a loop. When the written stack exactly matches a dropped item
// inside this player's pickup volume, claim that entity (the same atomic
// claim the scan uses, so two clients cannot both take it) and accept the
// write instead of wiping the slot.
//
// The 0.15.10 client handles TakeItemEntityPacket in
// ClientNetworkHandler::handle(): it resolves the item with
// Level::getEntity(EntityUniqueID), requires the hit to be an ItemEntity
// with a usable ItemInstance, resolves the player with
// Level::getPlayer(EntityUniqueID), and only then spawns the
// TakeAnimationParticle (3-tick absorb animation, its own snapshot of the
// item entity) and plays the random.pop sound. The packet therefore needs
// BOTH real entity ids: Level::getPlayer(0) never resolves, so the
// eid=0 self-addressed form would leave the pickup without an absorb
// animation for the one player who is looking at the item.
// RemoveEntityPacket follows in the same tick on purpose: the particle no
// longer depends on the live entity, so the immediate despawn is invisible
// (the vanilla same-tick sequence).
void Player::sendPickupSequence(world::World* lvl, int64_t taken_eid, int32_t cx, int32_t cz,
                                int* viewers) {
    if (!srv_ || !lvl)
        return;

    auto take = std::make_shared<network::protocol::TakeItemEntityPacket>();
    take->target = taken_eid;
    take->entityId = runtimeId();
    auto remove = std::make_shared<network::protocol::RemoveEntityPacket>();
    remove->eid = taken_eid;

    int count = 0;
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval() || !other->spawned())
            continue;
        if (other->getWorld() != lvl)
            continue; // Dropped items live in one world.
        if (!other->canSeeBlock(cx, cz))
            continue;
        other->sendPacket(take);
        other->sendPacket(remove);
        ++count;
    }

    sendPacket(take);
    sendPacket(remove);
    if (viewers)
        *viewers = count;
}

bool Player::tryClaimNearbyDrop(const item::ItemStack& want) {
    if (!spawned_.load(std::memory_order_relaxed) || !getWorld() || !inv_ || !srv_)
        return false;
    if (want.id == 0 || want.count <= 0)
        return false;
    auto* lvl = getWorld();
    for (world::DroppedItem* di : lvl->droppedItems()) {
        if (!di || di->taken)
            continue;
        // Ignore pickup_delay_ticks on purpose: this write is the client
        // reporting a pickup it already performed locally.
        if (di->itemId != want.id || di->count != (uint8_t)want.count)
            continue;
        if ((uint8_t)(di->damage & 0xFF) != want.meta)
            continue;
        if (!want.nbt.empty() && di->nbt != want.nbt)
            continue;
        if (!world::itemWithinPickupVolume(*di, pos_.x, pos_.y, pos_.z))
            continue;
        if (!lvl->tryClaimDroppedItem(di->eid))
            continue; // Another player claimed it first.

        // Same viewer notification the server-side pickup scan sends.
        int32_t cx = (int32_t)std::floor(di->x) >> 4;
        int32_t cz = (int32_t)std::floor(di->z) >> 4;
        int viewers = 0;
        sendPickupSequence(lvl, di->eid, cx, cz, &viewers);
        lvl->removeDroppedItem(di->eid);
        if (srv_->debugMode()) {
            utils::MainLogger::get().info(
                "[PICKUP] " + cfg_.username + " picked up eid=" +
                std::to_string(di->eid) + " at chunk " + std::to_string(cx) + "," +
                std::to_string(cz) + " -> viewers_notified=" + std::to_string(viewers) +
                " (client-initiated)");
        }
        return true;
    }
    return false;
}

void Player::sendPosition(double x, double y, double z, double yaw, double pitch, uint8_t mode) {
    // The internal Y coordinate represents feet; the packet uses eye height.
    auto pk = std::make_shared<network::protocol::MovePlayerPacket>();
    pk->eid = runtimeId();
    pk->x = (float)x;
    pk->y = (float)(y + kEyeHeight);
    pk->z = (float)z;
    pk->yaw = (float)yaw;
    pk->bodyYaw = (float)yaw;
    pk->pitch = (float)pitch;
    pk->mode = mode;
    pk->onGround = onGround();
    sendPacket(pk);
}
} // namespace cursestone