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
// SPDX-License-Identifier: LGPL-3.0-or-later
// Human.cpp — the F10 equipment convenience surface. Reads answer the
// empty stack while no inventory exists; the setters materialize one on
// first use and broadcast the change to the body's viewers through the
// world, so every NPC can carry and swap stacks live.
#include "Human.h"
#include "inventory/PlayerInventory.h"
#include "item/ItemStack.h"
// The equipment setters broadcast through the world; the header only
// forward-declares World, so the full definition lands here.
#include "world/World.h"

#include <cstdint>

namespace cursestone::entity {

// Skin sizes a 0.15.10 client parses: the classic 64x32 texture and the
// later 64x64 one, both raw RGBA (what the login-decoded blob of a real
// client holds). Everything else — above all an empty string — crashes
// the client when it reaches a PlayerListPacket ADD entry.
bool Human::isWireSafeSkinSize(size_t bytes) {
    return bytes == 64 * 32 * 4 || bytes == 64 * 64 * 4;
}

const std::string& Human::defaultSkinData() {
    // A deterministic 64x32 RGBA texture painted once per process: hair,
    // skin-toned face with eyes and mouth, teal shirt, indigo legs. The
    // classic skin-layout boxes (head band y0..15 x0..31, torso x16..47
    // y16..31, legs x0..15 y16..31, arm x40..55 y16..31) go opaque so no
    // angle shows a hole; everything the layout never samples stays
    // transparent. Paint order matters only where bands overlap (the arm
    // box cuts into the torso band).
    static const std::string kBlob = [] {
        constexpr int kW = 64, kH = 32;
        std::string b((size_t)kW * kH * 4, '\0');
        auto px = [&](int x, int y, uint8_t r, uint8_t g, uint8_t bl) {
            uint8_t* p = reinterpret_cast<uint8_t*>(b.data()) +
                         ((size_t)y * kW + x) * 4;
            p[0] = r;
            p[1] = g;
            p[2] = bl;
            p[3] = 255;
        };
        auto fill = [&](int x0, int y0, int x1, int y1, const uint8_t* c) {
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) px(x, y, c[0], c[1], c[2]);
        };
        const uint8_t hair[] = {51, 31, 14};    // dark brown
        const uint8_t skin[] = {198, 132, 90};  // classic tone
        const uint8_t shade[] = {178, 114, 76}; // under-hair / chin
        const uint8_t eyeWhite[] = {252, 252, 252};
        const uint8_t iris[] = {62, 116, 197};  // blue
        const uint8_t mouth[] = {130, 78, 56};
        const uint8_t shirt[] = {0, 124, 124};  // teal
        const uint8_t legs[] = {63, 71, 135};   // indigo
        // Head band: every face opaque; top face and the top two rows of
        // the side faces are hair.
        fill(0, 0, 31, 15, skin);
        fill(8, 0, 15, 7, hair);              // head top face
        fill(16, 0, 23, 7, shade);            // head bottom face (chin)
        fill(0, 8, 31, 9, hair);              // hair fringe on all sides
        // Face features (front box x8..15, y8..15).
        px(9, 12, eyeWhite[0], eyeWhite[1], eyeWhite[2]);
        px(10, 12, iris[0], iris[1], iris[2]);
        px(13, 12, iris[0], iris[1], iris[2]);
        px(14, 12, eyeWhite[0], eyeWhite[1], eyeWhite[2]);
        px(11, 13, shade[0], shade[1], shade[2]); // nose
        px(12, 13, shade[0], shade[1], shade[2]);
        px(11, 14, mouth[0], mouth[1], mouth[2]);
        px(12, 14, mouth[0], mouth[1], mouth[2]);
        // Torso, legs, arm (later paints win the x40..47 overlap).
        fill(16, 16, 47, 31, shirt);
        fill(0, 16, 15, 31, legs);
        fill(40, 16, 55, 31, skin);
        return b;
    }();
    return kBlob;
}

const std::string& Human::defaultSkinId() {
    static const std::string kId = "Standard_Custom";
    return kId;
}

std::string Human::wireName(const std::string& tag) {
    // One pass, no reallocations past the ceiling: control characters
    // (0x00-0x1F, 0x7F — newlines included) never ride the era
    // player-list entry; formatting codes are >= 0x80 bytes and survive.
    constexpr size_t kCeiling = 64;
    std::string out;
    out.reserve(tag.size() < kCeiling ? tag.size() : kCeiling);
    for (char c : tag) {
        const unsigned char u = (unsigned char)c;
        if (u < 0x20 || u == 0x7F)
            continue;
        if (out.size() >= kCeiling)
            break;
        out.push_back(c);
    }
    return out.empty() ? std::string("NPC") : out;
}

item::ItemStack Human::heldItem() const {
    auto* inv = const_cast<inventory::PlayerInventory*>(inv_.get());
    if (!inv)
        return item::ItemStack::EMPTY();
    return inv->getHeldItem();
}

// Bare plugin humans (NPCs) are built without an inventory; the equipment
// setters materialize one on first use so an NPC can carry a stack from
// the first call on. Every successful change re-sends the wire equipment
// to the body's current viewers through the world (no respawn needed);
// the world lookup no-ops for bodies without a live record (players route
// through their own inventory paths).
void Human::setHeldItem(const item::ItemStack& stack) {
    if (!inv_)
        inv_ = std::make_shared<inventory::PlayerInventory>();
    inv_->setItemInHand(stack);
    if (world_)
        world_->refreshEntityEquipment(runtime_id_);
}

item::ItemStack Human::armorAt(int slot) const {
    auto* inv = const_cast<inventory::PlayerInventory*>(inv_.get());
    if (!inv || slot < 0 || slot > 3)
        return item::ItemStack::EMPTY();
    return inv->getItem(inventory::PlayerInventory::ARMOR_OFFSET + slot);
}

void Human::setArmorAt(int slot, const item::ItemStack& stack) {
    if (slot < 0 || slot > 3)
        return;
    if (!inv_)
        inv_ = std::make_shared<inventory::PlayerInventory>();
    inv_->setItem(inventory::PlayerInventory::ARMOR_OFFSET + slot, stack);
    if (world_)
        world_->refreshEntityEquipment(runtime_id_);
}

} // namespace cursestone::entity
