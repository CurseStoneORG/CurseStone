# Contributing to CurseStone

Thank you for your interest in CurseStone. This document explains how the project is organized, which conventions every change follows, and how to get your work merged.

The project-wide experimental/production policy for AI coding agents lives in the root `AGENTS.md`.

**Contents**

1. [Ways to contribute](#1-ways-to-contribute)
2. [Setting up](#2-setting-up)
3. [Architecture at a glance](#3-architecture-at-a-glance)
4. [Public Plugin API Compatibility Rules](#4-public-plugin-api-compatibility-rules)
5. [Protocol notes](#5-protocol-notes)
6. [Where things go](#6-where-things-go)
7. [Testing your change](#7-testing-your-change)
8. [Commits and pull requests](#8-commits-and-pull-requests)
9. [Reporting bugs](#9-reporting-bugs)
10. [Plugins](#10-plugins)
11. [License](#11-license)

---

## 1. Ways to contribute

Contributions

Contributions should focus on improving the software's functionality, reliability, maintainability, and overall quality.

Common contributions include:

- Reporting bugs with clear reproduction steps.
- Fixing bugs and implementing missing functionality.
- Improving performance, stability, and resource efficiency.
- Refactoring code when there is a clear technical benefit.
- Improving existing tests and verification coverage.

For substantial changes, discuss the proposed approach before implementation to ensure it aligns with the project's architecture and goals.

Keep contributions focused, technically justified, and consistent with existing project conventions.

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

   Presets `linux-debug`, `linux-release` and `android-arm64` are available in `CMakePresets.json`. If you do not have CMake, `./build_local.sh` compiles with the same sources and flags.
4. Create a branch for your work:

   ```bash
   git checkout -b fix/short-description
   ```

---

## 3. Architecture at a glance
CurseStone is a cross-platform Minectaft: PocketEdition server software project primarily developed in C++. Its build system may include other languages when required by third-party dependencies or supporting components.

Development Conventions

- Keep server code within the "cursestone" namespace and its appropriate sub-namespaces.
- Follow the project's established memory ownership and resource management conventions.
- Follow existing error-handling practices. Avoid introducing exceptions or alternative error-handling mechanisms unless explicitly justified by the architecture.
- Keep headers self-contained. Use appropriate include guards and forward declarations to minimize unnecessary dependencies.
- Respect thread-safety boundaries. Game state and shared mutable data must only be accessed according to the project's established threading and synchronization rules.
- Use existing scheduling and asynchronous execution abstractions instead of creating independent threading mechanisms.
- Keep platform-specific implementations isolated through appropriate abstractions and build configurations.
- Ensure changes remain compatible with all platforms supported by the project.
- Follow existing registration mechanisms when introducing components that require registration, such as blocks, items, commands, packets, or events.
- Prefer existing project conventions and abstractions over unnecessary alternative implementations.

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
8. All changes must be tested against the portable SDK build (the clean-room
   `sdk/build.sh` / `sdk/build.ps1` builders).
9. Existing plugins should continue compiling and functioning unless a
   breaking API change is explicitly justified and documented.
10. A header change — even a comment — moves the ABI hash. If a change
    affects ABI compatibility, say so explicitly in the commit and the
    pull request; plugins built with the previous SDK will refuse to
    load (E1010) until rebuilt.

---

### General

- Types are `PascalCase`, methods are `camelCase`, data members end with `_` (`dataPath_`, `running_`), protocol constants are `UPPER_SNAKE`.
- Match the style of the file you are editing. Do not reformat code you are not changing.
- Do not add a new dependency without discussing it in an issue first.
- Do not leave debugging output, commented-out code or unrelated changes in your pull request.

### Comments and documentation

- Comments and Doxygen documentation follow `AGENTS.md`: American English, concise and technically accurate, Doxygen for public/protected declarations, no debugging diaries or decorative separators, and no invented behavior.
- Public and protected classes, functions, enumerations and macros get Doxygen comments (`@brief`, `@param`, `@return`, `@note`, `@warning`); trivial overrides reuse inherited documentation.
- Preserve invariants, protocol details, threading/ownership requirements, and compatibility notes when editing comments.
- API documentation is generated with `doxygen Doxyfile` (output in `build/docs/html/`, git-ignored). Missing-doc warnings are non-fatal.

---

## 5. Protocol notes

Protocol and Compatibility

- Preserve existing protocol formats and serialization behavior unless the task explicitly requires a protocol change.
- Respect the existing data types, coordinate systems, units, and representation conventions used by the protocol.
- Do not assume internal representations are identical to their wire formats.
- Verify protocol-related assumptions against the current implementation before making changes.
- Treat protocol and compatibility changes as deliberate changes that require explicit justification and clear communication in the pull request.
- Never introduce protocol changes as unintended side effects of unrelated fixes or refactoring.

---

## 6. Where things go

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

---

## 7. Testing your change

Verify your change by building the project and exercising the affected behavior on a running server.

Before you open a pull request, make sure that:

- [ ] the project builds from a clean directory with no new warnings,
- [ ] the server starts, accepts a client and shuts down cleanly with `/stop`,
- [ ] the behavior you changed works in game,

For performance problems or disconnects, `/workbench start` followed by `/workbench report` gives you TPS, tick timing, packet logs and RakNet counters to attach to your pull request.

---

## 8. Commits and pull requests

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

## 9. Reporting bugs

Open an issue and include:

- the CurseStone version (run `/version`) and your platform,
- exact steps to reproduce the problem,
- what you expected and what happened instead,
- the relevant log output,
- a `/workbench report` for performance issues or disconnects,
- the crash dump, if the server crashed.

If you find a security problem, do not post it publicly: contact the maintainers privately instead.

---

## 10. Plugins

CurseStone supports two plugin load types: **Lua plugins** (a folder with `plugin.yml`) and **native C++ plugins** (class-based SDK libraries built against the installed `cursestone::sdk` package). Minimal example sources ship with the SDK ([`sdk/examples/`](sdk/examples/)).

---

## 11. License

CurseStone is licensed under **LGPL-3.0-or-later**. By submitting a contribution you agree that it is released under the same license.
