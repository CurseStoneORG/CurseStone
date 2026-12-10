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
// PerlinNoise — the vanilla octave sum: `levels` layers of
// ImprovedNoise, each at double the frequency and half the amplitude
// (value += noise(x*pow, y*pow)/pow; pow /= 2).
//
// Copied 1:1 from `handheld/src/world/level/levelgen/synth/PerlinNoise.h`
// (SSMGAlt/PocketEdition).
#pragma once
#include "cursestone/CsExport.h"

#include "world/generator/noise/MersenneRandom.h"
#include "world/generator/noise/Synth.h"

namespace cursestone::world::generator {

class CS_API ImprovedNoise;

class CS_API PerlinNoise : public Synth {
  public:
    explicit PerlinNoise(int levels);
    PerlinNoise(MersenneRandom* random, int levels);
    ~PerlinNoise() override;

    float getValue(float x, float y) override;
    float getValue(float x, float y, float z);

    float* getRegion(float* buffer, float x, float y, float z, int xSize, int ySize, int zSize,
                     float xScale, float yScale, float zScale);
    float* getRegion(float* sr, int x, int z, int xSize, int zSize, float xScale, float zScale,
                     float pow);

    int hashCode();

    // Addition (not in the original): how many octaves this layer has.
    // Vanilla sums the octaves WITHOUT dividing by the total amplitude,
    // so its output grows with `levels`; our generator expects fields in
    // [-1, 1] and uses this to normalize.
    int levelCount() const {
        return levels;
    }

    // Optimization (does not change a single bit): the vanilla noise
    // bridge (noise/VanillaNoise.h) needs these two constants on EVERY
    // field evaluation; recomputing them with a loop per call is pure
    // overhead. They are pure layer values, so they are stored once in
    // init() and read here. Same numbers, same order of summation: the
    // output of getValue() is untouched.
    double amplitudeSum() const {
        return amp_sum_;
    }
    double dominantScale() const {
        return dom_scale_;
    }

  private:
    ImprovedNoise** noiseLevels;
    int levels;

    // Precomputed constants (see the accessors above). Identical to what
    // layerAmplitudeSum()/layerDominantScale() compute in VanillaNoise.h,
    // just not repeated per sample.
    double amp_sum_ = 1.0;
    double dom_scale_ = 1.0;

    MersenneRandom _random;
    MersenneRandom* _rndPtr;

    void init(int levels);
};

} // namespace cursestone::world::generator
