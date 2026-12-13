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
#include "ResourcePack.h"

#include "utils/Sha256.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <zlib.h>

namespace cursestone::resourcepacks {

namespace {

// ---- Minimal JSON reader for manifest.json ----
// Pack authors ship arbitrary manifests; a small value tree keeps the
// field extraction robust without pulling a JSON dependency.

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolValue = false;
    double numberValue = 0.0;
    std::string stringValue;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::string, JsonValue>> members;

    const JsonValue* member(const char* key) const {
        for (const auto& m : members) {
            if (m.first == key)
                return &m.second;
        }
        return nullptr;
    }
};

class JsonParser {
  public:
    explicit JsonParser(const std::string& text) : text_(text) {}

    bool parseRoot(JsonValue& out, std::string& err) {
        if (!parseValue(out, 0)) {
            err = "invalid JSON near offset " + std::to_string(pos_);
            return false;
        }
        return true;
    }

  private:
    static constexpr int kMaxDepth = 32;

    void skipWs() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++pos_;
            else
                break;
        }
    }

    bool literal(const char* word, JsonValue::Type type, bool boolValue,
                 JsonValue& out) {
        size_t n = std::strlen(word);
        if (text_.compare(pos_, n, word) != 0)
            return false;
        out.type = type;
        out.boolValue = boolValue;
        pos_ += n;
        return true;
    }

    void utf8Append(uint32_t cp, std::string& out) {
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }

    bool hex4(uint32_t& out) {
        if (pos_ + 4 > text_.size())
            return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_ + i];
            v <<= 4;
            if (c >= '0' && c <= '9')
                v |= (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f')
                v |= (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                v |= (uint32_t)(c - 'A' + 10);
            else
                return false;
        }
        pos_ += 4;
        out = v;
        return true;
    }

    bool parseString(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"')
            return false;
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == '"') {
                ++pos_;
                return true;
            }
            if (c == '\\') {
                ++pos_;
                if (pos_ >= text_.size())
                    return false;
                char e = text_[pos_++];
                switch (e) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!hex4(cp))
                        return false;
                    // Surrogate pairs fold into one code point; lone
                    // surrogates ride their raw value.
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 1 < text_.size() &&
                        text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        uint32_t lo = 0;
                        if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF)
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8Append(cp, out);
                    break;
                }
                default:
                    return false;
                }
                continue;
            }
            out.push_back(c);
            ++pos_;
        }
        return false; // Unterminated string.
    }

    bool parseNumber(JsonValue& out) {
        size_t start = pos_;
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' ||
                c == 'e' || c == 'E')
                ++pos_;
            else
                break;
        }
        if (pos_ == start)
            return false;
        out.type = JsonValue::Type::Number;
        out.numberValue = std::strtod(text_.c_str() + start, nullptr);
        return true;
    }

    bool parseValue(JsonValue& out, int depth) {
        if (depth > kMaxDepth)
            return false;
        skipWs();
        if (pos_ >= text_.size())
            return false;
        char c = text_[pos_];
        if (c == '{')
            return parseObject(out, depth);
        if (c == '[')
            return parseArray(out, depth);
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return parseString(out.stringValue);
        }
        if (c == 't')
            return literal("true", JsonValue::Type::Bool, true, out);
        if (c == 'f')
            return literal("false", JsonValue::Type::Bool, false, out);
        if (c == 'n')
            return literal("null", JsonValue::Type::Null, false, out);
        return parseNumber(out);
    }

    bool parseObject(JsonValue& out, int depth) {
        out.type = JsonValue::Type::Object;
        ++pos_;
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < text_.size()) {
            skipWs();
            std::string key;
            if (!parseString(key))
                return false;
            skipWs();
            if (pos_ >= text_.size() || text_[pos_] != ':')
                return false;
            ++pos_;
            JsonValue child;
            if (!parseValue(child, depth + 1))
                return false;
            out.members.emplace_back(std::move(key), std::move(child));
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    bool parseArray(JsonValue& out, int depth) {
        out.type = JsonValue::Type::Array;
        ++pos_;
        skipWs();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < text_.size()) {
            JsonValue child;
            if (!parseValue(child, depth + 1))
                return false;
            out.array.push_back(std::move(child));
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    const std::string text_;
    size_t pos_ = 0;
};

// ---- Minimal zip reader (central directory walk) ----
// Only manifest.json is extracted; chunk streaming later reads the raw
// archive bytes, so STORED and DEFLATED manifest entries both work.

struct ZipEntry {
    std::string name;
    uint16_t flags = 0;
    uint16_t method = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    uint64_t localOffset = 0;
};

constexpr uint32_t kEocdSignature = 0x06054b50;
constexpr uint32_t kCentralSignature = 0x02014b50;
constexpr uint32_t kLocalSignature = 0x04034b50;
constexpr size_t kMaxManifestBytes = 4 * 1024 * 1024;
constexpr uint32_t kMaxCentralDirectoryBytes = 64 * 1024 * 1024;

uint16_t readU16(const uint8_t* p) {
    return (uint16_t)(p[0] | p[1] << 8);
}

uint32_t readU32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

// Reads @p len bytes at @p offset; the output is resized to what was
// actually read.
bool readFileAt(std::ifstream& in, uint64_t offset, size_t len,
                std::vector<uint8_t>& out) {
    if (len == 0)
        return true;
    in.clear();
    in.seekg((std::streamoff)offset);
    out.resize(len);
    in.read(reinterpret_cast<char*>(out.data()), (std::streamsize)len);
    out.resize((size_t)in.gcount());
    return out.size() == len;
}

// Inflates a raw-deflate stream; the destination is sized from the
// central directory's uncompressed-size field.
bool inflateRaw(const std::vector<uint8_t>& src, std::vector<uint8_t>& dst) {
    z_stream strm{};

    if (inflateInit2(&strm, -MAX_WBITS) != Z_OK)
        return false;
    strm.next_in = const_cast<uint8_t*>(src.data());
    strm.avail_in = (uInt)src.size();
    strm.next_out = dst.data();
    strm.avail_out = (uInt)dst.size();
    int rc = inflate(&strm, Z_FINISH);
    bool ok = rc == Z_STREAM_END && strm.avail_out == 0;
    inflateEnd(&strm);
    return ok;
}

// Appends @p number the way the era loader's PHP implode(".") renders
// integral floats ("1.0.0" from [1.0, 0, 0]).
void appendVersionNumber(double number, std::string& out) {
    char buf[32];

    if (number == std::floor(number))
        std::snprintf(buf, sizeof(buf), "%.0f", number);
    else
        std::snprintf(buf, sizeof(buf), "%g", number);
    if (!out.empty())
        out.push_back('.');
    out.append(buf);
}

// Verifies the manifest shape the era loader requires: format_version,
// header (with name, description, uuid and a three-number version) and
// modules, and extracts the fields the info entries carry.
bool extractManifestFields(const JsonValue& root, std::string& name,
                           std::string& uuid, std::string& version) {
    const JsonValue* formatVersion = root.member("format_version");
    const JsonValue* header = root.member("header");
    const JsonValue* modules = root.member("modules");

    if (!formatVersion || !header || header->type != JsonValue::Type::Object ||
        !modules)
        return false;

    const JsonValue* nameValue = header->member("name");
    const JsonValue* description = header->member("description");
    const JsonValue* uuidValue = header->member("uuid");
    const JsonValue* versionValue = header->member("version");

    if (!nameValue || nameValue->type != JsonValue::Type::String || !description ||
        description->type != JsonValue::Type::String || !uuidValue ||
        uuidValue->type != JsonValue::Type::String || !versionValue ||
        versionValue->type != JsonValue::Type::Array ||
        versionValue->array.size() != 3)
        return false;
    for (const auto& v : versionValue->array) {
        if (v.type != JsonValue::Type::Number)
            return false;
    }

    name = nameValue->stringValue;
    uuid = uuidValue->stringValue;
    for (const auto& v : versionValue->array)
        appendVersionNumber(v.numberValue, version);
    return true;
}

} // namespace

std::shared_ptr<ResourcePack> ResourcePack::load(const std::string& path,
                                                 std::string& err) {
    std::error_code ec;

    uint64_t fileSize = (uint64_t)std::filesystem::file_size(path, ec);
    if (ec) {
        err = "file not found";
        return nullptr;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "file not found";
        return nullptr;
    }

    // Locate the end-of-central-directory record: the fixed 22-byte
    // record can trail an archive comment, so the legal tail covers the
    // maximum comment size.
    if (fileSize < 22) {
        err = "not a zip archive";
        return nullptr;
    }
    size_t tailLen = (size_t)std::min<uint64_t>(fileSize, 22 + 65535);
    std::vector<uint8_t> tail;
    if (!readFileAt(in, fileSize - tailLen, tailLen, tail)) {
        err = "failed to read the archive tail";
        return nullptr;
    }
    size_t eocd = std::string::npos;
    if (tail.size() >= 22) {
        for (size_t i = tail.size() - 22 + 1; i-- > 0;) {
            if (readU32(tail.data() + i) == kEocdSignature) {
                eocd = i;
                break;
            }
        }
    }
    if (eocd == std::string::npos) {
        err = "not a zip archive (missing central directory)";
        return nullptr;
    }

    uint16_t entryCount = readU16(tail.data() + eocd + 10);
    uint32_t cdSize = readU32(tail.data() + eocd + 12);
    uint32_t cdOffset = readU32(tail.data() + eocd + 16);
    if (cdOffset == 0xFFFFFFFFu || cdSize == 0xFFFFFFFFu) {
        err = "zip64 archives are not supported";
        return nullptr;
    }
    if (cdSize > kMaxCentralDirectoryBytes) {
        err = "central directory too large";
        return nullptr;
    }

    std::vector<uint8_t> cd;
    if (!readFileAt(in, cdOffset, cdSize, cd)) {
        err = "failed to read the central directory";
        return nullptr;
    }

    // Walk the central directory once, keeping the manifest candidates.
    std::vector<ZipEntry> entries;
    entries.reserve(entryCount);
    int rootManifest = -1;
    int nestedManifest = -1;
    bool hasOldManifest = false;
    size_t pos = 0;
    for (uint16_t i = 0; i < entryCount && pos + 46 <= cd.size(); ++i) {
        if (readU32(cd.data() + pos) != kCentralSignature)
            break;
        ZipEntry e;
        e.flags = readU16(cd.data() + pos + 8);
        e.method = readU16(cd.data() + pos + 10);
        e.compressedSize = readU32(cd.data() + pos + 20);
        e.uncompressedSize = readU32(cd.data() + pos + 24);
        uint16_t nameLen = readU16(cd.data() + pos + 28);
        uint16_t extraLen = readU16(cd.data() + pos + 30);
        uint16_t commentLen = readU16(cd.data() + pos + 32);
        e.localOffset = readU32(cd.data() + pos + 42);
        if (pos + 46 + nameLen > cd.size())
            break;
        e.name.assign(reinterpret_cast<const char*>(cd.data() + pos + 46), nameLen);
        pos += 46 + (size_t)nameLen + extraLen + commentLen;

        if (e.name == "manifest.json")
            rootManifest = (int)entries.size();
        else if (e.name == "pack_manifest.json")
            hasOldManifest = true;
        else if (e.name.size() > 14 &&
                 e.name.compare(e.name.size() - 14, 14, "/manifest.json") == 0 &&
                 (nestedManifest < 0 || e.name.size() < entries[nestedManifest].name.size()))
            nestedManifest = (int)entries.size();
        entries.push_back(std::move(e));
    }

    const ZipEntry* manifest =
        rootManifest >= 0 ? &entries[rootManifest]
                          : (nestedManifest >= 0 ? &entries[nestedManifest] : nullptr);
    if (!manifest) {
        err = hasOldManifest
                  ? "unsupported old pack format (pack_manifest.json)"
                  : "manifest.json not found in the archive root";
        return nullptr;
    }
    if ((manifest->flags & 1) != 0) {
        err = "manifest entry is encrypted";
        return nullptr;
    }
    if (manifest->uncompressedSize == 0 ||
        manifest->uncompressedSize > kMaxManifestBytes) {
        err = "manifest.json has an implausible size";
        return nullptr;
    }

    // Resolve the entry's data offset through the LOCAL header: its name
    // and extra lengths are the ones the on-disk layout follows.
    std::vector<uint8_t> localHeader;
    if (!readFileAt(in, manifest->localOffset, 30, localHeader) ||
        readU32(localHeader.data()) != kLocalSignature) {
        err = "corrupted archive entry";
        return nullptr;
    }
    uint64_t dataOffset = manifest->localOffset + 30 + readU16(localHeader.data() + 26) +
                          readU16(localHeader.data() + 28);

    std::vector<uint8_t> compressed;
    if (!readFileAt(in, dataOffset, manifest->compressedSize, compressed)) {
        err = "failed to read manifest.json";
        return nullptr;
    }
    std::vector<uint8_t> manifestData(manifest->uncompressedSize);
    if (manifest->method == 0) {
        if (compressed.size() != manifestData.size()) {
            err = "corrupted archive entry";
            return nullptr;
        }
        manifestData = std::move(compressed);
    } else if (manifest->method == 8) {
        if (!inflateRaw(compressed, manifestData)) {
            err = "failed to inflate manifest.json";
            return nullptr;
        }
    } else {
        err = "unsupported manifest compression method";
        return nullptr;
    }

    JsonParser parser(std::string(manifestData.begin(), manifestData.end()));
    JsonValue root;
    std::string parseErr;
    if (!parser.parseRoot(root, parseErr) || root.type != JsonValue::Type::Object) {
        err = "failed to parse manifest.json: " +
              (parseErr.empty() ? "root is not an object" : parseErr);
        return nullptr;
    }

    auto pack = std::shared_ptr<ResourcePack>(new ResourcePack());
    std::string name;
    std::string uuid;
    if (!extractManifestFields(root, name, uuid, pack->version_)) {
        err = "manifest.json is missing required fields";
        return nullptr;
    }

    pack->path_ = path;
    pack->name_ = std::move(name);
    pack->pack_id_ = std::move(uuid);
    pack->size_bytes_ = (int64_t)fileSize;
    if (!utils::Sha256::digestFile(path, pack->sha256_)) {
        err = "failed to hash the archive";
        return nullptr;
    }
    return pack;
}

std::vector<uint8_t> ResourcePack::readChunk(int64_t start, size_t length) const {
    if (start < 0 || start >= size_bytes_ || length == 0)
        return {};

    size_t want = (size_t)std::min<int64_t>((int64_t)length, size_bytes_ - start);
    std::vector<uint8_t> out(want);

    std::ifstream in(path_, std::ios::binary);
    if (!in)
        return {};
    in.seekg((std::streamoff)start);
    in.read(reinterpret_cast<char*>(out.data()), (std::streamsize)want);
    if ((size_t)in.gcount() != want)
        return {};
    return out;
}

} // namespace cursestone::resourcepacks
