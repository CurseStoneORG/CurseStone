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
// CurseStone | vgen — minimal NBT value shim.

#pragma once
#include "cursestone/CsExport.h"
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

namespace vgen {

class CS_API CompoundTag;
class CS_API ListTag;

class CS_API Tag {
public:
	virtual ~Tag() = default;
};

class CS_API IntArrayTag : public Tag {
public:
	std::vector<int> mValues;
	std::vector<int>& data = mValues;
	IntArrayTag() = default;
	IntArrayTag(std::vector<int> v) : mValues(std::move(v)) {}
};

class CS_API CompoundTag : public Tag {
public:
	std::string mName;
	CompoundTag() = default;
	explicit CompoundTag(const std::string& name) : mName(name) {}
	// The child maps hold unique_ptr, so a copy is never valid. MSVC
	// generates the exported implicit copy assignment of a dllexport class
	// and rejects the body it instantiates (C2280).
	CompoundTag(const CompoundTag&) = delete;
	CompoundTag& operator=(const CompoundTag&) = delete;
	CompoundTag(CompoundTag&&) = default;
	CompoundTag& operator=(CompoundTag&&) = default;
	bool contains(const std::string& k) const {
		return mInts.count(k) || mFloats.count(k) || mStrings.count(k) ||
		       mArrays.count(k) || mChildren.count(k) || mLists.count(k) ||
		       mOthers.count(k);
	}
	bool isEmpty() const {
		return mInts.empty() && mFloats.empty() && mStrings.empty() &&
		       mArrays.empty() && mChildren.empty() && mLists.empty() &&
		       mOthers.empty();
	}
	void putInt(const std::string& k, int v) { mInts[k] = v; }
	int getInt(const std::string& k, int def = 0) const {
		auto it = mInts.find(k);
		return it != mInts.end() ? it->second : def;
	}
	void putBoolean(const std::string& k, bool v) { mInts[k] = v ? 1 : 0; }
	bool getBoolean(const std::string& k, bool def = false) const {
		auto it = mInts.find(k);
		return it != mInts.end() ? it->second != 0 : def;
	}
	void putString(const std::string& k, const std::string& v) { mStrings[k] = v; }
	std::string getString(const std::string& k, const std::string& def = "") const {
		auto it = mStrings.find(k);
		return it != mStrings.end() ? it->second : def;
	}
	void putFloat(const std::string& k, float v) { mFloats[k] = v; }
	float getFloat(const std::string& k, float def = 0.0f) const {
		auto it = mFloats.find(k);
		return it != mFloats.end() ? it->second : def;
	}
	std::vector<int> getIntArray(const std::string& k) const {
		auto it = mArrays.find(k);
		return it != mArrays.end() ? it->second : std::vector<int>();
	}
	void putIntArray(const std::string& k, std::vector<int> v) { mArrays[k] = std::move(v); }
	void putCompound(const std::string& k, std::unique_ptr<CompoundTag> v) { mChildren[k] = std::move(v); }
	const CompoundTag* getCompound(const std::string& k) const {
		auto it = mChildren.find(k);
		return it != mChildren.end() ? it->second.get() : nullptr;
	}
	void put(const std::string& k, std::unique_ptr<ListTag> v) { mLists[k] = std::move(v); }
	template <typename T>
	void put(const std::string& k, std::unique_ptr<T> v) {
		mOthers[k].reset(v.release());
	}
	const ListTag* getList(const std::string& k) const {
		auto it = mLists.find(k);
		return it != mLists.end() ? it->second.get() : nullptr;
	}

private:
	std::unordered_map<std::string, int> mInts;
	std::unordered_map<std::string, float> mFloats;
	std::unordered_map<std::string, std::string> mStrings;
	std::unordered_map<std::string, std::vector<int>> mArrays;
	std::unordered_map<std::string, std::unique_ptr<CompoundTag>> mChildren;
	std::unordered_map<std::string, std::unique_ptr<ListTag>> mLists;
	std::unordered_map<std::string, std::unique_ptr<Tag>> mOthers;
};

class CS_API ListTag : public Tag {
public:
	// mTags holds unique_ptr, so a copy is never valid. MSVC generates the
	// exported implicit copy assignment of a dllexport class and rejects the
	// body it instantiates (C2280).
	ListTag() = default;
	ListTag(const ListTag&) = delete;
	ListTag& operator=(const ListTag&) = delete;
	ListTag(ListTag&&) = default;
	ListTag& operator=(ListTag&&) = default;

	std::vector<std::unique_ptr<Tag>> mTags;
	void add(std::unique_ptr<CompoundTag> t) { mTags.push_back(std::move(t)); }
	template <typename T>
	void add(std::unique_ptr<T> v) { mTags.emplace_back(v.release()); }
	size_t size() const { return mTags.size(); }
	const CompoundTag* get(int i) const {
		return static_cast<const CompoundTag*>(mTags[i].get());
	}
	const CompoundTag* getCompound(int i) const { return get(i); }
};

} // namespace vgen
