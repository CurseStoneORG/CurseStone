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
// CompoundTag — ordered map of name→tag. The most common NBT container:
// every chunk's "Level" root, every block entity, every player.dat file
// is a CompoundTag.
#pragma once
#include "cursestone/CsExport.h"

#include <string>
#include <vector>

#include "Tag.h"

namespace cursestone::nbt {

struct CS_API CompoundEntry {
    CompoundEntry(std::string n, Tag* t) : name(std::move(n)), tag(t) {}
    std::string name;
    Tag* tag; // owned
};

// MSVC wants the export attribute on the FIRST declaration of a function: a
// plain declaration followed by a CS_API one is C2375 "redefinition;
// different linkage", and the friend declarations inside CompoundTag below
// cannot portably carry it. So the four friends are declared (and exported)
// here, before the class; the lines inside the class just name them, and the
// documented declarations further down are plain redeclarations.
CS_API bool set(Tag* c, const char* name, Tag* child);
CS_API bool set_moved(Tag* c, std::string&& name, Tag* child);
CS_API const Tag*get(const Tag* c, const char* name);
CS_API bool remove(Tag* c, const char* name);

class CS_API CompoundTag : public Tag {
  public:
    explicit CompoundTag(const char* name = nullptr) : Tag(TAG_COMPOUND) {
        if (name)
            this->name = name;
    }
    ~CompoundTag() override;

    std::vector<CompoundEntry> entries; // insertion order preserved (wire format)

    void write_payload(mcp_bstream_t* s, bool le) const override;

  private:
    // Lookup accelerator for big compounds. Open addressing over the entry
    // names: one slot array mapping name hash -> entry position (+1, 0 =
    // empty). No key storage; a probe verifies the probed entry's name, so
    // nothing is duplicated and reallocating `entries` cannot stale the
    // index. Built when the compound reaches kIndexMinEntries and kept in
    // sync eagerly by the mutating friends, so get() stays read-only.
    static constexpr size_t kIndexMinEntries = 8;
    std::vector<uint32_t> index_slots_;

    size_t index_find(const char* name, uint32_t hash) const;
    void index_insert(size_t pos);
    void index_rebuild();
    bool insert_or_replace(std::string&& name, Tag* child);

    friend bool set(Tag* c, const char* name, Tag* child);
    friend bool set_moved(Tag* c, std::string&& name, Tag* child);
    friend const Tag* get(const Tag* c, const char* name);
    friend bool remove(Tag* c, const char* name);
};

// The compound/list operations below all tolerate a missing or
// wrongly-typed `c` so callers can chain lookups without null checks.

// Insert or replace a child. The compound takes ownership of `child`
// on success; on failure the caller keeps ownership.
CS_API bool set(Tag* c, const char* name, Tag* child);

// Insert or replace a child, moving `name` into the entry instead of
// copying it (parse fast path: the parser already holds the name in a
// local string). Same ownership rules as set().
CS_API bool set_moved(Tag* c, std::string&& name, Tag* child);

// Convenience setters for primitives.
CS_API bool set_byte(Tag* c, const char* name, int8_t v);
CS_API bool set_short(Tag* c, const char* name, int16_t v);
CS_API bool set_int(Tag* c, const char* name, int32_t v);
CS_API bool set_long(Tag* c, const char* name, int64_t v);
CS_API bool set_float(Tag* c, const char* name, float v);
CS_API bool set_double(Tag* c, const char* name, double v);
CS_API bool set_string(Tag* c, const char* name, const char* v);

// Lookup. Returns nullptr if missing.
CS_API const Tag*get(const Tag* c, const char* name);

// Convenience getters (default if missing or wrong type).
CS_API int8_t get_byte(const Tag* c, const char* name, int8_t def);
CS_API int16_t get_short(const Tag* c, const char* name, int16_t def);
CS_API int32_t get_int(const Tag* c, const char* name, int32_t def);
CS_API int64_t get_long(const Tag* c, const char* name, int64_t def);
CS_API float get_float(const Tag* c, const char* name, float def);
CS_API double get_double(const Tag* c, const char* name, double def);

// Never returns nullptr: an empty stored value wins over the default,
// and almost every caller feeds the result straight into a std::string
// (std::string(nullptr) is undefined behaviour).
CS_API const char*get_string(const Tag* c, const char* name, const char* def);

// Returns the named child when it is itself a compound (nullptr otherwise).
CS_API const Tag*get_compound(const Tag* c, const char* name);

CS_API bool contains(const Tag* c, const char* name);

// Remove `name` and destroy its tag. Returns true when something was
// actually removed (so a caller can use it as a conditional rewrite
// without knowing whether the key was there). The order of the
// remaining entries is preserved.
CS_API bool remove(Tag* c, const char* name);

} // namespace cursestone::nbt
