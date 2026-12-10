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
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// VanillaNoise — the COMPLETE vanilla noise set.
//
// The eight PerlinNoise layers RandomLevelSource builds, with the same
// levels and in the SAME construction order:
//
//   lperlinNoise1(&random, 16)   lperlinNoise2(&random, 16)
//   perlinNoise1 (&random,  8)   perlinNoise2 (&random,  4)
//   perlinNoise3 (&random,  4)   scaleNoise   (&random, 10)
//   depthNoise   (&random, 16)   forestNoise  (&random,  8)
//
// Order matters: the eight layers feed off the SAME MersenneRandom, so
// each consumes its share of the sequence. Changing the order (or a
// layer's levels) shifts the rest and the world stops matching vanilla.
// This is the part that cannot be improvised.
#pragma once
#include "cursestone/CsExport.h"

#include "world/generator/noise/MersenneRandom.h"
#include "world/generator/noise/PerlinNoise.h"

namespace cursestone::world::generator {

class CS_API VanillaNoise {
  public:
    explicit VanillaNoise(int64_t seed)
        : random((long)seed), lperlinNoise1(&random, 16), lperlinNoise2(&random, 16),
          perlinNoise1(&random, 8), perlinNoise2(&random, 4), perlinNoise3(&random, 4),
          scaleNoise(&random, 10), depthNoise(&random, 16), forestNoise(&random, 8) {
    }

    // Must come first: every layer takes &random.
    MersenneRandom random;

    PerlinNoise lperlinNoise1; // "low" noise A (continents/hollows)
    PerlinNoise lperlinNoise2; // "low" noise B (middle fill)
    PerlinNoise perlinNoise1;  // main selector noise (8 octaves)
    PerlinNoise perlinNoise2;  // climate
    PerlinNoise perlinNoise3;  // climate
    PerlinNoise scaleNoise;    // terrain scale
    PerlinNoise depthNoise;    // vertical depth
    PerlinNoise forestNoise;   // vegetation density
};

// ============================================================
// Bridge from the vanilla noise to a [-1, 1] value
// ============================================================
// Vanilla PerlinNoise sums the octaves BACKWARDS from a normal fbm:
//
//     vanilla(x, y) = sum(noise(x/2^i, y/2^i) * 2^i)      (pow /= 2)
//     fbm(x, y)     = sum(noise(x*2^i, y*2^i) * 0.5^i)
//
// so its dominant octave (the last) sits 2^(levels-1) times farther
// out than the frequency it is passed, and at the generator's block
// scale the field comes out nearly constant. These functions bring the
// dominant octave back to the base frequency (multiplying the input by
// 2^(levels-1)) and divide by the total amplitude sum(2^i) =
// 2^levels - 1, leaving a value bounded in [-1, 1] comparable to the
// fbm the generator was calibrated against.
inline double layerAmplitudeSum(int levels) {
    double s = 0.0, amp = 1.0;
    for (int i = 0; i < levels; ++i) {
        s += amp;
        amp *= 2.0;
    }
    return s;
}

inline double layerDominantScale(int levels) {
    return (levels <= 0) ? 1.0 : (double)(1u << (levels - 1));
}

inline double noiseValue2d(PerlinNoise& p, double x, double y) {
    // The two constants come precomputed from the layer (init());
    // recomputing them with a loop on EVERY field evaluation is pure
    // overhead, and each terrain column asks for dozens of these. Same
    // values, same bits, no loop.
    const double sum = p.amplitudeSum();
    if (sum <= 0.0)
        return 0.0;
    const double k = p.dominantScale();
    return (double)p.getValue((float)(x * k), (float)(y * k)) / sum;
}

inline double noiseValue3d(PerlinNoise& p, double x, double y, double z) {
    const double sum = p.amplitudeSum();
    if (sum <= 0.0)
        return 0.0;
    const double k = p.dominantScale();
    return (double)p.getValue((float)(x * k), (float)(y * k), (float)(z * k)) / sum;
}

} // namespace cursestone::world::generator
