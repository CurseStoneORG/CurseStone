# Contributing to CurseStone

Thank you for your interest in CurseStone. This document explains how the project is organized, which conventions every change follows, and how to get your work merged.

The project-wide experimental/production policy (experimental code markers, `docs/experimental/`, compatibility rules, versioning and release restrictions) lives in the root `AGENTS.md`; the specialized rules in `.claude/rules/` complement it.

**Contents**

1. [Ways to contribute](#1-ways-to-contribute)
2. [Setting up](#2-setting-up)
3. [Architecture at a glance](#3-architecture-at-a-glance)
4. [Public Plugin API Compatibility Rules](#4-public-plugin-api-compatibility-rules)
5. [Naming and style](#5-naming-and-style)
6. [Protocol 84 notes](#6-protocol-84-notes)
7. [Where things go](#7-where-things-go)
8. [Testing your change](#8-testing-your-change)
9. [Commits and pull requests](#9-commits-and-pull-requests)
10. [Reporting bugs](#10-reporting-bugs)
11. [Plugins](#11-plugins)
12. [License](#12-license)

---

## 1. Ways to contribute

- **Report a bug** with a clear way to reproduce it.
- **Fix a bug** or **implement a missing feature** of MCPE 0.15.x (protocol 84).
- **Improve performance or stability**, ideally with numbers from `/workbench`.
- **Improve documentation**, including this file and the README.
- **Add checks** to `tools/` that protect behavior you care about.

For anything larger than a small fix, open an issue first so the approach can be agreed before you invest time.

---

## 2. Setting up

1. Fork the repository and clone your fork.
2. Install the dependencies listed in the README (CMake 3.20+, a C++20 compiler — GCC 12+, Clang or MSVC —, zlib, LevelDB). Lua 5.4 is bundled in `third_party/lua`.
3. Build in debug mode:

   ```bash
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
   cmake --build build --parallel
   ./build/CurseStone
   ```

   Presets `linux-debug`, `linux-release` and `android-arm64` are available in `CMakePresets.json`. If you do not have CMake, `./build_local.sh` compiles with the same sources and flags. The full build guide is in [docs/BUILDING.md](docs/BUILDING.md).
4. Create a branch for your work:

   ```bash
   git checkout -b fix/short-description
   ```

---

## 3. Architecture at a glance

CurseStone is a **single C++20 codebase** targeting MCPE 0.15.x (protocol 84). There are no first-party sources in any other language; the C language stays enabled in the build only for the vendored Lua 5.4 in `third_party/`.

Conventions that keep the tree consistent:

- All server code lives in the `cursestone` namespace and its sub-namespaces.
- Ownership is expressed with `std::unique_ptr` / `std::shared_ptr`; errors are return values plus logging through `utils::MainLogger`, not exceptions.
- Headers are self-contained and guarded with `#pragma once`. Do not pull heavy headers into other headers; forward-declare instead.
- Game state is mutated on the main tick thread only. Off-thread work goes through `ServerScheduler` / `AsyncPool`, and threads hand data over instead of sharing mutable state.
- Code must build on Linux, macOS, Windows and Android. Keep platform-specific code in `cmake/` or inside clearly guarded blocks; do not scatter `#ifdef` branches through gameplay code.
- A new block, item, command, packet or event does nothing until it is registered — see section 7.

---

## 4. Public Plugin API Compatibility Rules

These rules are **mandatory** for every change that touches the plugin
surface. The external native C++ plugin SDK — `cs::Plugin`, `CS_PLUGIN`,
`cursestone::Command`, `cursestone::event::EventManager`,
`cursestone::Player`, `cursestone::World` and everything else plugins can
compile against — depends on them, and the E1010 ABI-hash check rejects
plugins stamped against a different header set.

1. `include/cursestone/` contains the public plugin API headers (the
   facades, plus the `<cursestone/core/...>` real-class mirror installed
   from `src/`). These headers must remain stable and
   backward-compatible whenever possible.
2. Do not modify public API headers just to implement an internal engine
   fix.
3. Changes to `include/cursestone/` (and to any `src/` header — both
   trees feed the ABI hash) are allowed only when genuinely necessary
   for a plugin API feature, missing public functionality, or an
   unavoidable compatibility correction.
4. Before modifying public headers, investigate whether the requirement
   can be solved internally without changing the public API — file-local
   helpers, new `.cpp` code, a new internal subsystem.
5. If a public header change is necessary:
   - Explain why an internal implementation change is insufficient.
   - Minimize the public API changes.
   - Preserve existing method signatures and behavior whenever possible.
   - Avoid breaking existing plugins.
   - Update the relevant API documentation and examples.
   - Verify the portable SDK still builds.
   - Document any ABI/API compatibility implications.
6. Internal implementation changes should preferably remain inside
   `src/*.cpp` and other non-public engine implementation files.
7. Never change the public API merely to make an internal implementation
   easier.
8. All changes must be tested against the portable SDK build (see
   [docs/plugin-api/native-sdk.md](docs/plugin-api/native-sdk.md));
   `tools/portable_sdk_check.sh` is the gate.
9. Existing plugins should continue compiling and functioning unless a
   breaking API change is explicitly justified and documented.
10. A header change — even a comment — moves the ABI hash. If a change
    affects ABI compatibility, say so explicitly in the commit and the
    pull request; plugins built with the previous SDK will refuse to
    load (E1010) until rebuilt.

---

## 5. Naming and style

### Items and blocks

| Pattern | Example | |
|---|---|---|
| `Item` + Material + Noun, PascalCase | `ItemDiamondPickaxe` | ✅ |
| `Item` + Material + NOUN in capitals | `ItemDiamondPICKAXE` | ❌ |
| `Block` + Adjective + Noun | `BlockRedstoneOre` | ✅ |

### General

- Types are `PascalCase`, methods are `camelCase`, data members end with `_` (`dataPath_`, `running_`), protocol constants are `UPPER_SNAKE`.
- Match the style of the file you are editing. Do not reformat code you are not changing.
- Do not add a new dependency without discussing it in an issue first.
- Do not leave debugging output, commented-out code or unrelated changes in your pull request.

### Comments and documentation

- Comments and Doxygen documentation follow [docs/STYLE_COMMENTS.md](docs/STYLE_COMMENTS.md): American English, concise and technically accurate, Doxygen for public/protected declarations, no debugging diaries or decorative separators, and no invented behavior.
- Public and protected classes, functions, enumerations and macros get Doxygen comments (`@brief`, `@param`, `@return`, `@note`, `@warning`); trivial overrides reuse inherited documentation.
- Preserve invariants, protocol details, threading/ownership requirements, and compatibility notes when editing comments.
- Two read-only helpers support review:

  ```bash
  python3 tools/comment_inventory.py src/<dir> --csv build/inventory.csv
  python3 tools/lint_comments.py src/<dir>
  ```

- API documentation is generated with `doxygen Doxyfile` (output in `build/docs/html/`, git-ignored). Missing-doc warnings are non-fatal.

---

## 6. Protocol 84 notes

- Block positions in packets are `int32_t` (**signed**), not unsigned.
- Entity positions are `float` on the wire and `double` internally.
- Chunk sections are 16×16×16 blocks.
- `Position` stores the **feet**; movement packets on the wire carry the **eye** position (eye height 1.62).

Keep wire formats unchanged unless your change is explicitly a protocol change, and call it out in the pull request.

---

## 7. Where things go

| You are adding | Put it in |
|---|---|
| A block | `src/block/` |
| An item or enchantment | `src/item/` |
| A block entity (chest, furnace, sign...) | `src/tile/` |
| A built-in command | `src/command/defaults/`, then register it in `src/command/Defaults.cpp` |
| A packet | `src/network/protocol/` |
| Terrain, biome, noise or populator logic | `src/world/generator/` |
| A world storage format | `src/world/format/` |
| An event | `src/event/` |
| A Lua or native plugin API surface | `src/plugin/` |
| A standalone check or benchmark | `tools/` |

---

## 8. Testing your change

`tools/` contains standalone check programs (`*_check.cpp`), Python end-to-end checks that talk to a running server, fuzzing helpers and benchmarks. If a check exists for the area you changed, run it. If none exists, consider adding one.

Before you open a pull request, make sure that:

- [ ] the project builds from a clean directory with no new warnings,
- [ ] the server starts, accepts a client and shuts down cleanly with `/stop`,
- [ ] the behavior you changed works in game,
- [ ] existing relevant checks in `tools/` still pass.

For performance problems or disconnects, `/workbench start` followed by `/workbench report` gives you TPS, tick timing, packet logs and RakNet counters to attach to your pull request.

---

## 9. Commits and pull requests

**Commits**

- One logical change per commit.
- Write the subject in the imperative mood, up to about 72 characters: `Fix chunk unload crash on leveldb worlds`.
- Use the body to explain *why*, not just *what*.

**Pull requests**

1. Keep each pull request focused on a single topic.
2. Describe what changed, why, and how you tested it.
3. Call out anything that changes the wire protocol, the world format or the config files.
4. Link the related issue, if there is one.
5. Respond to review comments by pushing new commits; the maintainers may ask you to squash at the end.

---

## 10. Reporting bugs

Open an issue and include:

- the CurseStone version (run `/version`) and your platform,
- exact steps to reproduce the problem,
- what you expected and what happened instead,
- the relevant log output,
- a `/workbench report` for performance issues or disconnects,
- the crash dump, if the server crashed.

If you find a security problem, do not post it publicly: contact the maintainers privately instead.

---

## 11. Plugins

CurseStone supports two plugin load types: **Lua plugins** (a folder with `plugin.yml`) and **native C++ plugins** (class-based SDK libraries built against the installed `cursestone::sdk` package). The full API reference and build instructions live in [docs/PLUGINS.md](docs/PLUGINS.md) and [docs/plugin-api/native-sdk.md](docs/plugin-api/native-sdk.md); working examples are [`plugins/SpawnProtection/`](plugins/SpawnProtection/) (Lua) and [`plugins/HelloCpp/`](plugins/HelloCpp/) + [`plugins/NpcDemo/`](plugins/NpcDemo/) (C++).

---

## 12. License

CurseStone is licensed under **LGPL-3.0-or-later**. By submitting a contribution you agree that it is released under the same license.
