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
// RedstoneManager.h — redstone signal propagation engine.
//
// Design: wire propagation is capped at 15 power steps (a hard
// mathematical bound, not a heuristic); every update is a synchronous,
// bounded computation finishing within the tick that requested it;
// notifyNeighbors() is the only entry point external code calls.
//
// State changes are broadcast with UpdateBlockPacket (+ sound /
// particle when applicable) the same way Player.cpp does for
// break/place, so propagation is visible live instead of only after
// reconnecting.
#pragma once
#include "cursestone/CsExport.h"
#include <cstdint>

namespace cursestone::world {
class CS_API World;
}
namespace cursestone {
class CS_API Server;
class CS_API Player;
}

namespace cursestone::redstone {

// Called after breaking or placing ANY block at (x,y,z). Checks the
// 6 immediate neighbors and, if any of them is a redstone component
// (wire, torch, lever, button, pressure plate, redstone block), fires
// the matching update and broadcasts every visible change to players
// viewing that chunk.
//
// This is the main entry point for the rest of the project; everything
// else in this module is internal.
void notifyNeighbors(cursestone::world::World* world, cursestone::Server* server, int32_t x,
                     int32_t y, int32_t z);

// Recomputes the power (0-15) the redstone wire at (x,y,z) should hold
// given its current surroundings, and updates its `data` in the
// world if changed, cascading to neighbor wires
// when the power change affects them (max 15 steps).
// Broadcasts every changed wire to nearby players.
void updateWireAt(cursestone::world::World* world, cursestone::Server* server, int32_t x, int32_t y,
                  int32_t z);

// Recomputes whether a redstone lamp at (x,y,z) should be lit
// (LIT_REDSTONE_LAMP) or dark (REDSTONE_LAMP) and broadcasts the change.
// A lamp only consumes signal, so unlike the wire there is
// no cascade risk when calling this.
void updateLampAt(cursestone::world::World* world, cursestone::Server* server, int32_t x, int32_t y,
                  int32_t z);

/// @brief Primes the TNT block at (x,y,z) when it currently receives
///        redstone power (the reference block/TNT power update). No-op
///        for any other block or an unpowered cell.
void updateTntAt(cursestone::world::World* world, cursestone::Server* server, int32_t x,
                 int32_t y, int32_t z);

// Returns the signal strength (0-15) the block at (x,y,z) emits
// outward — considers lit torches, redstone blocks,
// already-computed wire, and activated levers/buttons. Returns 0 if the
// block is not a source or is off. Read-only, so no Server* needed.
int getEmittedPower(cursestone::world::World* world, int32_t x, int32_t y, int32_t z);

// True when the block at (x,y,z) currently receives redstone power
// (> 0) from any neighbor or from itself (wires). Doors, pistons and
// lamps query this
// to decide whether they should activate.
bool isPowered(cursestone::world::World* world, int32_t x, int32_t y, int32_t z);

// Attempts to interact with a redstone component the player can
// actuate (lever, button, wooden door — iron doors never react to
// clicks, only to redstone, like vanilla) at (x,y,z). If the block is
// one of those types,
// toggles its state, updates the world, broadcasts the change
// and returns true. Levers and buttons additionally notify neighbors
// (they can power a circuit); the door does NOT do so on a
// manual click — see the .cpp note for why. Non-interactive blocks do
// nothing and return false, so the caller (Player) knows to continue
// with its own item placement logic.
//
// `player` identifies who toggled the component (for DoorToggleEvent;
// nullable). Doors also emit the vanilla open/close sound
// (LevelEventPacket evid=1003)
// and fire DoorToggleEvent, which is cancelable.
bool tryInteract(cursestone::world::World* world, cursestone::Server* server, int32_t x, int32_t y,
                 int32_t z, cursestone::Player* player = nullptr);

// Recomputes whether a redstone torch at (x,y,z) should be
// lit (id REDSTONE_TORCH_ON) or unlit (id REDSTONE_TORCH_OFF).
// Vanilla behavior (the torch is a logical INVERTER, not a source like
// a lamp): it turns off when the block supporting it (the neighbor it
// points at, usually below) receives signal, and lights up when that
// support has none — the NOT gate of real circuits. Only standing
// torches oriented downward (placed on top of a block) — the
// case notifyNeighbors covers; wall torches remain
// documented future work (see the .cpp comment).
void updateRedstoneTorchAt(cursestone::world::World* world, cursestone::Server* server, int32_t x,
                           int32_t y, int32_t z);

// Recomputes whether a door (wood or iron) should be open or
// closed based on whether its LOWER half receives redstone signal. Doors span two
// vertical blocks; only the lower half stores the hinge+open bit (0x04)
// and only it is queried — like vanilla. Given the upper half, the
// function resolves the lower one (y-1) automatically
// so notifyNeighbors can call it with either of the two halves
// without needing to know which was passed. Syncs bit 0x04 across both
// halves
// and broadcasts the change for the halves that changed.
void updateDoorAt(cursestone::world::World* world, cursestone::Server* server, int32_t x, int32_t y,
                  int32_t z);

// Recomputes whether a piston (regular or sticky) at (x,y,z) should be
// extended. Extending: if the block in front (facing from bits 0-2 of
// `data`) is air or replaceable, places a PISTON_HEAD there and pushes
// that content out
// (replaces it with air, generating no drop — like vanilla, which does
// not drop the pushed block but relocates it). Pushing is limited to ONE block
// and only when it is not adjacent to another solid: long push chains
// and the vanilla 12-block limit are documented future work
// (see the .cpp comment) — this covers the typical circuit
// (pushing a single block) without risking
// unbounded chains. Retracting removes the PISTON_HEAD; a sticky piston
// pulling the block back is also documented future work.
void updatePistonAt(cursestone::world::World* world, cursestone::Server* server, int32_t x,
                    int32_t y, int32_t z);

} // namespace cursestone::redstone
