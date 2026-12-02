# Experimental documentation

This directory documents CurseStone systems that are still in the
experimental phase: in active development and not yet accepted as
production. It exists so unfinished work is documented honestly —
identifiable, reachable and clearly separated from the official
documentation in `docs/`.

Nothing here is official API documentation. Anything in this directory may
change or disappear without notice while the system evolves.

## Policy

- The experimental/production distinction, the mandatory source marker
  (`// EXPERIMENTAL CODE: in full development`) and the promotion lifecycle
  are defined in the root `AGENTS.md` (sections 1–4).
- A system leaves this directory only through the documented lifecycle:
  markers removed, implementation finalized, official documentation
  rewritten to describe the real final architecture, and the experimental
  document deleted.
- Do not create filler documents. Each document below corresponds to a real
  experimental system in the tree, and each one states its status openly.

## Index

| Document | System | Source |
|---|---|---|
| [world-storage-leveldb.md](world-storage-leveldb.md) | The opt-in LevelDB world backend (self-contained DBEngine + provider + chunk codec) | `src/world/format/leveldb/` |
| [DevToolsCS.md](DevToolsCS.md) | The source-loader prototype: compile single-file plugins with the host toolchain and load them (pmmp-DevTools style) | `plugins/DevToolsCS/src/DevToolsCS.cpp` |

## Historical experimental work log

`docs/plugin-api/progress/progress.md` is the chronological work log of the
plugin-API and entity-engine development, including retired experimental
systems such as the specialized NPC storage. It is a historical record, not
current-state documentation: for current behavior read the official docs
and the code.
