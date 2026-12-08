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

#include "Living.h"
#include "event/EventManager.h"
#include "event/entity/EntityEffectEvent.h"
#include "event/entity/EntityEffectRemoveEvent.h"
#include "event/entity/EntityRegainHealthEvent.h"
#include "event/entity/EntityDamageByEntityEvent.h"
#include "Player.h"
#include "Server.h"
#include "event/EventManager.h"
#include "event/entity/EntityDamageEvent.h"
#include "network/protocol/EntityEventPacket.h"
#include "network/protocol/SetEntityMotionPacket.h"
#include <cmath>

namespace cursestone::entity {

bool Living::applyDamage(float amount) {
    bool was_alive = health_ > 0.0f;
    // Vanilla absorption (generic.absorption) eats the damage before it can
    // touch health. A hit fully absorbed leaves the victim unharmed — no
    // health drop and therefore no hurt flash.
    if (absorption_ > 0.0f && amount > 0.0f) {
        float absorbed = absorption_ < amount ? absorption_ : amount;
        absorption_ -= absorbed;
        amount -= absorbed;
        onAbsorptionChanged();
    }
    if (amount <= 0.0f)
        return false;
    health_ -= amount;
    if (health_ < 0)
        health_ = 0;
    bool just_died = was_alive && health_ <= 0.0f;
    if (just_died)
        onDeath();
    else
        onHealthChanged(); // Immediately synchronize health + hurt flash.
    return just_died;
}

void Living::setAbsorption(float v) {
    float clamped = v < 0.0f ? 0.0f : v;
    if (clamped == absorption_)
        return;
    absorption_ = clamped;
    onAbsorptionChanged();
}

// Default health-changed reaction: push the hurt feedback to every client
// in the world. EntityEvent 2 resolves the body in each viewer's entity
// registry and runs Mob::handleEntityEvent(2), which stamps the hurt
// timers, tints the model red for a few frames AND plays the body's hurt
// sound — the only server-driven channel a 0.15.10 client has for another
// body's hurt feedback (the protocol has no hurt-sound level event).
// Lethal hits skip this and go through onDeath() instead — the death
// animation carries its own tint.
void Living::onHealthChanged() {
    broadcastHurtFlash();
}

void Living::broadcastHurtFlash(World* world_override) {
    const auto& players = Server::getInstance().playersSnapshotRef();
    World* lvl = world_override ? world_override : world_.get();
    // Audience pre-pass: the packet object is only allocated when at least
    // one spawned player of this world would receive it, so zero-viewer
    // damage (single-player mob noise, empty worlds) never touches the heap.
    bool audience = false;
    for (const auto& p : players) {
        if (p && p->spawned() && !p->isPendingRemoval() && p->getWorld() == lvl) {
            audience = true;
            break;
        }
    }
    if (!audience)
        return;
    // The event packet is immutable past this point, so one shared instance
    // serves the whole broadcast without per-viewer copies. Each viewer's
    // unordered stream flushes right after its copy goes out: the hurt
    // flash is perceived-latency-critical feedback, and waiting for the
    // end-of-tick batch flush puts the red flash a full phase behind the
    // strike on heavy ticks.
    auto ev = std::make_shared<network::protocol::EntityEventPacket>();
    ev->eid = runtimeId();
    ev->event = network::protocol::EntityEventPacket::HURT_ANIMATION;
    for (auto& p : players) {
        if (p && p->spawned() && !p->isPendingRemoval() && p->getWorld() == lvl) {
            p->sendPacket(ev);
            p->flushUnorderedNow();
        }
    }
}

// The reference Living::attackTime window: 10 ticks (0.5 s at 20 TPS).
static constexpr uint64_t kAttackTimeTicks = 10;

DamageApply Living::attack(float amount, event::entity::EntityDamageEvent& source) {
    if (isDead())
        return DamageApply::CANCELLED;
    // The reference Entity::attack cancels fire-family causes for victims
    // with Fire Resistance before the event fires.
    if (hasEffect(EFF_FIRE_RESISTANCE) &&
        (source.cause == event::entity::DamageCause::FIRE ||
         source.cause == event::entity::DamageCause::FIRE_TICK ||
         source.cause == event::entity::DamageCause::LAVA)) {
        source.setCancelled();
    }
    // The reference Living::attack damage immunity: inside the 10-tick
    // window a hit lands only when its damage exceeds the last accepted
    // event's, so a stronger hit still breaks through.
    const uint64_t now = Server::getInstance().getCurrentTick();
    if (now < attack_time_until_tick_ && last_damage_amount_ >= amount)
        source.setCancelled();

    event::EventManager::get().call(source);
    if (source.isCancelled())
        return DamageApply::CANCELLED;

    // The reference rounds the finalized damage before it touches health.
    const float final = std::round(source.getFinalDamage());
    const bool died = applyDamage(final);

    // Re-arm the immunity window with the post-listener base damage.
    attack_time_until_tick_ = now + kAttackTimeTicks;
    last_damage_amount_ = source.getDamage(event::entity::MODIFIER_BASE);

    // The reference Living::attack shoves the victim away from the damager
    // with the event's knockback. Projectile hits are excluded: their
    // shove comes from the projectile's own position at the call site.
    if (source.cause != event::entity::DamageCause::PROJECTILE) {
        if (auto* by = dynamic_cast<event::entity::EntityDamageByEntityEvent*>(&source)) {
            if (by->damager)
                applyKnockbackFrom(by->damager->position().x, by->damager->position().z,
                                   by->getKnockBack());
        }
    }
    return died ? DamageApply::KILLED : DamageApply::HURT;
}

// The reference knockback: halve the current motion, add the horizontal
// shove scaled by the base plus the vertical pop, and clamp the vertical
// at the base. Generic living bodies stream the new motion to the
// same-world viewers themselves; players override this with their
// client-actuated velocity estimate.
void Living::applyKnockbackFrom(double source_x, double source_z, double base) {
    const double dx = position().x - source_x;
    const double dz = position().z - source_z;
    double f = std::sqrt(dx * dx + dz * dz);
    if (f <= 1e-6)
        return;
    f = 1.0 / f;
    double mx = motion().x * 0.5 + dx * f * base;
    double my = motion().y * 0.5 + base;
    double mz = motion().z * 0.5 + dz * f * base;
    if (my > base)
        my = base;
    setMotion(math::Vector3{mx, my, mz});

    auto packet = std::make_shared<network::protocol::SetEntityMotionPacket>();
    packet->entities.push_back({runtimeId(), (float)mx, (float)my, (float)mz});
    const auto& players = Server::getInstance().playersSnapshotRef();
    for (const auto& p : players) {
        if (p && p->spawned() && !p->isPendingRemoval() && p->getWorld() == world_.get())
            p->sendPacket(packet);
    }
}

DamageApply Living::damage(float amount) {
    event::entity::EntityDamageEvent ev(this, amount, event::entity::DamageCause::CUSTOM);
    ev.applyReferenceModifiers();
    return attack(ev.getFinalDamage(), ev);
}

DamageApply Living::damage(float amount, event::entity::DamageCause cause) {
    event::entity::EntityDamageEvent ev(this, amount, cause);
    ev.applyReferenceModifiers();
    return attack(ev.getFinalDamage(), ev);
}

DamageApply Living::damageByEntity(float amount, Entity* damager,
                                   event::entity::DamageCause cause) {
    event::entity::EntityDamageByEntityEvent ev(this, amount, damager, cause);
    ev.applyReferenceModifiers();
    ev.addAttackerModifiers();
    return attack(ev.getFinalDamage(), ev);
}

void Living::heal(float amount, const char* regainCause) {
    // Prevent dead entities from regenerating before respawning.
    // Natural regeneration could otherwise restore health in the lethal-hit tick.
    // This prevented respawn because isDead() would already return false.
    // the era reference and the reference server process regeneration only while the entity is alive.
    if (isDead())
        return;
    // Cancellable health regain (F4): "regen" (food pass), "food",
    // "potion" or "custom" — cancelling keeps the previous health.
    event::entity::EntityRegainHealthEvent ev(this, amount,
                                              regainCause ? regainCause : "custom");
    event::EventManager::get().call(ev);
    if (ev.isCancelled())
        return;
    health_ += amount;
    if (health_ > max_health_)
        health_ = max_health_;
}

void Living::tick(uint64_t t) {
    Entity::tick(t);
    tickEffects();
}

// Manage potion effects using one slot per effect ID, with the vanilla
// 0.15.10 replacement rule measured in MobEffectInstance::update
// (libminecraftpe.so 0x00BA5BF0): a higher amplifier takes BOTH the
// amplifier and the duration of the incoming effect, an equal amplifier
// only takes a strictly longer duration, and a weaker amplifier keeps the
// running effect untouched. Instant effects apply when they land.
bool Living::addEffect(std::shared_ptr<Effect> e) {
    if (!e || e->isExpired())
        return false;
    // Cancellable effect application (F4): cancelling drops the effect
    // before it is stored and before any client sync runs.
    {
        event::entity::EntityEffectEvent ev(this, (int32_t)e->id(),
                                            (int32_t)e->duration(),
                                            (int32_t)e->amplifier());
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return false;
    }
    uint8_t id = (uint8_t)e->id();
    for (auto& existing : effects_) {
        if ((uint8_t)existing->id() != id)
            continue;
        if (e->amplifier() < existing->amplifier())
            return false; // Weaker amplifier: vanilla keeps the running effect.
        if (e->amplifier() == existing->amplifier() &&
            e->duration() <= existing->duration()) {
            // Vanilla still fires the modify sync (particles refresh) even
            // when nothing changes numerically.
            onEffectModified(*existing);
            return false;
        }
        existing = std::move(e);
        onEffectModified(*existing);
        if (Effect::isInstant(id))
            applyEffectBehavior(*existing);
        return true;
    }
    effects_.push_back(std::move(e));
    onEffectAdded(*effects_.back());
    if (Effect::isInstant(id))
        applyEffectBehavior(*effects_.back());
    return true;
}

void Living::removeEffect(uint8_t id) {
    removeEffectInternal(id, false);
}

void Living::removeEffectInternal(uint8_t id, bool expired) {
    for (auto it = effects_.begin(); it != effects_.end(); ++it) {
        if ((uint8_t)(*it)->id() == id) {
            std::shared_ptr<Effect> removed = *it;
            onEffectRemoved(*removed);
            effects_.erase(it);
            event::EventManager::get().fire<event::entity::EntityEffectRemoveEvent>(
                this, (int32_t)removed->id(), (int32_t)removed->amplifier(), expired);
            return;
        }
    }
}

void Living::removeAllEffects() {
    // Snapshot effects because removal hooks may modify derived state.
    std::vector<std::shared_ptr<Effect>> snapshot = effects_;
    effects_.clear();
    for (auto& e : snapshot) {
        onEffectRemoved(*e);
        event::EventManager::get().fire<event::entity::EntityEffectRemoveEvent>(
            this, (int32_t)e->id(), (int32_t)e->amplifier(), false);
    }
}

bool Living::hasEffect(uint8_t id) const {
    for (const auto& e : effects_)
        if ((uint8_t)e->id() == id)
            return true;
    return false;
}

const Effect* Living::getEffect(uint8_t id) const {
    for (const auto& e : effects_)
        if ((uint8_t)e->id() == id)
            return e.get();
    return nullptr;
}

// Apply an effect's gameplay behavior. Potion damage uses the MAGIC cause.
void Living::applyEffectBehavior(const Effect& e) {
    int level = e.amplifier() + 1;
    switch (e.id()) {
        case EFF_POISON:
            // Poison cannot reduce health below half a heart.
            if (health() > 1.0f)
                damage(1.0f, event::entity::DamageCause::MAGIC);
            break;
        case EFF_WITHER:
            damage(1.0f, event::entity::DamageCause::MAGIC);
            break;
        case EFF_REGENERATION:
            if (health() < maxHealth())
                heal(1.0f, "potion");
            break;
        case EFF_INSTANT_HEALTH:
            heal(4.0f * level, "potion");
            break;
        case EFF_INSTANT_DAMAGE:
            damage(6.0f * level, event::entity::DamageCause::MAGIC);
            break;
        case EFF_HUNGER:
            onHungerEffectTick(e.amplifier());
            break;
        case EFF_SATURATION:
            onSaturationEffectTick(e.amplifier());
            break;
        default:
            break;
    }
}

void Living::tickEffects() {
    if (effects_.empty())
        return;

    // Snapshot effect OWNERSHIP (shared_ptr, not raw pointers): a callback
    // fired by applyEffectBehavior may remove effects, destroying them while
    // this loop is still iterating.
    std::vector<std::shared_ptr<Effect>> snapshot(effects_.begin(), effects_.end());

    std::vector<uint8_t> expired;
    for (auto& e : snapshot) {
        e->tick();
        if (e->isExpired()) {
            expired.push_back((uint8_t)e->id());
        } else if (e->canTick()) {
            applyEffectBehavior(*e);
        }
    }

    for (uint8_t id : expired)
        removeEffectInternal(id, true);
}

} // namespace cursestone