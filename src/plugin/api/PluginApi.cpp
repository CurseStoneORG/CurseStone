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

// PluginApi — implementation of the cs:: plugin-facing service classes
// (Logger, Config) that include/cursestone/Plugin.h only declares. Kept
// in the core so plugins link these against libcursestone-sdk and never
// depend on the logger or YAML internals themselves.
#include "cursestone/Config.h"
#include "cursestone/Logger.h"
#include "cursestone/Plugin.h"
#include "utils/MainLogger.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdarg>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

namespace cs {

// ---- Logger ----

namespace {

cursestone::utils::MainLogger& logSink() {
    return cursestone::utils::MainLogger::get();
}

// vsnprintf into a heap buffer; a malformed format string is rendered
// as-is (never crashes, mirrors the C ABI log group's contract).
std::string vformat(const char* fmt, va_list ap) {
    va_list copy;
    va_copy(copy, ap);
    int needed = vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    if (needed <= 0)
        return std::string(fmt ? fmt : "");
    std::string out;
    out.resize(static_cast<size_t>(needed) + 1);
    va_list copy2;
    va_copy(copy2, ap);
    vsnprintf(out.data(), out.size(), fmt, copy2);
    va_end(copy2);
    out.resize(static_cast<size_t>(needed));
    return out;
}

} // namespace

Logger::Logger(const char* prefix) : prefix_(prefix ? prefix : "") {}

Logger::~Logger() = default;

void Logger::vlog(int level, const char* fmt, va_list ap) const {
    std::string body = vformat(fmt, ap);
    // One prefix stamp: the plugin name makes every line attributable in
    // mixed logs, exactly like the legacy "[PluginName]" log group.
    std::string line = prefix_.empty() ? body : "[" + prefix_ + "] " + body;
    switch (level) {
        case 1:
            logSink().warn(line);
            break;
        case 2:
            logSink().error(line);
            break;
        case 3:
            logSink().debug(line);
            break;
        default:
            logSink().info(line);
            break;
    }
}

void Logger::info(const char* fmt, ...) const {
    va_list ap;
    va_start(ap, fmt);
    vlog(0, fmt, ap);
    va_end(ap);
}

void Logger::warn(const char* fmt, ...) const {
    va_list ap;
    va_start(ap, fmt);
    vlog(1, fmt, ap);
    va_end(ap);
}

void Logger::error(const char* fmt, ...) const {
    va_list ap;
    va_start(ap, fmt);
    vlog(2, fmt, ap);
    va_end(ap);
}

void Logger::debug(const char* fmt, ...) const {
    va_list ap;
    va_start(ap, fmt);
    vlog(3, fmt, ap);
    va_end(ap);
}

// ---- Config ----

namespace {

// Flat "key: value" reader for the plugin-owned config.yml: comments and
// blank lines skipped, surrounding quotes stripped from both sides.
// (Deliberately NOT the full MiniYaml path — a plugin config is a flat
// string map by contract, see include/cursestone/Config.h.)
std::string trimAscii(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string unquote(std::string s) {
    s = trimAscii(std::move(s));
    if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front())
        return s.substr(1, s.size() - 2);
    return s;
}

} // namespace

Config::Config(std::string path) : path_(std::move(path)) {
    reload();
}

bool Config::reload() {
    values_.clear();
    std::ifstream in(path_, std::ios::binary);
    if (!in)
        return false; // first run: no file yet, empty map is correct
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trimAscii(line);
        if (t.empty() || t.front() == '#' || t.front() == ';')
            continue;
        size_t sep = t.find(':');
        if (sep == std::string::npos)
            continue; // not a flat pair; tolerated, skipped
        std::string key = unquote(t.substr(0, sep));
        if (key.empty())
            continue;
        values_[key] = unquote(t.substr(sep + 1));
    }
    return true;
}

bool Config::save() const {
    // Sorted keys keep hand diffs stable between saves.
    std::vector<std::string> keys;
    keys.reserve(values_.size());
    for (const auto& [k, v] : values_)
        keys.push_back(k);
    std::sort(keys.begin(), keys.end());

    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    for (const auto& k : keys) {
        const std::string& v = values_.at(k);
        bool needsQuotes = v.empty() || v.front() == ' ' || v.back() == ' ' ||
                           v.find(':') != std::string::npos || v.find('#') != std::string::npos;
        if (needsQuotes) {
            out << k << ": \"" << v << "\"\n";
        } else {
            out << k << ": " << v << "\n";
        }
    }
    return out.good();
}

std::string Config::get(const std::string& key, const std::string& def) const {
    auto it = values_.find(key);
    return it == values_.end() ? def : it->second;
}

int Config::getInt(const std::string& key, int def) const {
    auto it = values_.find(key);
    if (it == values_.end())
        return def;
    try {
        return std::stoi(it->second);
    } catch (...) {
        return def;
    }
}

bool Config::getBool(const std::string& key, bool def) const {
    auto it = values_.find(key);
    if (it == values_.end())
        return def;
    std::string low = it->second;
    for (char& c : low)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low == "true" || low == "1" || low == "on" || low == "yes")
        return true;
    if (low == "false" || low == "0" || low == "off" || low == "no")
        return false;
    return def;
}

double Config::getDouble(const std::string& key, double def) const {
    auto it = values_.find(key);
    if (it == values_.end())
        return def;
    try {
        return std::stod(it->second);
    } catch (...) {
        return def;
    }
}

void Config::set(const std::string& key, const std::string& value) {
    values_[key] = value;
}

void Config::setInt(const std::string& key, int value) {
    values_[key] = std::to_string(value);
}

void Config::setBool(const std::string& key, bool value) {
    values_[key] = value ? "true" : "false";
}

void Config::setDouble(const std::string& key, double value) {
    // "%g": shortest round-trippable-enough plain form for a flat config.
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%g", value);
    values_[key] = buf;
}

bool Config::has(const std::string& key) const {
    return values_.count(key) != 0;
}

void Config::remove(const std::string& key) {
    values_.erase(key);
}

// ---- Plugin ----

Plugin::~Plugin() = default;

} // namespace cs
