/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| |  | |__| | (_) |  __/\__ \ |_| | |  __/
 \____/\__,_|_|  \__,_|\___/|_|  \___/\__,_|_| |___/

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
// DevToolsCS — the source-loader prototype (pmmp-DevTools style).
//
// Workflow (single-file plugins, one .cpp per plugin):
//   data_pl/DevToolsCS/src/HelloDev.cpp   <- edit freely
//   /devtools build                       <- compiles with the HOST
//                                            toolchain (clang++/g++) into
//                                            data_pl/DevToolsCS/cache/, and
//                                            installs the .so into plugins/
//   /plugins reload                       <- the server loads it
//
// EXPERIMENTAL CODE: in full development
//
// Scope of this prototype (see docs/experimental/DevToolsCS.md):
//   * POSIX hosts only (Linux/macOS/Termux): it shells out to the
//     toolchain found in PATH (CS_DEVTOOLS_CXX overrides), so no compiler
//     ships inside the server.
//   * The SDK headers must sit next to the server: it auto-detects
//     ./sdk/include (portable SDK folder) or ./include (installed SDK).
//   * Reload is deliberately NOT automatic: the loader runs INSIDE this
//     plugin, so calling PluginManager::reloadAll from here would dlclose
//     this plugin mid-stack. The operator runs /plugins reload (the
//     production design moves the load into a core console command, which
//     has no plugin frame on the stack).
//
// Markers (greppable):
//   [DevToolsCS] sdk: <path>
//   [DevToolsCS] compiler: <cxx>
//   [DevToolsCS] build <Name>: OK|FAIL (detail)
//   [DevToolsCS] installed <Name>.so -> plugins/
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"

#include "cursestone/core/command/Command.h"
#include "cursestone/core/command/CommandSender.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#if defined(_WIN32)
// The Windows build needs MSVC cl.exe and a very different environment
// setup; out of scope for this prototype.
#error "DevToolsCS prototype targets POSIX hosts only (see docs/experimental/DevToolsCS.md)"
#endif

namespace {

namespace fs = std::filesystem;

class DevToolsCsPlugin : public cs::Plugin {
  public:
    bool onEnable() override {
        sdk_root_ = detectSdk();
        cxx_ = detectCompiler();
        getLogger().info("[DevToolsCS] sdk: %s", sdk_root_.c_str());
        getLogger().info("[DevToolsCS] compiler: %s", cxx_.c_str());
        fs::create_directories(srcDir());
        fs::create_directories(cacheDir());

        class DevCommand : public cursestone::Command {
          public:
            explicit DevCommand(DevToolsCsPlugin* owner)
                : Command("devtools", "compile plugins from source (DevToolsCS)",
                          "/devtools build|status"), owner_(owner) {}
            bool execute(cursestone::CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) override {
                if (args.empty() || args[0] == "status")
                    owner_->status(sender);
                else if (args[0] == "build")
                    owner_->buildAll(sender);
                else
                    sender->sendMessage("usage: /devtools build|status");
                return true;
            }

          private:
            DevToolsCsPlugin* owner_;
        };
        cs::registries::registerCommand(this, std::make_unique<DevCommand>(this));
        return true;
    }

    void onDisable() override {
        getLogger().info("[DevToolsCS] disabled");
    }

  private:
    // Auto-detects the SDK folder: the portable SDK layout next to the
    // server binary first, then an installed-prefix layout.
    std::string detectSdk() {
        for (const char* cand : {"sdk", "include"}) {
            std::error_code ec;
            if (fs::exists(fs::path(cand) / "include" / "cursestone" / "Plugin.h", ec))
                return cand;
            if (std::string(cand) == "include" &&
                fs::exists(fs::path(cand) / "cursestone" / "Plugin.h", ec))
                return ".";
        }
        return "(not found - point CS_SDK at the SDK folder)";
    }

    // The first toolchain in PATH (CS_DEVTOOLS_CXX wins). One system()
    // probe, no fork duplication.
    std::string detectCompiler() {
        if (const char* env = std::getenv("CS_DEVTOOLS_CXX"); env && *env)
            return env;
        for (const char* c : {"clang++", "g++", "c++"}) {
            std::string probe = std::string("command -v ") + c +
                                " >/dev/null 2>&1";
            if (std::system(probe.c_str()) == 0)
                return c;
        }
        return "(no compiler in PATH)";
    }

    std::string srcDir() const { return (fs::path(getDataFolder()) / "src").string(); }
    std::string cacheDir() const { return (fs::path(getDataFolder()) / "cache").string(); }

    void status(cursestone::CommandSender* sender) {
        sender->sendMessage("[DevToolsCS] sdk: " + sdk_root_);
        sender->sendMessage("[DevToolsCS] compiler: " + cxx_);
        std::error_code ec;
        int n = 0;
        for (const auto& e : fs::directory_iterator(srcDir(), ec)) {
            if (e.path().extension() == ".cpp") {
                ++n;
                sender->sendMessage("  source: " + e.path().filename().string());
            }
        }
        sender->sendMessage("[DevToolsCS] " + std::to_string(n) +
                            " source file(s) under " + srcDir());
    }

    // Builds every source whose .so is missing or older than the source
    // (mtime cache) and installs the fresh libraries into plugins/.
    void buildAll(cursestone::CommandSender* sender) {
        if (sdk_root_.rfind("(", 0) == 0 || cxx_.rfind("(", 0) == 0) {
            sender->sendMessage("[DevToolsCS] missing SDK headers or compiler - see /devtools status");
            return;
        }
        std::error_code ec;
        int okCount = 0, failCount = 0;
        for (const auto& e : fs::directory_iterator(srcDir(), ec)) {
            if (e.path().extension() != ".cpp")
                continue;
            const fs::path src = e.path();
            const std::string stem = src.stem().string();
            const fs::path out = fs::path(cacheDir()) / (stem + ".so");
            // mtime cache: skip sources whose build is up to date.
            std::error_code ec2;
            if (fs::exists(out, ec2) &&
                fs::last_write_time(out, ec2) >= fs::last_write_time(src, ec2)) {
                sender->sendMessage("[DevToolsCS] build " + stem + ": cached");
                continue;
            }
            const std::string inc = (fs::path(sdk_root_) / "include").string();
            const std::string core =
                (fs::path(inc) / "cursestone" / "core").string();
            // Same flags as sdk/build.sh: C++20, hidden visibility, PIC,
            // never linked against the server (the executable IS the
            // provider at dlopen time).
            const std::string cmd =
                cxx_ + " -std=c++20 -O2 -fPIC -shared -fvisibility=hidden" +
                " -I'" + inc + "' -I'" + core + "'" +
                " -o '" + out.string() + "' '" + src.string() + "' 2>&1";
            std::string logFile = (fs::path(cacheDir()) / (stem + ".log")).string();
            const int rc =
                std::system((cmd + " > '" + logFile + "'").c_str());
            if (rc == 0) {
                ++okCount;
                getLogger().info("[DevToolsCS] build %s: OK", stem.c_str());
                const fs::path target =
                    fs::path("plugins") / (stem + ".so");
                fs::create_directories("plugins", ec);
                fs::copy_file(out, target,
                              fs::copy_options::overwrite_existing, ec);
                if (!ec)
                    getLogger().info("[DevToolsCS] installed %s.so -> plugins/",
                                     stem.c_str());
                sender->sendMessage("[DevToolsCS] build " + stem + ": OK (installed)");
            } else {
                ++failCount;
                std::string tail = firstLines(logFile, 6);
                getLogger().warn("[DevToolsCS] build %s: FAIL\n%s", stem.c_str(),
                                 tail.c_str());
                sender->sendMessage("[DevToolsCS] build " + stem +
                                    ": FAIL (see server log)");
            }
        }
        sender->sendMessage("[DevToolsCS] done: " + std::to_string(okCount) +
                            " built, " + std::to_string(failCount) +
                            " failed. Run /plugins reload to load them.");
    }

    static std::string firstLines(const std::string& file, int n) {
        FILE* f = std::fopen(file.c_str(), "r");
        if (!f)
            return "(no compiler output)";
        std::string out;
        char buf[256];
        while (n-- > 0 && std::fgets(buf, sizeof(buf), f))
            out += buf;
        std::fclose(f);
        return out;
    }

    std::string sdk_root_;
    std::string cxx_;
};

} // namespace

CS_PLUGIN(DevToolsCsPlugin, "DevToolsCS", "0.1.0", "CurseStoneORG")
