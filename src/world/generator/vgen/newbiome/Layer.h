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

#pragma once
#include "cursestone/CsExport.h"

#include "vgen/Vanilla.h"
#include "vgen/Vanilla.h"

namespace vgen {

class CS_API LayerData {
public:

        int* mParentArea = mBuff0;
        int* mResult = mBuff1;
        void swap();

private:
        int mBuff0[24 * 24];
        int mBuff1[24 * 24];
};

class CS_API Layer;
typedef std::shared_ptr<Layer> LayerPtr;

class CS_API Layer : public std::enable_shared_from_this<Layer>{
protected:

        static const int OCEAN_ID = 0;
        static const int WARM_ID = 1;
        static const int MEDIUM_ID = 2;
        static const int COLD_ID = 3;
        static const int ICE_ID = 4;

        static const int SPECIAL_MASK = 0xf00;
        static const int SPECIAL_SHIFT = 8;
public:

        static void getDefaultLayers(int64_t seed, LayerPtr& biomeLayer, LayerPtr& zoomedLayer, GeneratorType type);

        Layer(RandomSeed seedMixup);
        virtual ~Layer();

        virtual void init(int64_t seed);
        void initRandom(int64_t x, int64_t y);
        int nextRandom(int max);
        virtual void fillArea(LayerData& layerData, int originX, int originY, int width, int height) = 0;

protected:

        static bool _isSame(const int a, const int b);
        static bool _isOcean(int id);
        int _random(int* list, int count);
        virtual int _modeOrRandom(const int a, const int b, const int c, const int d);

protected:

        int64_t mSeed = 0;
        int64_t mSeedMixup = 0;
        LayerPtr mParent;
};

} // namespace vgen

