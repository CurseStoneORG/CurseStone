# AGENTS.md — CurseStone development policy

Central policy for every agent and contributor working in this repository.
Specialized rules live in `.claude/rules/` (architecture, coding standards,
compatibility, documentation, testing, extension points) and `CONTRIBUTING.md`
covers repository layout and naming. Where files overlap, the stricter rule
wins; this file defines the project-wide policy and owns the experimental /
production lifecycle.

## 1. Experimental code is not production code

Existence in Git is not publication. Code that was committed, built or used
by the development team is not automatically a published feature.

### What counts as experimental
- Prototypes and features in development.
- Temporary implementations and unpublished APIs.
- Internal development-team experiments and dev-only systems.
- Features being redesigned or slated for replacement.
- Unpublished data structures and persistence formats.

Experimental code does NOT need backward compatibility. Never assume it does.

### What counts as production
- Anything shipped in a published GitHub release (verify against the release
  tags and their trees, not memory).
- The published plugin API surface: the `CURSESTONE_API` generation external
  plugins build against, plus the documented SDK facade in
  `include/cursestone/`.

### Production compatibility rules
- Keep compatibility for features that were really published, when needed.
- Do NOT create legacy readers, legacy decoders, data migrators,
  compatibility adapters, fallback implementations or deprecated
  compatibility layers for experimental work.
- Before deleting anything that may affect production users, verify its
  publication status: inspect releases, tags, changelogs and published
  documentation. If the state is unclear, ask before removing.

### Development vs production separation
- Do not put dev-team-specific implementations into the production runtime.
- Internal tests, experiments and temporary implementations must not shape
  the final production architecture.

## 2. Experimental code marker

Whenever you implement or modify code that is still in active development
and NOT destined for the next production release, mark it with exactly:

    // EXPERIMENTAL CODE: in full development

Rules:
1. Only real experimental or unpublished functionality carries the marker.
2. Never mark stable, published code as experimental.
3. Mark the experimental section, not the whole file, when only a section
   is experimental.
4. Place the marker immediately before the class, function, implementation
   or block it describes.
5. When modifying experimental code, keep or update its marker.
6. Never remove the marker because the code compiles or passes tests.
7. Remove the marker only when the feature finished its experimental phase
   and was accepted as production code.
8. The marker never substitutes for proper documentation.

For C++ use the exact `//` comment above; other languages use their
equivalent comment syntax with the exact marker text. Doxygen comments on
experimental APIs must state their experimental status; never document an
experimental feature as a finished official API.

## 3. `docs/experimental/`

Systems still in the experimental phase are documented under
`docs/experimental/` (see its `README.md` for the index and rules). Each
important experimental system gets one document covering: purpose; current
architecture; current implementation; public/internal interfaces;
dependencies; limitations; what is already implemented; what is pending;
the expected final architecture; and the relevant design decisions. Every
document identifies itself as experimental. Never present an unfinished
design as official production documentation, and never create filler
documents.

## 4. Lifecycle: experimental to production

When an experimental feature is finished and accepted for production:
1. Remove the experimental code markers.
2. Review and finalize the implementation.
3. Compare the initial experimental design with the final implementation.
4. Compare the original documentation with the finished architecture.
5. Record what changed, was removed, added or redesigned.
6. Update the official documentation in `docs/`.
7. Move the final documentation out of `docs/experimental/`.
8. Delete obsolete experimental documentation.
9. Make sure the official documentation describes the REAL final
   implementation, not the original experimental design. Never copy
   experimental documents into the official tree — rewrite them.

## 5. Doxygen standards

Documentation comments follow Rule D in `.claude/rules/Rules.md` and
`docs/STYLE_COMMENTS.md`: every new public or protected class, struct,
enum, function, macro and non-obvious member is documented in English
(American) with `@brief` / `@param` / `@return` / `@note` / `@warning` as
applicable. Document ownership, lifetime, threading, error conditions and
invariants when relevant; never invent guarantees or redundant restatements.
Generate the API documentation with `doxygen Doxyfile` (HTML output under
`build/docs/html/`); Doxygen is an optional tool, never a required build
dependency.

## 6. Versioning

Three independent version axes — never conflate them:
- Project version: `project(CurseStone VERSION ...)` in `CMakeLists.txt`;
  derived metadata (the SDK package version file) follows `PROJECT_VERSION`.
- Plugin API generation: `CURSESTONE_API` (`src/CurseStone.h`,
  `include/cursestone/Version.h`) — the surface external plugins stamp as
  `api:` in their manifests; it moves only on API-generation changes (see
  `docs/plugin-api/versioning.md`).
- ABI hash: computed from the public SDK headers at build time; never
  hand-set.

Bump versions only when the task asks for it, and never silently. Changing
the project version never authorizes a release.

## 7. Release restrictions

Never publish without explicit authorization from the task: no GitHub
releases, no release tags, no uploaded binaries (SDK or server), no
published packages or generated documentation, no activation of release or
deployment workflows, no distribution configuration changes that publish
anything. Commit and push only on the branches and remotes the task
explicitly authorizes.

## 8. Architecture preservation

Preserve the production architecture: the generic entity persistence
(`MobChunkCodec` + the per-chunk entity lists), `entity::Human`, Bedrock
protocol-84 handling, binary-safe skin management and the plugin APIs.
Removal work targets experimental leftovers only, and searches the whole
repository — not just the obvious implementation files.

## 9. Testing and verification

Verify everything you claim. Build with the real build system
(`cmake -B build` + `cmake --build build`), run the targeted checks that
cover the changed paths (`tools/*_check.*` carry their own build recipes),
and never state a build, test or result you did not actually run. Do not
run the whole live-server harness unless asked; pick the necessary checks.
A symbol removal is verified by a repository-wide grep, not by memory.
