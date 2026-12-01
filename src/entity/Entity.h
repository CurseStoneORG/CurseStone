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
// Entity — base class for any world entity (player, item-drop, mob,
// projectile). Holds the unique runtime id, position, motion, AABB
// and the level reference. Mirrors entity/Entity.
#pragma once
#include "cursestone/CsExport.h"
#include "CurseStone.h" // brings in the `using World = world::World;` alias
#include <cstdint>
#include <memory>
#include <string>
#include "math/Vector3.h"
#include "math/AxisAlignedBB.h"
#include "world/Position.h"
namespace cursestone {
namespace entity {
class CS_API Entity {
  public:
    Entity(int64_t runtime_id, std::shared_ptr<World> lvl);
    virtual ~Entity() = default;
    int64_t runtimeId() const {
        return runtime_id_;
    }
    int32_t networkId() const {
        return network_id_;
    }
    void setNetworkId(int32_t id) {
        network_id_ = id;
    }
    const cursestone::math::Vector3& position() const {
        return pos_;
    }
    const cursestone::math::Vector3& motion() const {
        return motion_;
    }
    void setPosition(cursestone::math::Vector3 p) {
        pos_ = p;
    }
    void setMotion(cursestone::math::Vector3 m) {
        motion_ = m;
    }
    float yaw() const {
        return yaw_;
    }
    float pitch() const {
        return pitch_;
    }
    void setRotation(float yaw, float pitch) {
        yaw_ = yaw;
        pitch_ = pitch;
    }
    bool onGround() const {
        return on_ground_;
    }
    void setOnGround(bool b) {
        on_ground_ = b;
    }
    // Bounding box for collision (defaults to 0.6×1.8×0.6).
    virtual cursestone::math::AxisAlignedBB getBoundingBox() const;
    // Ticks this entity. Default: gravity + friction + simple AABB
    // collision against blocks in the level.
    virtual void tick(uint64_t current_tick);

    // ---- Display (F10) ----
    // The wire nametag of this entity. Empty string = no tag rendered
    // (players route through their own Player::getNameTag override,
    // which falls back to the username).
    virtual const std::string& getNameTag() const {
        return name_tag_;
    }
    // Sets the entity-side tag. Broadcast is the caller's job: the world
    // owns the wire (World::setEntityNameTag updates viewers too).
    virtual void setNameTag(const std::string& tag) {
        name_tag_ = tag;
    }
    // NoAI bodies stand still: no gravity integration on the wire copy
    // and no client-side physics — the shape every plugin NPC uses.
    bool noAi() const {
        return no_ai_;
    }
    void setNoAi(bool b) {
        no_ai_ = b;
    }
    bool invisible() const {
        return invisible_;
    }
    void setInvisible(bool b) {
        invisible_ = b;
    }
    // Client-side body scale (1.0 = vanilla size).
    float scale() const {
        return scale_;
    }
    void setScale(float s) {
        scale_ = s > 0.0f ? s : 1.0f;
    }

    // ---- Movement (F10) ----
    // Moves the entity through its world's record path (fires the
    // cancellable EntityTeleportEvent and broadcasts the move to every
    // viewer). No-op for entities without a live world record (players
    // route through Player::teleport instead).
    bool teleport(double x, double y, double z);
    // Turns the entity to face the target point (yaw + pitch), keeping
    // the current position, and broadcasts the rotation.
    bool lookAt(const cursestone::math::Vector3& target);
    // Turns the entity to face another entity's position.
    bool lookAt(const Entity& other);
    // Re-stamps the runtime id. World-internal: spawnEntityObject stamps
    // the record's eid onto the object after allocating it, so the object
    // and its wire record share one identity (plugins never call this).
    void setRuntimeId(int64_t id) {
        runtime_id_ = id;
    }
    // Returns true if this entity should be removed at next sweep.
    bool isClosed() const {
        return closed_;
    }
    void close() {
        closed_ = true;
    }

    // ---- Damage / status effects (stubs) ----
    // These exist so BlockFire::onEntityCollide can compile against a
    // fully-formed Entity API. The damage / fire-on-entity systems are
    // not implemented yet in CurseStone — the bodies are intentional no-ops
    // and marked with TODO so they're easy to find later.
    // mirrors the reference server Entity::attack(EntityDamageEvent)
    virtual void attack(float /*damage*/) { /* TODO: damage event pipeline */
    }
    // mirrors the reference server Entity::setOnFire(int seconds)
    virtual void setOnFire(int /*seconds*/) { /* TODO: fire tick tracking */
    }

  protected:
    int64_t runtime_id_;
    int32_t network_id_ = 0;
    // Vector3 is the C POD (mcp_vector3_t) with no default member
    // initializers, so these two MUST be value-initialized explicitly:
    // an uninitialized motion_ is whatever the heap had (frequently
    // +Inf patterns), and the knockback path multiplies it straight
    // into SetEntityMotion — the outbound sanitizer then drops the
    // packet (NaN/Inf payloads crash real 0.15.10 clients), and the
    // hit lands with no push at all. Positions and motion default to
    // zero, matching the reference Entity::motion = {0,0,0}.
    cursestone::math::Vector3 pos_{};
    cursestone::math::Vector3 motion_{};
    float yaw_ = 0.0f, pitch_ = 0.0f;
    bool on_ground_ = false;
    bool closed_ = false;
    std::string name_tag_;          // F10 wire nametag (empty = none).
    bool no_ai_ = true;             // Plugin entities stand still by default.
    bool invisible_ = false;        // F10 metadata flag mirror.
    float scale_ = 1.0f;            // F10 client-side body scale.
    std::shared_ptr<World> world_;
};
} // namespace
} // namespace
