/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
#include "Player.h"
#include "player/PlayerInternal.h"
#include "world/World.h"
#include "block/BlockIds.h"
#include "network/protocol/UpdateAttributesPacket.h"
#include "network/protocol/MobEffectPacket.h"
#include "network/protocol/SetEntityDataPacket.h"
#include "network/protocol/SetHealthPacket.h"
#include "event/entity/EntityDamageEvent.h"
#include "event/EventManager.h"
#include "event/player/PlayerExhaustEvent.h"
#include "event/player/PlayerHungerChangeEvent.h"
#include "world/particle/GenericParticle.h"
#include "world/particle/ParticleFamily.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace cursestone {

// Synchronize health attributes whenever Player::setHealth() is called.
// The client updates the hearts the instant this packet arrives.
void Player::sendHealthAttribute() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    // The client resolves attribute packets against the runtime entity
    // registry; eid 0 does not reach the local player here.
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry h;
    h.name = "minecraft:health";
    h.min = 0.0f;
    h.max = maxHealth();
    h.value = health();
    h.defaultValue = 20.0f;
    pk->entries.push_back(h);
    sendPacket(pk);
}

// Synchronize hunger, saturation, and exhaustion attributes.
void Player::sendFoodLevel() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    // Attribute packets must carry the real runtime id to reach the local player.
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry e;
    e.name = "minecraft:player.hunger";
    e.min = 0.0f;
    e.max = 20.0f;
    e.value = (float)foodLevel();
    e.defaultValue = 20.0f;
    pk->entries.push_back(e);
    network::protocol::UpdateAttributesPacket::Entry s;
    s.name = "minecraft:player.saturation";
    s.min = 0.0f;
    s.max = 20.0f;
    s.value = food_saturation_;
    s.defaultValue = 5.0f;
    pk->entries.push_back(s);
    network::protocol::UpdateAttributesPacket::Entry x;
    x.name = "minecraft:player.exhaustion";
    x.min = 0.0f;
    x.max = 5.0f;
    x.value = food_exhaustion_;
    x.defaultValue = 0.0f;
    pk->entries.push_back(x);
    sendPacket(pk);
}

// Send all health and hunger attributes in a single packet.
void Player::sendAllAttributes() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    // Attribute packets must carry the real runtime id to reach the local player.
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry h;
    h.name = "minecraft:health";
    h.min = 0.0f;
    h.max = maxHealth();
    h.value = health();
    h.defaultValue = 20.0f;
    pk->entries.push_back(h);
    // The 1.1.x client derives the local player's walk/sprint speed from
    // the movement attribute: getSpeed() reads the instance keyed under the
    // registry name, so a packet carrying any other name never reaches it
    // and the client keeps walking on its uninitialized fallback speed. The
    // era reference sends minecraft:movement on every spawn sync. Effect
    // multipliers ride their own packet via sendMovementSpeedAttribute().
    network::protocol::UpdateAttributesPacket::Entry m;
    m.name = "minecraft:movement";
    m.min = 0.0f;
    m.max = 340282346638528859811704183484516925440.0f;
    m.value = movement_speed_base_;
    m.defaultValue = 0.1f;
    pk->entries.push_back(m);
    network::protocol::UpdateAttributesPacket::Entry f;
    f.name = "minecraft:player.hunger";
    f.min = 0.0f;
    f.max = 20.0f;
    f.value = (float)foodLevel();
    f.defaultValue = 20.0f;
    pk->entries.push_back(f);
    network::protocol::UpdateAttributesPacket::Entry s;
    s.name = "minecraft:player.saturation";
    s.min = 0.0f;
    s.max = 20.0f;
    s.value = food_saturation_;
    s.defaultValue = 5.0f;
    pk->entries.push_back(s);
    network::protocol::UpdateAttributesPacket::Entry x;
    x.name = "minecraft:player.exhaustion";
    x.min = 0.0f;
    x.max = 5.0f;
    x.value = food_exhaustion_;
    x.defaultValue = 0.0f;
    pk->entries.push_back(x);
    sendPacket(pk);
}

// The single damage-feedback point for the local player body: every
// damage cause (mob melee, arrows, environment, plugins) funnels through
// Living::applyDamage -> onHealthChanged, so one packet sequence covers
// them all. Verified against the 0.15.10 client:
//   - EntityEvent(HURT) with the REAL eid: every client that holds the
//     victim in its entity registry resolves the body and runs
//     Mob::handleEntityEvent(2), which stamps the hurt timers and plays
//     the body's hurt sound (game.player.hurt for players). The client's
//     registry keys entities by the server-assigned runtime id — the
//     era's eid-0 self alias is a 0.8.x relic that resolves to nothing
//     (the pickup Take RE proved Level::getPlayer(0) is null) — so no
//     alias packet goes out.
//   - SetHealthPacket: the client's LegacyClientNetworkHandler funnels it
//     into LocalPlayer::hurtTo, which stamps the hurt-time fields (10
//     ticks) the red vignette renders. It carries NO sound — that rides
//     the entity event above (or the client's own arrow-touch
//     prediction, which World::tickArrows keeps alive for survival
//     bodies).
//   - UpdateAttributesPacket keeps the hearts bar authoritative.
// All three go out immediately (unordered flush right after the send):
// hurt feedback is perceived-latency-critical, and an end-of-tick batch
// flush puts it a full phase behind the strike on heavy ticks.
void Player::onHealthChanged() {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    if (isDead())
        return;

    // Every spawned player in this world — the victim included, through
    // the real entity id — resolves the red flash + hurt sound from one
    // shared packet (Living::broadcastHurtFlash). The world override is
    // mandatory here: Entity::world_ stays null for player bodies (they
    // are constructed before login and keep their live world in the
    // Player-scope member), so the base Entity::world_ lookup compared
    // every viewer against nullptr, the audience pre-pass found nobody
    // and the whole broadcast was skipped — no client ever received the
    // hurt event for a player victim. The survival attacker's own flash
    // comes from its client's attack prediction, which masked the gap; a
    // CREATIVE attacker has no prediction and saw no flash at all.
    // The VICTIM's gamemode must not decide what VIEWERS see either:
    // creative bodies still take void and server-side custom damage.
    broadcastHurtFlash(getWorld());

    if (!isCreative()) {
        // Self hearts: vignette flash + health bar on the victim's own
        // client. Creative clients render no hearts HUD and vanilla
        // creative bodies take no attack damage, so the local vignette
        // stays survival-only.
        auto sh = std::make_shared<network::protocol::SetHealthPacket>();
        sh->health = std::max(0, (int32_t)health());
        sendPacket(sh);
        flushUnorderedNow();
    }

    sendHealthAttribute();
}

// Extend the burn timer without restarting an active burn. The pose flag
// broadcast only fires on the idle -> burning transition (the on-fire
// overlay turns on exactly once); broadcastPoseFlags() internally skips
// identical flag bytes, so extensions of an already-burning player are
// packet-free as well.
void Player::setOnFire(int seconds) {
    int ticks = seconds * 20;
    if (ticks <= fire_ticks_)
        return; // Keep the existing burn when it lasts longer.
    bool wasBurning = fire_ticks_ > 0;
    fire_ticks_ = ticks;
    if (!wasBurning)
        broadcastPoseFlags();
}

// Clear the burn timer and drop the on-fire flag from every client (self
// overlay and remote viewers). Idempotent by construction: broadcastPoseFlags
// compares the flag byte against the last one sent and skips the wire when
// nothing changed, and the water rule in tickHungerAndDamage guards the call
// with fire_ticks_ > 0, so a wading player costs zero extinguish traffic.
void Player::extinguishFire() {
    was_on_fire_ = false;
    fire_ticks_ = 0;
    broadcastPoseFlags(); // Burning -> idle transition refreshes the flags.
}

// Accumulate exhaustion and drain saturation before food, except on Peaceful difficulty.
// Every increment goes through PlayerExhaustEvent first: listeners may
// rewrite the amount (validated to a finite, non-negative value) or
// cancel the whole increment. Nested calls — a listener touching hunger
// while the event dispatches — apply silently through the re-entrancy
// guard so a callback can never recurse into another dispatch.
void Player::addExhaustion(float amount, int32_t cause) {
    if (amount <= 0.0f)
        return;
    if (mechanic_event_depth_ == 0) {
        ++mechanic_event_depth_;
        auto ev = event::EventManager::get().fire<event::player::PlayerExhaustEvent>(this,
                                                                                      amount,
                                                                                      cause);
        --mechanic_event_depth_;
        if (ev.isCancelled())
            return;
        amount = ev.amount();
        if (!std::isfinite(amount) || amount <= 0.0f)
            return;
    }
    food_exhaustion_ += amount;
    if (srv_ && srv_->difficulty() >= 1) {
        while (food_exhaustion_ >= 4.0f) {
            food_exhaustion_ -= 4.0f;
            if (food_saturation_ > 0.0f) {
                food_saturation_ = std::max(0.0f, food_saturation_ - 1.0f);
            } else {
                int h = foodLevel();
                setFoodLevel(h > 0 ? h - 1 : 0, event::player::HungerChangeReason::EXHAUSTION);
            }
        }
    }
    // Clamp the displayed value without discarding accumulated exhaustion.
    food_exhaustion_ = std::min(5.0f, food_exhaustion_);
    food_attrs_dirty_ = true;
}

// Apply a food level change through PlayerHungerChangeEvent. The event
// runs before the value moves; listeners may rewrite the new level
// (clamped to the protocol's 0..20 range) or cancel to keep the old one.
// While the event dispatches, nested setFoodLevel calls from listener
// side-effects apply directly — no nested dispatch, no loops.
void Player::setFoodLevel(int f, event::player::HungerChangeReason reason) {
    int target = f;
    if (mechanic_event_depth_ == 0) {
        ++mechanic_event_depth_;
        auto ev = event::EventManager::get().fire<event::player::PlayerHungerChangeEvent>(
            this, foodLevel(), target, reason);
        --mechanic_event_depth_;
        if (ev.isCancelled())
            return;
        target = std::clamp(ev.getNewLevel(), 0, 20);
    }
    entity::Human::setFoodLevel(target);
}

// Create a protocol 84 effect packet for the specified entity and event.
// The vanilla integrated server (ServerPlayer::onEffectRemoved @
// 0x00B2CA08) strips an effect removal down to the identifying fields:
// amplifier, particles and duration all leave as zero. The 0.15.10
// client ignores them for REMOVE, but sending the real values would
// differ from the reference bytes.
namespace {
std::shared_ptr<network::protocol::MobEffectPacket> makeEffectPacket(uint64_t eid,
                                                                     const entity::Effect& e,
                                                                     uint8_t eventId) {
    auto pk = std::make_shared<network::protocol::MobEffectPacket>();
    pk->eid = eid;
    pk->eventId = eventId;
    pk->effectId = (uint8_t)e.id();
    if (eventId == network::protocol::MobEffectPacket::EVENT_REMOVE) {
        pk->amplifier = 0;
        pk->particles = false;
        pk->duration = 0;
    } else {
        pk->amplifier = (uint8_t)e.amplifier();
        pk->particles = true;
        pk->duration = e.duration();
    }
    return pk;
}
} // namespace

// Send effect updates to the owner and other spawned players in the same world.
// MobEffectPacket is resolved against the client's entity registry, so every
// packet carries the real runtime id (eid 0 is only special-cased for
// UpdateAttributesPacket, never for effects).
void Player::sendEffectPacket(const entity::Effect& e, uint8_t eventId) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    sendPacket(makeEffectPacket(runtimeId(), e, eventId));
    if (!srv_)
        return;
    auto others = makeEffectPacket(runtimeId(), e, eventId);
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval() || !other->spawned())
            continue;
        if (other->getWorld() != getWorld())
            continue;
        other->sendPacket(others);
    }
}

// Recompute the blended effect tint (the reference
// Entity::recalculateEffectColor: per-effect RGB weighted by
// amplifier+1) and broadcast it to same-world viewers as
// DATA_POTION_COLOR / DATA_POTION_AMBIENT metadata — the properties
// the 0.15.10 client reads to draw the swirling potion particles
// around an affected entity. An empty effect list sends the zero
// color so lingering particles clear.
// Blended potion-effect particle color; 0 when no effect is active.
uint32_t Player::blendedEffectColor() const {
    uint32_t r = 0, g = 0, b = 0;
    int count = 0;
    for (const auto& e : effects()) {
        uint32_t c = entity::Effect::colorOf(e->id());
        int weight = e->amplifier() + 1;
        r += ((c >> 16) & 0xFF) * (uint32_t)weight;
        g += ((c >> 8) & 0xFF) * (uint32_t)weight;
        b += (c & 0xFF) * (uint32_t)weight;
        count += weight;
    }
    if (count == 0)
        return 0;
    return ((r / (uint32_t)count) << 16) | ((g / (uint32_t)count) << 8) |
           (b / (uint32_t)count);
}

void Player::broadcastPotionColor() {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    uint32_t color = blendedEffectColor();
    auto pk = std::make_shared<network::protocol::SetEntityDataPacket>();
    pk->eid = runtimeId(); // Viewers resolve the tint against the real entity id.
    network::protocol::SetEntityDataPacket::Entry col;
    col.index = network::protocol::SetEntityDataPacket::PROP_POTION_COLOR;
    col.type = network::protocol::SetEntityDataPacket::TYPE_INT;
    col.ival = (int32_t)color;
    pk->entries.push_back(col);
    network::protocol::SetEntityDataPacket::Entry amb;
    amb.index = network::protocol::SetEntityDataPacket::PROP_POTION_AMBIENT;
    amb.type = network::protocol::SetEntityDataPacket::TYPE_BYTE;
    amb.ival = 0; // No ambient concept on this server yet.
    pk->entries.push_back(amb);
    // The owner needs the tint too: the client draws the swirl around the
    // local player from this metadata, not from MobEffectPacket.
    sendPacket(pk);
    if (!srv_)
        return;
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval() || !other->spawned())
            continue;
        if (other->getWorld() != getWorld())
            continue;
        other->sendPacket(pk);
    }
}

// Push the underwater air property (Entity DATA_AIR, protocol 84 short) to
// the owner and every same-world viewer. The 0.15.10 client reads it to
// draw the remote bubble state; the local client also resolves eid 0.
void Player::sendAir() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto build = [&](int64_t eid) {
        auto pk = std::make_shared<network::protocol::SetEntityDataPacket>();
        pk->eid = eid;
        network::protocol::SetEntityDataPacket::Entry air;
        air.index = network::protocol::SetEntityDataPacket::PROP_AIR;
        air.type = network::protocol::SetEntityDataPacket::TYPE_SHORT;
        air.ival = air_ticks_;
        pk->entries.push_back(air);
        return pk;
    };
    sendPacket(build(0));
    sendPacket(build(runtimeId()));
    if (!srv_)
        return;
    auto viewerPk = build(runtimeId());
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval() || !other->spawned())
            continue;
        if (other->getWorld() != getWorld())
            continue;
        other->sendPacket(viewerPk);
    }
}

void Player::onEffectAdded(const entity::Effect& e) {
    sendEffectPacket(e, network::protocol::MobEffectPacket::EVENT_ADD);
    broadcastPotionColor();
    switch (e.id()) {
        case entity::EFF_SPEED:
        case entity::EFF_SLOWNESS:
            sendMovementSpeedAttribute();
            break;
        case entity::EFF_HEALTH_BOOST:
            applyHealthBoost();
            break;
        case entity::EFF_INVISIBILITY:
            if (!invisible_) {
                invisible_ = true;
                broadcastPoseFlags();
            }
            break;
        case entity::EFF_ABSORPTION:
            // Vanilla fills the generic.absorption pool with one extra
            // heart (2 points) per level — 4 points at level I.
            setAbsorption(4.0f * (e.amplifier() + 1));
            break;
        default:
            break;
    }
}

void Player::onEffectModified(const entity::Effect& e) {
    sendEffectPacket(e, network::protocol::MobEffectPacket::EVENT_MODIFY);
    broadcastPotionColor();
    if (e.id() == entity::EFF_SPEED || e.id() == entity::EFF_SLOWNESS)
        sendMovementSpeedAttribute();
    if (e.id() == entity::EFF_HEALTH_BOOST)
        applyHealthBoost();
    if (e.id() == entity::EFF_ABSORPTION)
        setAbsorption(4.0f * (e.amplifier() + 1));
}

void Player::onEffectRemoved(const entity::Effect& e) {
    sendEffectPacket(e, network::protocol::MobEffectPacket::EVENT_REMOVE);
    broadcastPotionColor();
    if (e.id() == entity::EFF_SPEED || e.id() == entity::EFF_SLOWNESS)
        sendMovementSpeedAttribute();
    if (e.id() == entity::EFF_HEALTH_BOOST)
        applyHealthBoost();
    if (e.id() == entity::EFF_INVISIBILITY && invisible_) {
        invisible_ = false;
        broadcastPoseFlags();
    }
    if (e.id() == entity::EFF_ABSORPTION && absorption() > 0.0f)
        setAbsorption(0.0f);
}

// Push the vanilla absorption attribute. The client reads it from
// UpdateAttributesPacket to draw the absorption heart row above the health
// bar; without it the extra hearts never appear even though the server
// absorbs damage.
void Player::sendAbsorptionAttribute() {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry e;
    e.name = "minecraft:absorption";
    e.min = 0.0f;
    e.max = 340282346638528859811704183484516925440.0f;
    e.value = absorption();
    e.defaultValue = 0.0f;
    pk->entries.push_back(e);
    sendPacket(pk);
}

void Player::setAbsorption(float v) {
    entity::Living::setAbsorption(v);
}

// Attribute-side callback shared with the base damage pipeline.
void Player::onAbsorptionChanged() {
    sendAbsorptionAttribute();
}

// The hunger effect drains one food point per occurrence on the 40>>amp
// interval (Effect::canTick), matching the era reference Effect::applyEffect
// for HUNGER in getFood(getFood() - 1)).
void Player::onHungerEffectTick(int amplifier) {
    (void)amplifier;
    if (foodLevel() > 0)
        setFoodLevel(foodLevel() - 1, event::player::HungerChangeReason::HUNGER_EFFECT);
}

// Restore one food point and one saturation point per effect interval.
void Player::onSaturationEffectTick(int amplifier) {
    (void)amplifier;
    food_saturation_ = std::min(20.0f, food_saturation_ + 1.0f);
    setFoodLevel(std::min(20, foodLevel() + 1),
                 event::player::HungerChangeReason::SATURATION_EFFECT);
    food_attrs_dirty_ = true;
}

// Recalculate movement speed from its base to avoid stacking drift.
void Player::sendMovementSpeedAttribute() {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    float speed = movement_speed_base_;
    if (const entity::Effect* sp = getEffect(entity::EFF_SPEED))
        speed *= 1.0f + 0.2f * (sp->amplifier() + 1);
    if (const entity::Effect* sl = getEffect(entity::EFF_SLOWNESS))
        speed *= std::max(0.0f, 1.0f - 0.15f * (sl->amplifier() + 1));
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    // Attribute packets must carry the real runtime id to reach the local player.
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry e;
    e.name = "minecraft:movement";
    e.min = 0.0f;
    e.max = 340282346638528859811704183484516925440.0f;
    e.value = speed;
    e.defaultValue = 0.1f;
    pk->entries.push_back(e);
    sendPacket(pk);
}

// Recompute the Health Boost capacity from the active effect: the era
// value is 4 health points per amplifier level over the vanilla 20-point
// base. Recomputed from the effect (never delta-stacked) so expiry
// restores the plain pool; the current health clamps into the new limit.
void Player::applyHealthBoost() {
    float boost = 0.0f;
    if (const entity::Effect* hb = getEffect(entity::EFF_HEALTH_BOOST))
        boost = 4.0f * (hb->amplifier() + 1);
    setMaxHealth(20.0f + boost);
    if (health() > maxHealth())
        setHealth(maxHealth());
    sendHealthAttribute();
}

// Restore active effects after login and synchronize their client-side state.
void Player::sendActiveEffects() {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    for (const auto& e : effects())
        sendPacket(makeEffectPacket(runtimeId(), *e,
                                    network::protocol::MobEffectPacket::EVENT_ADD));
    // Viewers need the tint metadata too, or the restored effects run
    // particle-less until the next add/modify/remove.
    if (!effects().empty())
        broadcastPotionColor();
    if (hasEffect(entity::EFF_INVISIBILITY))
        invisible_ = true;
    if (invisible_)
        broadcastPoseFlags();
    if (hasEffect(entity::EFF_SPEED) || hasEffect(entity::EFF_SLOWNESS))
        sendMovementSpeedAttribute();
}

// Process hunger, environmental damage, and regeneration once per spawned-player tick.
void Player::tickHungerAndDamage(uint64_t current_tick) {
    if (!spawned_.load(std::memory_order_relaxed))
        return;
    if (isDead())
        return;
    auto* lvl = srv_ ? srv_->getDefaultWorld() : nullptr;
    if (!lvl)
        return;

    bool creative = isCreative();
    int difficulty = srv_->difficulty();

    // Tick potion effects and stop if they kill the player.
    tickEffects();
    if (isDead())
        return;

    // Vanilla XpTakeDelay: after an orb pickup the next orb waits 2 ticks
    // (ExperienceOrb::playerTouch gate + setXpTakeDelay(2)).
    if (xp_take_delay_ > 0)
        --xp_take_delay_;

    uint64_t now_ms = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
    int bx = (int)std::floor(pos_.x);
    int by = (int)std::floor(pos_.y);
    int bz = (int)std::floor(pos_.z);
    uint8_t at = lvl->getBlockId(bx, by, bz);
    uint8_t body = lvl->getBlockId(bx, by + 1, bz); // Block at head height.
    uint8_t feet = lvl->getBlockId(bx, by - 1, bz); // Block beneath the player.

    // ---------- 1. Drowning ----------
    // Drain air only when the player's head is submerged, matching the reference server's eye-height check.
    int eye_y = (int)std::floor(pos_.y + kEyeHeight); // Player eye height.
    uint8_t eye = lvl->getBlockId(bx, eye_y, bz);
    bool in_water = (eye == block::WATER || eye == block::FLOWING_WATER);
    // Water touching ANY occupied cell (feet, torso or eyes) is the burn and
    // fall rule: vanilla kills the fire the moment the body meets water, so
    // wading into shallow water with dry eyes must extinguish exactly like
    // diving under. The eye-level `in_water` above stays the drowning-only
    // rule. Both extra cells were already fetched for the fire checks below,
    // so the broader rule costs zero additional block lookups.
    bool touching_water = in_water || at == block::WATER ||
                          at == block::FLOWING_WATER || body == block::WATER ||
                          body == block::FLOWING_WATER;
    // The 1.1.x client draws the oxygen bar only while the local body's
    // BREATHING flag bit sits at 0, so the state flips exactly here: a
    // dry head (or water breathing) breathes, a submerged head does not.
    // broadcastPoseFlags() dedupes the word, so the flip is what releases
    // one metadata packet per transition, not one per tick.
    const bool breathing = !in_water || hasEffect(entity::EFF_WATER_BREATHING);
    if (breathing != breathing_) {
        breathing_ = breathing;
        broadcastPoseFlags();
    }
    if (in_water) {
        // Water breathing prevents air loss.
        if (hasEffect(entity::EFF_WATER_BREATHING)) {
            if (air_ticks_ != 300) {
                air_ticks_ = 300;
                sendAir();
            }
        } else if (air_ticks_ > 0) {
            --air_ticks_;
            sendAir(); // Remote viewers track the shrinking bubble state.
        } else if (!creative && difficulty > 0 && now_ms - last_drown_dmg_ms_ >= 1000) {
            last_drown_dmg_ms_ = now_ms;
            damage(2.0f, event::entity::DamageCause::DROWNING); // One heart per second.
        }
    } else if (air_ticks_ != 300) {
        air_ticks_ = 300; // Restore 15 seconds of air.
        sendAir();
    }
    // Stop processing if drowning killed the player.
    if (isDead())
        return;
    // Water kills the burn the moment it touches any occupied cell — the
    // stuck on-fire overlay (flames + smoke the client keeps rendering) and
    // the fire-tick damage both end on this first wet tick, not when the
    // 8-second timer runs out. The timer guard keeps the common dry path
    // call-free; the overlay drop itself is a single deduped flags byte.
    if (touching_water && fire_ticks_ > 0)
        extinguishFire();
    // Any depth of water cancels the pending fall, shallow wading included.
    if (touching_water)
        fall_distance_ = 0.0f;
    // Extinguish the player when the burn timer expires.
    if (fire_ticks_ > 0 && --fire_ticks_ == 0)
        extinguishFire();

    // ---------- 2. Fall damage ----------
    // The reference Entity::fall: damage = floor(distance - 3 - jump boost
    // reduction) with no difficulty gate, water already cleared the pending
    // distance above, and a slime block directly beneath the feet absorbs
    // all of it. The distance clears on every landing, damaging or not.
    if (on_ground_fall_check_ && fall_distance_ > 0.0f) {
        if (!creative && !in_water) {
            float dmg = std::floor(fall_distance_ - 3.0f -
                                   (hasEffect(entity::EFF_JUMP)
                                        ? (float)(getEffect(entity::EFF_JUMP)->amplifier() + 1)
                                        : 0.0f));
            if (feet == block::SLIME_BLOCK)
                dmg = 0.0f;
            if (dmg > 0.0f)
                damage(dmg, event::entity::DamageCause::FALL);
        }
        fall_distance_ = 0.0f;
    }
    // Stop processing if fall damage killed the player.
    if (isDead())
        return;

    // ---------- 3. Sprint dust ----------
    // Vanilla kicks up ground particles behind a sprinting player, but the
    // 0.15.10 client draws none of them on its own — the server has to
    // send them. Every other tick while the player sprints on solid
    // ground and actually moves, a silent terrain particle with the
    // ground block's texture rises at the feet (the generic particle
    // event, not the break event, so each step stays quiet). The
    // real-movement gate keeps sprinting against a wall from emitting
    // anything, and the cooldown bounds the cost to one small packet per
    // two ticks per sprinting player.
    if (sprint_dust_cd_ > 0)
        --sprint_dust_cd_;
    if (sprinting_ && on_ground_fall_check_ && moved_this_tick_ &&
        tick_move_dist_ > 0.05f && !in_water && sprint_dust_cd_ == 0) {
        // Resolve the ground cell the dust copies its texture from: the
        // feet cell itself when the client's fractional y sinks a hair
        // into the block it stands on (float rounding), else the cell
        // directly below — the vanilla "block under the feet" rule.
        // Water cells never texture the dust.
        int gy = by;
        uint8_t ground_id = lvl->getBlockId(bx, gy, bz);
        if (ground_id == 0 || ground_id == block::WATER ||
            ground_id == block::FLOWING_WATER) {
            if (gy > 0)
                ground_id = lvl->getBlockId(bx, gy - 1, bz);
        }
        if (ground_id != 0 && ground_id != block::WATER &&
            ground_id != block::FLOWING_WATER) {
            sprint_dust_cd_ = 2;
            lvl->addParticle(world::particle::GenericParticle(
                world::particle::PARTICLE_TERRAIN,
                world::Position(pos_.x, pos_.y + 0.05, pos_.z),
                world::particle::packBlockData(
                    (uint8_t)(ground_id & 0xFF),
                    (uint8_t)(lvl->getBlockData(bx, gy, bz) & 0x0F))));
        }
    }

    // ---------- 4. Fire, lava, and cactus contact ----------
    // Fire and lava contact follows the vanilla AABB rule: every cell the
    // hitbox overlaps burns. `at` and `body` cover the standing column, and
    // `eye` covers the top sliver — the cell that only exists when the feet
    // rest on a fractional y (a wading player at y=3.99 spans cells 3..5,
    // and a flame at head height above the water sits in the eye cell).
    if (at == block::LAVA || at == block::FLOWING_LAVA ||
        eye == block::LAVA || eye == block::FLOWING_LAVA) {
        if (now_ms - last_lava_dmg_ms_ >= 500) {
            last_lava_dmg_ms_ = now_ms;
            if (!creative)
                damage(4.0f, event::entity::DamageCause::LAVA); // Two hearts.
        }
        was_in_lava_ = true;
        if (!creative && !touching_water) {
            // Water already owned this tick's occupied cells and cleared the
            // burn; re-lighting here would flip the on-fire flag on and off
            // every tick (flowing water over a lava pool) instead of one
            // clean extinguish.
            was_on_fire_ = true;
            setOnFire(8); // Apply eight seconds of burning.
        }
    } else {
        was_in_lava_ = false;
        if (was_on_fire_ && !creative) {
            // Apply periodic damage while burning.
            if (now_ms - last_fire_tick_dmg_ms_ >= 500) {
                last_fire_tick_dmg_ms_ = now_ms;
                damage(1.0f, event::entity::DamageCause::FIRE_TICK);
            }
        }
    }
    if (at == block::FIRE || body == block::FIRE || eye == block::FIRE) {
        if (now_ms - last_fire_dmg_ms_ >= 500) {
            last_fire_dmg_ms_ = now_ms;
            if (!creative)
                damage(1.0f, event::entity::DamageCause::FIRE);
        }
        if (!creative && !touching_water) {
            // A fire block never shares a cell with the water the player
            // touches, so this only guards the seam of wading beneath a
            // fire block: the burn stays off while water holds the cells
            // (the contact damage above still applies, like vanilla).
            was_on_fire_ = true;
            setOnFire(8); // Apply eight seconds of burning.
        }
    }
    if (at == block::CACTUS) {
        if (now_ms - last_cactus_dmg_ms_ >= 500) {
            last_cactus_dmg_ms_ = now_ms;
            if (!creative)
                damage(1.0f, event::entity::DamageCause::CACTUS); // Half a heart.
        }
    }
    // Stop processing if environmental damage killed the player.
    if (isDead())
        return;

    // ---------- 5. Hunger ----------
    if (!creative) {
        // Movement exhaustion: sprinting costs 0.1 per meter; swimming costs 0.01.
        if (moved_this_tick_ && tick_move_dist_ > 0.0f) {
            if (sprinting_)
                addExhaustion(0.1f * tick_move_dist_,
                              event::player::PlayerExhaustEvent::CAUSE_WALKING |
                                  event::player::PlayerExhaustEvent::CAUSE_FLAG_SPRINT);
            else if (in_water)
                addExhaustion(0.01f * tick_move_dist_,
                              event::player::PlayerExhaustEvent::CAUSE_SWIMMING);
        }
        // Regenerate one health point every four seconds when food is at least 18.
        if (foodLevel() >= 18 && health() < maxHealth() && now_ms - last_regen_ms_ >= 4000) {
            last_regen_ms_ = now_ms;
            heal(1.0f, "regen");
            addExhaustion(3.0f, event::player::PlayerExhaustEvent::CAUSE_HEALTH_REGEN);
            sendAllAttributes();
            food_attrs_dirty_ = false;
        }
        // Starvation deals damage every four seconds, subject to difficulty limits.
        if (difficulty >= 1 && foodLevel() <= 0 && ++starve_ticks_ >= 80) {
            starve_ticks_ = 0;
            float floor_hp = (difficulty >= 3) ? 0.0f : (difficulty == 2) ? 1.0f : 10.0f;
            if (health() > floor_hp) {
                damage(1.0f, event::entity::DamageCause::STARVATION);
            }
        }
        // Sprinting requires more than six food points.
        if (foodLevel() <= 6 && sprinting_) {
            sprinting_ = false;
            broadcastPoseFlags();
        }
    } else {
        // Creative mode keeps food full and disables hunger drain and starvation.
        if (foodLevel() != 20) {
            setFoodLevel(20, event::player::HungerChangeReason::CREATIVE_SYNC);
            sendFoodLevel();
            food_attrs_dirty_ = false;
        }
        food_saturation_ = 5.0f;
        food_exhaustion_ = 0.0f;
        starve_ticks_ = 0;
    }
    // Synchronize hunger attributes once per tick when they change.
    if (food_attrs_dirty_) {
        food_attrs_dirty_ = false;
        sendFoodLevel();
    }

    (void)current_tick;
    (void)difficulty;
    (void)feet;
    (void)last_pos_y_;
    (void)last_pos_set_;
    (void)was_in_lava_;
}
// --- Vanilla XP model (MCPE 0.15.10 binary) ---
// Player::addExperience @ 0x00c15e78: the progress attribute absorbs
// amount/cost(level); whenever it reaches 1.0 the level increments and the
// remainder is rescaled by the NEW level cost. The level cost curve is the
// era one (2L+7 / 5L-38 / 9L-158), recovered from the smmla bucket select
// (magic 0x88888889 → level/15 buckets) inside the function itself.
int Player::xpLevelCost(int level) {
    if (level < 16)
        return 2 * level + 7;
    if (level < 31)
        return 5 * level - 38;
    return 9 * level - 158;
}

// Points currently held inside the level = progress × cost (the inverse of
// the pickup split, used for XpTotal bookkeeping).
int Player::experiencePoints() const {
    float cost = (float)xpLevelCost(xp_level_);
    int points = (int)(xp_progress_ * cost);
    return points < 0 ? 0 : points;
}

void Player::addExperience(int amount) {
    if (amount <= 0)
        return;
    if (isDead())
        return;
    // Overflow guard: the totals ride a float progress + int counters; huge
    // grants clamp rather than corrupt the bar (vanilla has no path that
    // produces them, but orbs from plugins could).
    constexpr int kMaxAmount = 1000000;
    if (amount > kMaxAmount)
        amount = kMaxAmount;

    float cost = (float)xpLevelCost(xp_level_);
    xp_progress_ += (float)amount / cost;
    xp_total_ += amount;
    int guard = 0;
    while (xp_progress_ >= 1.0f && guard++ < 256) {
        int oldCost = xpLevelCost(xp_level_);
        float leftover = oldCost * (xp_progress_ - 1.0f);
        xp_level_ += 1;
        int newCost = xpLevelCost(xp_level_);
        xp_progress_ = leftover / (float)newCost;
        if (xp_progress_ < 0.0f)
            xp_progress_ = 0.0f;
    }
    // The attributes are pushed straight to the owning client (the binary
    // updates the experience and level attributes at the tail of
    // addExperience; the client renders the bar and the level number).
    sendExperienceLevel(xp_level_);
    sendExperience((int)(xp_progress_ * 100.0f + 0.5f));
}

void Player::addLevels(int levels) {
    if (levels <= 0)
        return;
    // Binary addLevels @ 0x00c1604d: bump the level, carry the remaining
    // progress (the bar keeps its fill), refresh the total.
    int guard = 0;
    while (levels-- > 0 && guard++ < 256) {
        int cost = xpLevelCost(xp_level_);
        xp_total_ += cost;
        xp_level_ += 1;
    }
    sendExperienceLevel(xp_level_);
    sendExperience((int)(xp_progress_ * 100.0f + 0.5f));
}

// Sync the XP bar attributes (minecraft:player.experience 0..1 and
// minecraft:player.level). Like health and hunger these ride
// UpdateAttributesPacket with the real runtime id and only target the
// owning client.
void Player::sendExperience(int exp) {
    if (exp < 0)
        exp = 0;
    if (exp > 100)
        exp = 100;
    xp_progress_ = exp / 100.0f;
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry e;
    e.name = "minecraft:player.experience";
    e.min = 0.0f;
    e.max = 1.0f;
    e.value = xp_progress_;
    e.defaultValue = 0.0f;
    pk->entries.push_back(e);
    sendPacket(pk);
}

void Player::sendExperienceLevel(int level) {
    if (level < 0)
        level = 0;
    xp_level_ = level;
    if (!connected_.load(std::memory_order_relaxed))
        return;
    auto pk = std::make_shared<network::protocol::UpdateAttributesPacket>();
    pk->eid = runtimeId();
    network::protocol::UpdateAttributesPacket::Entry e;
    e.name = "minecraft:player.level";
    e.min = 0.0f;
    e.max = 2147483647.0f;
    e.value = (float)level;
    e.defaultValue = 0.0f;
    pk->entries.push_back(e);
    sendPacket(pk);
}

void Player::setExperience(int exp, int level) {
    sendExperience(exp);
    sendExperienceLevel(level);
}
void Player::setHealth(int h) {
    // Clamp health, synchronize client hearts, and route lethal changes through normal death handling.
    if (h < 0)
        h = 0;
    if (h > (int)maxHealth())
        h = (int)maxHealth();
    if (h <= 0) {
        if (!isDead()) {
            // Apply remaining health as damage to trigger the death transition once.
            applyDamage(health_ > 0.0f ? health_ : 0.0f);
        }
        return;
    }
    if (isDead())
        return; // Dead players can only return through respawn().
    entity::Living::setHealth((float)h);
    if (spawned_.load(std::memory_order_relaxed))
        sendHealthAttribute();
}

void Player::setMovementSpeed(float speed) {
    // Update the base speed used by speed and slowness effects.
    if (speed <= 0.0f)
        return;
    movement_speed_base_ = speed;
    sendMovementSpeedAttribute();
}

// Synchronize health after healing outside the hunger tick loop.
void Player::heal(float amount, const char* regainCause) {
    entity::Living::heal(amount, regainCause);
    if (spawned_.load(std::memory_order_relaxed) && !isDead())
        sendHealthAttribute();
}
void Player::setAttribute(int attrId, float value) {
    (void)attrId;
    (void)value;
}
} // namespace cursestone