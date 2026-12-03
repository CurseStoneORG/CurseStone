
# AGENTS.md

Development policy for AI coding agents working on CurseStone. It is the agent-facing counterpart of `CONTRIBUTING.md` (which addresses human contributors) and is self-contained: every rule an agent must follow is written here.

## 1. The Project

CurseStone is an open-source server software for **Minecraft: Pocket Edition**. It accepts network connections, manages game worlds, chunks, blocks, items, entities, inventories, redstone, mob AI, commands, permissions, and exposes an extension interface for plugins.

- **Languages:** Follow the languages and language standards established by the project. Third-party dependencies may use other languages.
- **Build system:** Use the existing build configuration and project scripts.
- **Platforms:** Maintain compatibility with all platforms supported by the project.
- **Dependencies:** Prefer existing dependencies. Do not introduce new runtime dependencies without a clear technical justification.
- **Plugins:** Respect the separation between core functionality and plugin extensions.
- **Protocol:** Preserve the existing Minecraft: Pocket Edition protocol implementation and compatibility unless a protocol change is explicitly required.
- **Experimental code:** Follow the project's distinction between experimental and stable functionality. Do not assume experimental components have the same compatibility guarantees as stable components.

## 2. Required Reading

Before making changes, inspect the relevant project files:

- Build configuration, build scripts, and platform-specific configuration.
- `CONTRIBUTING.md` for human contribution requirements and project conventions.
- Formatting and coding-standard configuration.
- Main application entry points and server initialization.
- Public SDK headers and plugin interfaces.
- Plugin manager and API registration mechanisms.
- Event system and event registration.
- Scheduler and asynchronous execution abstractions.
- Networking interfaces and protocol implementation.
- Headers and implementation files belonging to the subsystem being modified.
- The files being changed and their callers.

Only consult files that actually exist. Do not assume paths, APIs, or implementations without verifying them.

## 3. Commands

Use the project's existing build configuration and commands.

Before building or running the software:

- Identify the appropriate build system and configuration.
- Check available build targets and platform requirements.
- Prefer existing scripts and presets.
- Use the appropriate configuration for the target platform.
- Avoid introducing alternative build workflows unnecessarily.

Verify commands against the current repository before using or documenting them.

Available verification may include:

- Configuring and building the software.
- Running the server in a suitable environment.
- Checking startup and shutdown behavior.
- Exercising the functionality affected by a change.
- Building a plugin against the public SDK when its interfaces are modified.
- Running available automated checks.

Never claim that a command succeeded unless it was actually executed and verified.

## 4. Layout

Place new code in the appropriate existing subsystem.

Respect the responsibilities of the project's components, including:

- Core server initialization and lifecycle.
- Player management.
- Networking, transport, and protocol handling.
- Events and event dispatching.
- Entities and mob behavior.
- Blocks, items, tiles, and inventories.
- World management, storage, and generation.
- Plugin infrastructure and public SDK interfaces.
- Scheduling and asynchronous execution.
- Commands and permissions.
- Utilities, logging, and diagnostics.

Placement rules:

- New packets belong in the existing protocol implementation and must follow its registration mechanisms.
- New events belong in the appropriate event subsystem.
- New blocks and items must follow existing registration and registry patterns.
- Plugin-facing functionality must use the established plugin API boundaries.
- Shared helpers should belong in an appropriate existing utility or subsystem.
- Do not create duplicate implementations or place functionality in unrelated directories.

Always inspect neighboring files before deciding where new code belongs.

## 5. Hard Rules

Never violate these rules:

1. Do not introduce unrelated changes.
2. Do not perform unnecessary refactoring.
3. Do not add production behavior for a specific plugin or individual test scenario.
4. Do not introduce development-only dependencies into production.
5. Do not leave temporary code, debugging artifacts, or workarounds.
6. Do not modify public APIs or ABI unnecessarily.
7. Do not invent functionality or claim unsupported behavior.
8. Do not mix experimental and stable functionality.
9. Do not modify unrelated components without a technical justification.
10. Do not introduce unnecessary dependencies or parallel implementations.
11. Do not overwrite unrelated user changes.
12. Do not commit secrets, tokens, credentials, or sensitive configuration.
13. Do not introduce protocol changes as unintended side effects of unrelated fixes or refactoring.
14. Do not bypass existing architecture or compatibility requirements for convenience.

## 6. Architecture

Understand the existing architecture before modifying it.

### Core and Plugins

- The core owns the server's fundamental functionality and game behavior.
- Plugins extend functionality through established public interfaces.
- Keep internal implementation details separate from public plugin interfaces.
- Do not introduce plugin-specific workarounds into production.

When an external or internal plugin exposes a bug, investigate and fix the generic underlying cause. The solution must improve the software itself rather than introduce special behavior for that plugin.

### SDK and Public Interfaces

- Respect the established public SDK boundary.
- Avoid unnecessary changes to exported interfaces and ABI-sensitive structures.
- Follow existing mechanisms when introducing new public functionality.
- Consider compatibility implications before changing public interfaces.
- Keep plugin-facing functionality separate from internal implementation details.

### Events and Registration

- Follow existing event handling and dispatching mechanisms.
- Use established event priorities and cancellation mechanisms where applicable.
- Follow existing registration mechanisms for components that require registration.
- Do not assume that creating a component automatically makes it available to the server.

### Networking and Protocol

- Follow the existing networking architecture and transport abstractions.
- Preserve established protocol formats, serialization behavior, and compatibility.
- Respect existing data types, coordinate systems, units, and representation conventions.
- Do not assume internal data representations are identical to their wire formats.
- Validate incoming data before processing it.
- Keep packet handling separate from gameplay decisions where the architecture requires it.
- Treat protocol changes as deliberate changes requiring technical justification and clear communication.

### Threading and Scheduling

- Respect the project's thread ownership and synchronization rules.
- Game state and shared mutable data must only be accessed according to established threading rules.
- Use existing scheduling and asynchronous execution abstractions.
- Worker threads must not access main-thread-owned mutable state without appropriate synchronization.
- Transfer data between threads through established mechanisms.
- Avoid creating unmanaged threads or introducing unnecessary concurrency.
- Do not perform blocking operations on performance-sensitive threads.

## 7. Best Practices

- Follow the project's established naming and formatting conventions.
- Use modern language features appropriate to the project's configured standards.
- Prefer RAII and clear ownership of resources.
- Follow existing memory management and resource lifetime conventions.
- Handle errors explicitly using the project's established error-handling and logging practices.
- Do not silently swallow failures.
- Avoid unnecessary allocations and expensive operations in performance-sensitive code.
- Respect thread-safety requirements.
- Design APIs to be clear, minimal, and difficult to misuse.
- Avoid exposing internal implementation details through public interfaces.
- Reuse existing abstractions, registries, managers, and helpers.
- Keep functions focused and implementations maintainable.
- Prefer simple, understandable solutions over unnecessary complexity.
- Make the smallest complete change that correctly solves the task.
- Keep platform-specific implementations isolated through appropriate abstractions and build configurations.
- Ensure changes remain compatible with all platforms supported by the project.

## 8. Code Comments

All new or modified source code comments and Doxygen documentation must be written exclusively in English.

Comments must explain technical details, not development history.

### Appropriate Comments

Comments should explain:

- Non-obvious behavior.
- Important implementation decisions.
- Technical constraints and invariants.
- Protocol and compatibility requirements.
- Non-trivial algorithms.
- Threading assumptions.
- Reasons behind unintuitive implementations.

### Prohibited Comments

Never add comments that:

- Describe what the user requested.
- Explain that the AI fixed a bug.
- Narrate the development process.
- Mention commits or modifications.
- Repeat obvious code behavior.
- Add unnecessary explanations to straightforward implementations.

Examples of prohibited comments:

```cpp
// Fix: Packet was not being sent.

// Updated according to the user's request.

// Fixed the bug reported by the user.

// This function was modified by AI.
```

Do not use development annotations such as:

- `// fix:`
- `// updated:`
- `// changed:`
- `// modified by AI`

### Doxygen Requirements

New public API classes, functions, methods, and declarations must have appropriate Doxygen DocBlocks.

Use relevant tags where applicable:

- `@brief`
- `@param`
- `@return`
- `@throws`

Example:

```cpp
/**
 * @brief Changes the active world dimension.
 *
 * @param dimension The target dimension.
 * @return True if the transition was successfully initiated.
 */
bool changeDimension(int dimension);
```

The documentation must accurately describe the actual implementation.

Additional rules:

- Update DocBlocks when public declarations or behavior change.
- Document parameters and return values where applicable.
- Do not create empty, redundant, or meaningless DocBlocks.
- Do not document every trivial private implementation detail.
- Never mix English and Spanish in comments or DocBlocks.

## 9. Testing

- Verify changes using the build and testing capabilities available in the repository.
- Add appropriate regression coverage when the project provides a suitable testing mechanism.
- Keep testing-specific behavior separate from production functionality.
- Never introduce internal test-plugin compatibility exceptions into production.
- Do not add test fixtures or development-only behavior to production code.
- Exercise affected functionality whenever practical.
- Review changes for regressions and unintended side effects.
- Never claim that a test, build, or verification succeeded unless it was actually performed.
- Clearly report when verification was unavailable or incomplete.
- Do not invent test results or imply that unavailable testing infrastructure was used.

## 10. Security

- Treat all network, file, configuration, and plugin input as untrusted.
- Validate incoming data before processing it.
- Check boundaries, lengths, ranges, and resource limits.
- Follow safe memory and resource management practices.
- Respect permission and authorization checks.
- Avoid unsafe deserialization and unchecked memory access.
- Prevent resource exhaustion through appropriate limits.
- Never hardcode credentials, tokens, or secrets.
- Consider security implications when modifying authentication, networking, plugin loading, or file handling.
- Report suspected vulnerabilities responsibly to the maintainers.

## 11. Working Style

For every task:

1. Understand the user's request.
2. Inspect the relevant source code and architecture.
3. Identify the actual cause of the problem.
4. Determine the smallest complete solution.
5. Implement the change using existing project conventions.
6. Add or update Doxygen documentation when public APIs are introduced or modified.
7. Build and verify the affected functionality whenever possible.
8. Review the complete diff.
9. Remove temporary debugging code and unnecessary comments.
10. Report exactly what changed and which checks were performed.

Do not expand the scope of a task without technical justification.

### Commit Messages

All AI-generated commit messages must be written in English, concise, and technically descriptive.

Use the following prefixes:

| Prefix | Purpose |
|---|---|
| `feat:` | New stable functionality |
| `fix:` | Stable bug fixes |
| `improved:` | Improvements to existing stable functionality |
| `feat-experimental:` | New experimental functionality |
| `fix-experimental:` | Experimental bug fixes |
| `improved-experimental:` | Improvements to existing experimental functionality |

Examples:

```text
feat: Add player dimension synchronization
fix: Correct packet delivery during world transitions
improved: Optimize entity update scheduling
feat-experimental: Add experimental plugin lifecycle hooks
fix-experimental: Correct experimental event dispatching
improved-experimental: Improve experimental scheduler performance
```

Never use generic commit messages such as `update`, `changes`, or `bug fix`.

Never classify experimental changes as stable functionality.

### Language Policy

English is the exclusive language for newly written technical content, including:

- Source code comments.
- Doxygen DocBlocks.
- Commit messages.
- Technical identifiers and descriptions where appropriate.

Do not mix English and Spanish in source comments or technical content.
