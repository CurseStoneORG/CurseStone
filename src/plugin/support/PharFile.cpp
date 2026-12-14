/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

 * CurseStone | Open Source server Software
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
// PharFile — manifest parser and entry extraction (little-endian, the
// exact layout ext/phar/phar.c parses):
//   [PHP stub ending in __HALT_COMPILER();]
//   u32 manifest_length (the size of what follows),
//   u32 entry_count, u16 api version (0x1110 = 1.1.1), u32 global flags,
//   u32 alias_len + alias, u32 meta_len + meta, then per entry:
//   u32 name_len + name, u32 uncompressed_size, u32 timestamp,
//   u32 compressed_size, u32 crc32, u32 entry_flags, u32 meta_len + meta —
//   then the entry bodies in manifest order. PHAR_ENT_COMPRESSED_GZ
//   (0x1000) marks a gz body; whole-archive gz starts with the gzip magic.
#include "plugin/support/PharFile.h"
#include <cstring>
#include <fstream>
#include <vector>

#include <zlib.h>

namespace cursestone::plugin {

namespace {

constexpr const char* kHaltToken = "__HALT_COMPILER();";
constexpr uint32_t kEntGz = 0x00001000;
constexpr uint32_t kEntBz2 = 0x00002000;
constexpr size_t kMaxArchive = 512u * 1024 * 1024;   // 512 MB raw archive
constexpr size_t kMaxEntry = 256u * 1024 * 1024;    // 256 MB per entry

uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

std::string readString(const uint8_t*& p, const uint8_t* end, uint32_t len,
                       std::string& err) {
    if (len > static_cast<uint32_t>(end - p)) {
        err = "truncated manifest";
        return {};
    }
    std::string s(reinterpret_cast<const char*>(p), len);
    p += len;
    return s;
}

// Raw zlib/gzip inflate (windowBits 15+32 autodetects the container the
// way ext/phar does: zlib streams and whole-gzip archives both decode).
bool inflateBody(const uint8_t* src, size_t srcLen, size_t expected,
                 std::string& out, std::string& err) {
    size_t cap = expected ? expected : (srcLen * 6 + 64);
    out.resize(cap);
    z_stream zs{};
    if (inflateInit2(&zs, 15 + 32) != Z_OK) {
        err = "zlib init failed";
        return false;
    }
    zs.next_in = const_cast<Bytef*>(src);
    zs.avail_in = static_cast<uInt>(srcLen);
    size_t written = 0;
    bool done = false;
    while (!done) {
        if (written == out.size())
            out.resize(out.size() * 2);
        zs.next_out = reinterpret_cast<Bytef*>(out.data() + written);
        zs.avail_out = static_cast<uInt>(out.size() - written);
        const int rc = inflate(&zs, Z_NO_FLUSH);
        written = out.size() - zs.avail_out;
        if (rc == Z_STREAM_END) {
            done = true;
        } else if (rc != Z_OK) {
            inflateEnd(&zs);
            err = "corrupt gz entry body";
            return false;
        }
        if (!done && zs.avail_in == 0 && zs.avail_out > 0) {
            inflateEnd(&zs);
            err = "truncated gz entry body";
            return false;
        }
        if (out.size() > kMaxEntry) {
            inflateEnd(&zs);
            err = "entry body exceeds the size limit";
            return false;
        }
    }
    inflateEnd(&zs);
    out.resize(written);
    return true;
}

} // namespace

bool PharFile::open(const std::string& path, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "cannot open archive";
        return false;
    }
    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (raw.size() < 64 || raw.size() > kMaxArchive) {
        err = "not a phar archive (size)";
        return false;
    }
    const uint8_t* base = reinterpret_cast<const uint8_t*>(raw.data());
    (void)base;

    // A whole-archive gz phar starts with the gzip magic: everything
    // (stub included) inflates before any parsing happens.
    if (raw.size() >= 3 && static_cast<uint8_t>(raw[0]) == 0x1F &&
        static_cast<uint8_t>(raw[1]) == 0x8B && static_cast<uint8_t>(raw[2]) == 0x08) {
        std::string whole;
        if (!inflateBody(base, raw.size(), 0, whole, err))
            return false;
        raw = std::move(whole);
        if (raw.size() < 64) {
            err = "inflated archive is too small";
            return false;
        }
        base = reinterpret_cast<const uint8_t*>(raw.data());
    }

    // Locate the stub end with ext/phar's exact rule: after
    // __HALT_COMPILER(); an optional " or "\n" introduces the closing tag,
    // then \r\n or \n. The manifest starts right after it.
    size_t halt = raw.find(kHaltToken);
    if (halt == std::string::npos) {
        err = "not a phar archive (missing stub)";
        return false;
    }
    size_t pos = halt + std::strlen(kHaltToken);
    if (pos + 2 < raw.size() && (raw[pos] == ' ' || raw[pos] == '\n') &&
        raw.compare(pos + 1, 2, "?>") == 0) {
        pos += 3;
        if (pos < raw.size() && raw[pos] == '\r') {
            ++pos;
            if (pos < raw.size() && raw[pos] == '\n')
                ++pos;
        } else if (pos < raw.size() && raw[pos] == '\n') {
            ++pos;
        }
    }

    // Manifest layout (ext/phar/phar.c phar_parse_pharfile): u32 length
    // of the manifest content, then u32 entry count, u16 api version
    // (BCD nibbles, 0x1110 = 1.1.1), u32 flags, u32 alias length, alias,
    // u32 metadata length, metadata, then the per-entry rows.
    std::string body = raw.substr(pos);
    if (body.size() < 4) {
        err = "truncated manifest";
        return false;
    }
    const uint32_t manifestLen = readU32(reinterpret_cast<const uint8_t*>(body.data()));
    if (manifestLen < 18 || manifestLen > body.size() - 4) {
        err = "truncated manifest";
        return false;
    }
    const uint8_t* bp = reinterpret_cast<const uint8_t*>(body.data()) + 4;
    const uint8_t* end = bp + manifestLen;
    const uint32_t entryCount = readU32(bp);
    const uint16_t manifestVer =
        static_cast<uint16_t>((bp[4] << 8) | bp[5]);
    if ((manifestVer & 0xFFF0u) < 0x1000u) {
        err = "unsupported phar api version";
        return false;
    }
    const uint8_t* p = bp + 6;
    p += 4; // global flags (whole-archive gz was handled via the magic)
    const uint32_t aliasLen = readU32(p);
    p += 4;
    (void)readString(p, end, aliasLen, err);
    if (!err.empty())
        return false;
    const uint32_t metaLen = readU32(p);
    p += 4;
    (void)readString(p, end, metaLen, err);
    if (!err.empty())
        return false;
    if (entryCount > 100000) {
        err = "manifest entry count out of range";
        return false;
    }

    std::vector<EntryMeta> metas;
    std::vector<std::string> names;
    metas.reserve(entryCount);
    names.reserve(entryCount);
    for (uint32_t i = 0; i < entryCount; ++i) {
        EntryMeta m;
        const uint32_t nameLen = readU32(p);
        p += 4;
        std::string name = readString(p, end, nameLen, err);
        if (!err.empty())
            return false;
        m.uncompressed = readU32(p);
        p += 4;
        p += 4; // timestamp
        m.compressed = readU32(p);
        p += 4;
        p += 4; // crc32
        m.flags = readU32(p);
        p += 4;
        const uint32_t entryMetaLen = readU32(p);
        p += 4;
        (void)readString(p, end, entryMetaLen, err);
        if (!err.empty())
            return false;
        if (m.uncompressed > kMaxEntry) {
            err = "entry '" + name + "' exceeds the size limit";
            return false;
        }
        names.push_back(std::move(name));
        metas.push_back(m);
    }

    // Entry bodies follow the manifest (outside manifestLen). When the
    // archive carries a signature (PHAR_HDR_SIGNATURE in the flags), the
    // tail is [signature][u32 algorithm][GBMB] and the bodies end before
    // it — ext/phar enforces the signature, so a real plugin phar always
    // has one.
    long bodyEnd = body.size() - 4;
    if (body.size() >= 12 + 8) {
        const uint8_t* tail = base + (body.size() - 8);
        if (std::memcmp(tail + 4, "GBMB", 4) == 0) {
            const uint32_t sigFlags = readU32(tail);
            size_t sigLen = 0;
            switch (sigFlags) {
            case 0x0001: // MD5
            case 0x0002: // SHA1
                sigLen = 20;
                break;
            case 0x0003: // SHA256
                sigLen = 32;
                break;
            case 0x0004: // SHA512
                sigLen = 64;
                break;
            case 0x0010: // OpenSSL
            case 0x0011: // OpenSSL SHA256
            case 0x0012: // OpenSSL SHA512
                if (body.size() >= 16) {
                    sigLen = readU32(base + (body.size() - 12));
                }
                break;
            default:
                sigLen = 0;
                break;
            }
            if (sigLen > 0 && static_cast<long>(sigLen) + 8 <= bodyEnd)
                bodyEnd -= static_cast<long>(sigLen) + 8;
        }
    }
    const uint8_t* fileEnd = base + bodyEnd;
    for (size_t i = 0; i < metas.size(); ++i) {
        const EntryMeta& m = metas[i];
        if (static_cast<size_t>(fileEnd - p) < m.compressed) {
            err = "entry '" + names[i] + "' is truncated";
            return false;
        }
        std::string content;
        if (m.flags & kEntGz) {
            if (!inflateBody(p, m.compressed, m.uncompressed, content, err))
                return false;
        } else if (m.flags & kEntBz2) {
            err = "bzip2-compressed phar entries are not supported";
            return false;
        } else {
            if (m.compressed != m.uncompressed) {
                err = "entry '" + names[i] + "' size mismatch";
                return false;
            }
            content.assign(reinterpret_cast<const char*>(p), m.compressed);
        }
        p += m.compressed;
        (void)end;
        entries_.emplace(std::move(names[i]), std::move(content));
    }

    ok_ = true;
    return true;
}

const std::string* PharFile::entry(const std::string& name) const {
    auto it = entries_.find(name);
    return it == entries_.end() ? nullptr : &it->second;
}

} // namespace cursestone::plugin
