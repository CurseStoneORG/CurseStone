/*
 _____                     _____ _
/  __ \                   /  ___| |
| |  | |                  |  ___| |
| |  | |_   _  __ _  __ _ | |___| |__   ___  _ __
| |  | | | | |/ _` |/ _` ||  __| '_ \ / _ \| '_ \
| |__| | |_| | (_| | (_| || |__| | | | (_) | | | |
 \____/ \__,_|\__, |\__,_|\____|_| |_|\___/|_| |_|
               __/ |
              |___/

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
// BlockTNT.cpp — TNT block (id 46).
//
// The block has no behavior of its own: ignition lives in the systems a
// TNT block reacts to. Flint & steel primes it through
// ItemFlintSteel::onActivate, redstone power primes it through
// redstone::updateTntAt, and a blast that removes the block primes a new
// body from world::Explosion (the chain reaction). Every path funnels
// into World::primeTntBlock — block to air, PrimedTntEntity with the
// reference toss motion and 80-tick fuse, and the fuse hiss — and the
// detonation runs World::tickPrimedTnts -> world::Explosion (power 4).
// Breaking the block drops nothing, per block::blockDropFor.
#include "BlockTNT.h"

namespace cursestone::block {}
