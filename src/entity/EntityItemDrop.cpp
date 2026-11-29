// SPDX-License-Identifier: LGPL-3.0-or-later
// EntityItemDrop.cpp — the out-of-line F10 surface (one vtable/typeinfo
// pair shipped by the SDK for external subclasses).
#include "EntityItemDrop.h"
#include "Projectile.h"
namespace cursestone::entity {
const char* EntityItemDrop::entityKind() const {
    return "item_drop";
}
void Projectile::onEntityHit(Entity&) {
    // Base projectiles carry no extra on-hit behavior; EntityArrow and
    // plugin subclasses override this.
}
} // namespace
