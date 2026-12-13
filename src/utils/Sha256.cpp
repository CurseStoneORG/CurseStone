/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
#include "Sha256.h"

#include <cstdio>

namespace cursestone::utils {

namespace {

// FIPS 180-4 round constants.
constexpr uint32_t kRoundConstants[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
    0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
    0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
    0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
    0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

inline uint32_t rotr(uint32_t x, int n) {
    return (x >> n) | (x << (32 - n));
}

} // namespace

Sha256::Sha256() {
    reset();
}

void Sha256::reset() {
    state_[0] = 0x6a09e667;
    state_[1] = 0xbb67ae85;
    state_[2] = 0x3c6ef372;
    state_[3] = 0xa54ff53a;
    state_[4] = 0x510e527f;
    state_[5] = 0x9b05688c;
    state_[6] = 0x1f83d9ab;
    state_[7] = 0x5be0cd19;
    total_bytes_ = 0;
    buffer_len_ = 0;
}

void Sha256::compressBlock(const uint8_t* block) {
    uint32_t w[64];

    for (int i = 0; i < 16; ++i) {
        w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
               (uint32_t)block[i * 4 + 2] << 8 | (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];

    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + kRoundConstants[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(const uint8_t* data, size_t len) {
    total_bytes_ += len;

    // Fill the pending block first so streaming callers pay no copies.
    if (buffer_len_ > 0) {
        size_t take = 64 - buffer_len_;
        if (take > len)
            take = len;
        for (size_t i = 0; i < take; ++i)
            buffer_[buffer_len_ + i] = data[i];
        buffer_len_ += take;
        data += take;
        len -= take;
        if (buffer_len_ == 64) {
            compressBlock(buffer_);
            buffer_len_ = 0;
        }
    }
    while (len >= 64) {
        compressBlock(data);
        data += 64;
        len -= 64;
    }
    for (size_t i = 0; i < len; ++i)
        buffer_[buffer_len_ + i] = data[i];
    buffer_len_ += len;
}

void Sha256::finish(uint8_t* out) {
    uint64_t bits = total_bytes_ * 8;
    uint8_t pad = 0x80;

    // Padding: one 0x80, zeros up to 56 mod 64, then the big-endian bit
    // length in a final block.
    update(&pad, 1);
    pad = 0x00;
    while (buffer_len_ != 56)
        update(&pad, 1);

    uint8_t length_bytes[8];
    for (int i = 0; i < 8; ++i)
        length_bytes[i] = (uint8_t)(bits >> (56 - i * 8));
    buffer_len_ = 56;
    for (int i = 0; i < 8; ++i)
        buffer_[56 + i] = length_bytes[i];
    compressBlock(buffer_);
    buffer_len_ = 0;

    for (int i = 0; i < 8; ++i) {
        out[i * 4] = (uint8_t)(state_[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(state_[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(state_[i] >> 8);
        out[i * 4 + 3] = (uint8_t)state_[i];
    }
    reset();
}

std::string Sha256::digest(const uint8_t* data, size_t len) {
    Sha256 h;

    h.update(data, len);
    uint8_t out[DIGEST_BYTES];
    h.finish(out);
    return std::string(reinterpret_cast<const char*>(out), DIGEST_BYTES);
}

bool Sha256::digestFile(const std::string& path, std::string& out) {
    FILE* f = std::fopen(path.c_str(), "rb");

    if (!f)
        return false;

    Sha256 h;
    uint8_t chunk[8192];
    size_t n;

    while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0)
        h.update(chunk, n);
    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    if (!ok)
        return false;

    uint8_t raw[DIGEST_BYTES];
    h.finish(raw);
    out.assign(reinterpret_cast<const char*>(raw), DIGEST_BYTES);
    return true;
}

} // namespace cursestone::utils
