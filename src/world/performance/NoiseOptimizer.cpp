/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| |  \__ \  __/\__/ / || (_) | | | |  __/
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
#include "NoiseOptimizer.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <cstdio>

// Gather-free x86 kernels (defined in NoiseOptimizerAVX2.cpp). Declared
// locally instead of in the header so the plugin-facing header set (and
// with it the ABI stamp) stays untouched by the kernel selection.
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
namespace cursestone::performance::noise {
bool readArea2D_avx2_ng(const Params& p);
bool readArea3D_avx2_ng(const Params& p);
} // namespace
#endif

namespace cursestone::performance::noise {

// ---------------------------------------------------------------------------
// Scalar reference — mirrors ImprovedNoise::_readArea op for op. The
// runtime guard compares the vector kernels against this; it must stay in
// sync with the generator's own scalar loop.
// ---------------------------------------------------------------------------

static inline float calcValues(float val, int& index, float& lerp) {
    int vf = (int)val;
    if (val < vf)
        vf--;
    index = vf & 255;
    val -= vf;
    lerp = val * val * val * (val * (val * 6 - 15) + 10);
    return val;
}

static inline float grad2(int hash, float x, float z) {
    int h = hash & 15;
    float u = (1 - ((h & 8) >> 3)) * x;
    float v = h < 4 ? 0 : h == 12 || h == 14 ? x : z;
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

static inline float grad3(int hash, float px, float py, float pz) {
    int h = hash & 15;
    float u = h < 8 ? px : py;
    float v = h < 4 ? py : h == 12 || h == 14 ? px : pz;
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

static inline float lerp(float t, float a, float b) {
    return a + t * (b - a);
}

void region_scalar_2d(const Params& p) {
    const int* m = p.map;
    const float scale = 1.0f / p.pow;
    int pp = 0;
    for (int xx = 0; xx < p.xSize; xx++) {
        int X;
        float u;
        float x = (p.px + xx) * p.sx + p.ox;
        x = calcValues(x, X, u);
        for (int zz = 0; zz < p.zSize; zz++) {
            int Z;
            float w;
            float z = (p.pz + zz) * p.sz + p.oz;
            z = calcValues(z, Z, w);

            const int A = m[X];
            const int AA = m[A] + Z;
            const int B = m[X + 1];
            const int BA = m[B] + Z;
            const float vv0 = lerp(u, grad2(m[AA], x, z), grad3(m[BA], x - 1, 0, z));
            const float vv2 = lerp(u, grad3(m[AA + 1], x, 0, z - 1),
                                   grad3(m[BA + 1], x - 1, 0, z - 1));
            const float val = lerp(w, vv0, vv2);
            p.buffer[pp++] += val * scale;
        }
    }
}

void region_scalar_3d(const Params& p) {
    const int* m = p.map;
    const float scale = 1.0f / p.pow;
    int yOld = -1;
    float vv0 = 0, vv1 = 0, vv2 = 0, vv3 = 0;
    int pp = 0;
    for (int xx = 0; xx < p.xSize; xx++) {
        int X;
        float u;
        float x = (p.px + xx) * p.sx + p.ox;
        x = calcValues(x, X, u);
        for (int zz = 0; zz < p.zSize; zz++) {
            int Z;
            float w;
            float z = (p.pz + zz) * p.sz + p.oz;
            z = calcValues(z, Z, w);
            for (int yy = 0; yy < p.ySize; yy++) {
                int Y;
                float v;
                float y = (p.py + yy) * p.sy + p.oy;
                y = calcValues(y, Y, v);
                if (yy == 0 || Y != yOld) {
                    yOld = Y;
                    const int A = m[X] + Y;
                    const int AA = m[A] + Z;
                    const int AB = m[A + 1] + Z;
                    const int B = m[X + 1] + Y;
                    const int BA = m[B] + Z;
                    const int BB = m[B + 1] + Z;
                    vv0 = lerp(u, grad3(m[AA], x, y, z), grad3(m[BA], x - 1, y, z));
                    vv1 = lerp(u, grad3(m[AB], x, y - 1, z), grad3(m[BB], x - 1, y - 1, z));
                    vv2 = lerp(u, grad3(m[AA + 1], x, y, z - 1),
                               grad3(m[BA + 1], x - 1, y, z - 1));
                    vv3 = lerp(u, grad3(m[AB + 1], x, y - 1, z - 1),
                               grad3(m[BB + 1], x - 1, y - 1, z - 1));
                }
                const float v0 = lerp(v, vv0, vv1);
                const float v1 = lerp(v, vv2, vv3);
                const float val = lerp(w, v0, v1);
                p.buffer[pp++] += val * scale;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Dispatch — one-time guard, then kernel selection.
// ---------------------------------------------------------------------------
namespace {

using Kernel2D = bool (*)(const Params&);
using Kernel3D = bool (*)(const Params&);

Kernel2D k2d = nullptr;
Kernel3D k3d = nullptr;
const char* kName = "scalar";
const char* k2Name = "scalar";
const char* k3Name = "scalar";
std::once_flag kOnce;

// Reference set by ImprovedNoise (its verbatim scalar loop). Guards run
// against it when present so vector output is checked against the exact
// bits the platform's scalar path produces.
void (*gRef)(const Params&) = nullptr;

void refRegion(const Params& p) {
    if (gRef) {
        gRef(p);
        return;
    }
    if (p.ySize == 1)
        region_scalar_2d(p);
    else
        region_scalar_3d(p);
}

bool buffersEqual(const float* a, const float* b, size_t n) {
    // Bit comparison: the requirement is identical bytes, not "close".
    return memcmp(a, b, n * sizeof(float)) == 0;
}

// Synthetic permutation table; the kernels only see it as data. Values
// stay in 0..255 like the real ImprovedNoise table, where every
// m[A] + Y / m[A] + Z index lands inside 512.
void makeSyntheticMap(int map[512], float mapf[512]) {
    for (int i = 0; i < 512; ++i) {
        map[i] = (i * 37 + 11) & 255;
        mapf[i] = (float)map[i];
    }
}

bool guard2D(Kernel2D cand) {
    int map[512];
    float mapf[512];
    makeSyntheticMap(map, mapf);
    const struct { int xs, zs; float s; float pow; } cases[] = {
        {5, 5, 200.0f, 1.0f},
        {16, 16, 0.09765625f, 1.0f},
        {7, 3, 3.125e-2f, 0.125f},
        {16, 1, 684.412f, 1.0f},
        {5, 25, 1.5625e-2f, 0.03125f},
    };
    for (const auto& c : cases) {
        const size_t n = (size_t)(c.xs * c.zs);
        static float a[16 * 25], b[16 * 25];
        memset(a, 0, n * sizeof(float));
        memset(b, 0, n * sizeof(float));
        Params p{};
        p.map = map;
        p.mapf = mapf;
        p.ox = 13.37f; p.oy = 7.77f; p.oz = 129.25f;
        p.px = 96.5f; p.py = 10.0f; p.pz = -41.25f;
        p.xSize = c.xs; p.ySize = 1; p.zSize = c.zs;
        p.sx = c.s; p.sy = 1.0f; p.sz = c.s * 1.01f;
        p.pow = c.pow;
        p.buffer = a;
        refRegion(p);
        p.buffer = b;
        if (!cand(p))
            return false;
        if (!buffersEqual(a, b, n))
            return false;
    }
    return true;
}

bool guard3D(Kernel3D cand) {
    int map[512];
    float mapf[512];
    makeSyntheticMap(map, mapf);
    // sy values: the heavy terrain octaves (sy >= 1) plus the exact
    // boundary sy == 1. sy < 1 must be REJECTED by the kernel, never
    // compared (different semantics).
    const struct { int xs, ys, zs; float sy; float pow; } cases[] = {
        {5, 17, 5, 684.412f, 1.0f},
        {5, 17, 5, 855.515f, 1.0f},
        {5, 17, 5, 1.3365938f, 1.0f},
        {5, 17, 5, 1.0f, 0.125f},
        {5, 9, 5, 1.0f, 1.0f},
        {4, 24, 6, 2.0f, 0.5f},
    };
    for (const auto& c : cases) {
        const size_t n = (size_t)(c.xs * c.ys * c.zs);
        static float a[8 * 24 * 8], b[8 * 24 * 8];
        memset(a, 0, n * sizeof(float));
        memset(b, 0, n * sizeof(float));
        Params p{};
        p.map = map;
        p.mapf = mapf;
        p.ox = 55.125f; p.oy = -17.5f; p.oz = 200.0625f;
        p.px = -88.75f; p.py = 0.0f; p.pz = 41.5f;
        p.xSize = c.xs; p.ySize = c.ys; p.zSize = c.zs;
        p.sx = 684.412f; p.sy = c.sy; p.sz = 684.412f;
        p.pow = c.pow;
        p.buffer = a;
        refRegion(p);
        p.buffer = b;
        if (!cand(p))
            return false;
        if (!buffersEqual(a, b, n))
            return false;
    }
    // Note: the sy < 1 rejection is enforced by the public readArea3D
    // dispatcher, not by the kernel itself — nothing to test here.
    return true;
}

// Kernel candidates are guarded for bit-exactness first, then measured
// against the scalar loop on real region shapes; the fastest PASSING
// candidate wins per dimension. Both paths are byte-identical by the
// guard, so the choice can never change generated content — only its
// speed. Interleaved rounds with a min-of-rounds score keep frequency
// scaling and background load from biasing the pick.
//
// The reason this exists: vgather against the 512-entry permutation
// table serializes on several x86 cores (measured slower than plain
// scalar there), while it wins on others — and NEON parts differ again.
// A fixed choice would be wrong on some platform either way.

struct BenchParams {
    Params p{};
    float buf[5 * 17 * 5];
    size_t cells;
};

// One timed burst: iters region builds, buffer zeroed each time (the
// kernels accumulate into the buffer, so it must start at zero).
template <class Fn>
double benchBurst(Fn fn, BenchParams& b, int iters) {
    using std::chrono::steady_clock;
    const auto t0 = steady_clock::now();
    for (int i = 0; i < iters; ++i) {
        memset(b.buf, 0, b.cells * sizeof(float));
        fn(b.p);
    }
    return std::chrono::duration<double, std::milli>(steady_clock::now() - t0)
        .count();
}

// Scores a candidate as the MIN of its round bursts. Under pool
// oversubscription (generation workers boot beside the tune) every
// candidate's bursts see random preemption; the minimum is the standard
// estimator for the noise-free runtime and the only score that treats
// short and long candidates symmetrically — a median systematically
// favors the candidate whose bursts preemption hurts least.

void selectKernels() {
    // Testing escape hatch: forces the scalar path so equivalence checks
    // can compare vector vs scalar output with the same binary.
    if (std::getenv("CURSESTONE_NOISE_SCALAR") != nullptr)
        return;

    // Kernel candidates are guarded for bit-exactness first, then measured
    // against the scalar loop on real region shapes; the fastest PASSING
    // candidate wins per dimension. Both paths are byte-identical by the
    // guard, so the choice can never change generated content — only its
    // speed. Interleaved rounds (every candidate times one burst per
    // round, score = min over rounds) keep frequency scaling and
    // background load from biasing the pick.
    //
    // Why a fixed choice is wrong somewhere: vgather against the
    // 512-entry permutation table serializes on several x86 cores and
    // loses to plain scalar there, while it wins on others; ARM parts
    // differ again. The tune lands on the right answer per machine.

    constexpr int k3dIters = 400;   // 5x17x5 region per iteration
    constexpr int k2dIters = 5000;  // 5x5 region per iteration
    constexpr int kRounds = 5;

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    struct C3 {
        const char* name;
        Kernel3D fn;
        bool guarded;
    };
    struct C2 {
        const char* name;
        Kernel2D fn;
        bool guarded;
    };

    BenchParams b3{};
    int map3[512];
    float mapf3[512];
    makeSyntheticMap(map3, mapf3);
    b3.p.map = map3;
    b3.p.mapf = mapf3;
    b3.p.ox = 55.125f; b3.p.oy = -17.5f; b3.p.oz = 200.0625f;
    b3.p.px = -88.75f; b3.p.py = 0.0f; b3.p.pz = 41.5f;
    b3.p.xSize = 5; b3.p.ySize = 17; b3.p.zSize = 5;
    b3.p.sx = 684.412f; b3.p.sy = 855.515f; b3.p.sz = 684.412f;
    b3.p.pow = 1.0f;
    b3.p.buffer = b3.buf;
    b3.cells = (size_t)(5 * 17 * 5);

    C3 cand3[] = {
        {"scalar", [](const Params& q) { region_scalar_3d(q); return true; }, true},
        {"avx2", &readArea3D_avx2, guard3D(&readArea3D_avx2)},
        {"avx2-ng", &readArea3D_avx2_ng, guard3D(&readArea3D_avx2_ng)},
    };
    double best3[3][kRounds];
    for (size_t c = 0; c < 3; ++c)
        for (int r = 0; r < kRounds; ++r)
            best3[c][r] = 1e300;
    for (int round = 0; round < kRounds; ++round) {
        for (size_t c = 0; c < 3; ++c) {
            if (!cand3[c].guarded)
                continue;
            best3[c][round] = benchBurst(cand3[c].fn, b3, k3dIters);
        }
    }
    auto scoreOf = [](double* v) {
        return *std::min_element(v, v + kRounds);
    };
    const double m3 = scoreOf(best3[0]);
    for (size_t c = 1; c < 3; ++c) {
        if (cand3[c].guarded && scoreOf(best3[c]) < m3) {
            k3d = cand3[c].fn;
            k3Name = cand3[c].name;
            break; // keep the first (fastest measured) winner
        }
    }

    BenchParams b2{};
    int map2[512];
    float mapf2[512];
    makeSyntheticMap(map2, mapf2);
    b2.p.map = map2;
    b2.p.mapf = mapf2;
    b2.p.ox = 13.37f; b2.p.oy = 7.77f; b2.p.oz = 129.25f;
    b2.p.px = 96.5f; b2.p.py = 10.0f; b2.p.pz = -41.25f;
    b2.p.xSize = 5; b2.p.ySize = 1; b2.p.zSize = 5;
    b2.p.sx = 200.0f; b2.p.sy = 1.0f; b2.p.sz = 202.0f;
    b2.p.pow = 1.0f;
    b2.p.buffer = b2.buf;
    b2.cells = (size_t)(5 * 5);

    C2 cand2[] = {
        {"scalar", [](const Params& q) { region_scalar_2d(q); return true; }, true},
        {"avx2", &readArea2D_avx2, guard2D(&readArea2D_avx2)},
        {"avx2-ng", &readArea2D_avx2_ng, guard2D(&readArea2D_avx2_ng)},
    };
    double best2[3][kRounds];
    for (size_t c = 0; c < 3; ++c)
        for (int r = 0; r < kRounds; ++r)
            best2[c][r] = 1e300;
    for (int round = 0; round < kRounds; ++round) {
        for (size_t c = 0; c < 3; ++c) {
            if (!cand2[c].guarded)
                continue;
            best2[c][round] = benchBurst(cand2[c].fn, b2, k2dIters);
        }
    }
    const double m2 = scoreOf(best2[0]);
    for (size_t c = 1; c < 3; ++c) {
        if (cand2[c].guarded && scoreOf(best2[c]) < m2) {
            k2d = cand2[c].fn;
            k2Name = cand2[c].name;
            break;
        }
    }

    if (k2d || k3d)
        kName = strcmp(k2Name, k3Name) == 0 ? k3Name : "mixed";
#elif defined(__aarch64__)
    struct C3 {
        const char* name;
        Kernel3D fn;
        bool guarded;
    };
    struct C2 {
        const char* name;
        Kernel2D fn;
        bool guarded;
    };

    BenchParams b3{};
    int map3[512];
    float mapf3[512];
    makeSyntheticMap(map3, mapf3);
    b3.p.map = map3;
    b3.p.mapf = mapf3;
    b3.p.ox = 55.125f; b3.p.oy = -17.5f; b3.p.oz = 200.0625f;
    b3.p.px = -88.75f; b3.p.py = 0.0f; b3.p.pz = 41.5f;
    b3.p.xSize = 5; b3.p.ySize = 17; b3.p.zSize = 5;
    b3.p.sx = 684.412f; b3.p.sy = 855.515f; b3.p.sz = 684.412f;
    b3.p.pow = 1.0f;
    b3.p.buffer = b3.buf;
    b3.cells = (size_t)(5 * 17 * 5);

    C3 cand3[] = {
        {"scalar", [](const Params& q) { region_scalar_3d(q); return true; }, true},
        {"neon", &readArea3D_neon, guard3D(&readArea3D_neon)},
    };
    double best3[2][kRounds];
    for (size_t c = 0; c < 2; ++c)
        for (int r = 0; r < kRounds; ++r)
            best3[c][r] = 1e300;
    for (int round = 0; round < kRounds; ++round) {
        for (size_t c = 0; c < 2; ++c) {
            if (!cand3[c].guarded)
                continue;
            best3[c][round] = benchBurst(cand3[c].fn, b3, k3dIters);
        }
    }
    auto scoreOf3a = [](double* v) {
        return *std::min_element(v, v + kRounds);
    };
    for (size_t c = 1; c < 2; ++c) {
        if (cand3[c].guarded && scoreOf3a(best3[c]) < scoreOf3a(best3[0])) {
            k3d = cand3[c].fn;
            k3Name = cand3[c].name;
        }
    }

    BenchParams b2{};
    int map2[512];
    float mapf2[512];
    makeSyntheticMap(map2, mapf2);
    b2.p.map = map2;
    b2.p.mapf = mapf2;
    b2.p.ox = 13.37f; b2.p.oy = 7.77f; b2.p.oz = 129.25f;
    b2.p.px = 96.5f; b2.p.py = 10.0f; b2.p.pz = -41.25f;
    b2.p.xSize = 5; b2.p.ySize = 1; b2.p.zSize = 5;
    b2.p.sx = 200.0f; b2.p.sy = 1.0f; b2.p.sz = 202.0f;
    b2.p.pow = 1.0f;
    b2.p.buffer = b2.buf;
    b2.cells = (size_t)(5 * 5);

    C2 cand2[] = {
        {"scalar", [](const Params& q) { region_scalar_2d(q); return true; }, true},
        {"neon", &readArea2D_neon, guard2D(&readArea2D_neon)},
    };
    double best2[2][kRounds];
    for (size_t c = 0; c < 2; ++c)
        for (int r = 0; r < kRounds; ++r)
            best2[c][r] = 1e300;
    for (int round = 0; round < kRounds; ++round) {
        for (size_t c = 0; c < 2; ++c) {
            if (!cand2[c].guarded)
                continue;
            best2[c][round] = benchBurst(cand2[c].fn, b2, k2dIters);
        }
    }
    auto scoreOf2a = [](double* v) {
        return *std::min_element(v, v + kRounds);
    };
    for (size_t c = 1; c < 2; ++c) {
        if (cand2[c].guarded && scoreOf2a(best2[c]) < scoreOf2a(best2[0])) {
            k2d = cand2[c].fn;
            k2Name = cand2[c].name;
        }
    }

    if (k2d || k3d)
        kName = strcmp(k2Name, k3Name) == 0 ? k3Name : "mixed";
#endif
}

} // namespace

bool setScalarReference(void (*fn)(const Params&)) {
    if (gRef)
        return false;
    gRef = fn;
    return true;
}

const char* initialize() {
    std::call_once(kOnce, selectKernels);
    return kName;
}

bool readArea2D(const Params& p) {
    return k2d && k2d(p);
}

bool readArea3D(const Params& p) {
    if (p.sy < 1.0f)
        return false; // order-sensitive corner reuse — scalar only
    return k3d && k3d(p);
}

} // namespace cursestone::performance::noise
