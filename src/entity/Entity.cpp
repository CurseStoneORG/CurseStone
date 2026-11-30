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
#include "Entity.h"
#include "world/World.h"
#include <cmath>
namespace cursestone::entity {
Entity::Entity(int64_t runtime_id, std::shared_ptr<World> lvl)
    : runtime_id_(runtime_id), world_(std::move(lvl)) {
}
cursestone::math::AxisAlignedBB Entity::getBoundingBox() const {
    return {pos_.x - 0.3, pos_.y, pos_.z - 0.3, pos_.x + 0.3, pos_.y + 1.8, pos_.z + 0.3};
}
void Entity::tick(uint64_t) {
    // NoAI bodies stand still — the documented contract (Entity.h): no
    // gravity integration, no drag, no drift. A plugin NPC body that
    // accumulated motion here would sink away from the wire position its
    // world record carries, so every position() read would slide under
    // the ground the longer the body lived.
    if (no_ai_)
        return;
    // Apply gravity + drag (matches the reference server's default Entity tick).
    motion_.y -= 0.08; // gravity
    motion_.y *= 0.98; // drag
    motion_.x *= 0.91;
    motion_.z *= 0.91;
    pos_.x += motion_.x;
    pos_.y += motion_.y;
    pos_.z += motion_.z;
}

// F10 movement: both routes funnel through the world's record path so
// the broadcast, the EntityTeleportEvent and the record stay in one
// place. Entities without a live world record (a plugin-built object
// before its spawn, or a detached test object) answer false.
bool Entity::teleport(double x, double y, double z) {
    World* w = world_.get();
    if (!w)
        return false;
    if (!w->moveMob(runtime_id_, x, y, z, yaw_, pitch_))
        return false;
    const cursestone::math::Vector3 p{x, y, z};
    pos_ = p;
    return true;
}

bool Entity::lookAt(const cursestone::math::Vector3& target) {
    const double dx = (double)target.x - pos_.x;
    const double dy = (double)target.y - (pos_.y + 1.62); // eye height
    const double dz = (double)target.z - pos_.z;
    const double horiz = std::sqrt(dx * dx + dz * dz);
    // Era convention (MobEntity yaw): yaw 0 faces +Z, growing
    // counter-clockwise; the atan2 pair mirrors PlayerCombat's aim math.
    yaw_ = (float)(std::atan2(-dx, dz) * 180.0 / 3.14159265358979323846);
    pitch_ = horiz > 1e-6
                 ? (float)(std::atan2(dy, horiz) * 180.0 / 3.14159265358979323846)
                 : 0.0f;
    // Re-broadcast the unchanged position with the new rotation so the
    // record path stays the single wire authority.
    return teleport(pos_.x, pos_.y, pos_.z);
}

bool Entity::lookAt(const Entity& other) {
    return lookAt(other.position());
}
} // namespace
