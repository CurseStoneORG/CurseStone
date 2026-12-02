# LevelDB world backend — EXPERIMENTAL

**Status: experimental, in full development.** The backend is marked in
source with `// EXPERIMENTAL CODE: in full development` (`LevelDB.h`,
`DBEngine.h`). This document describes its current state; it is not
official production documentation.

## Purpose

Support the Minecraft Pocket Edition native on-disk world format: worlds
written by the real 0.15.x device (and by PocketMine servers) open in
CurseStone, and worlds CurseStone writes are ordinary LevelDB files any
reader of the format understands. The backend is opt-in — Anvil (`.mca`)
remains the default (`world.format` in `cursestone.yml`).

## Current architecture

- `world/format/leveldb/LevelDB.{h,cpp}` — the `WorldProvider`
  implementation. It self-registers the `"leveldb"` name into
  `WorldProviderManager` at process start (`LevelDBRegistrar`), so world
  selection is per-world via `world.format: leveldb`; `Server` picks the
  `/db` working subdirectory for this format.
- `world/format/leveldb/DBEngine.{h,cpp}` — a self-contained, real-format
  LevelDB engine (no external library). It maintains the same file set the
  real device produces inside `<world>/db`: `CURRENT`, `LOCK`,
  `MANIFEST-<n>`, `<n>.log` (WAL) and `<n>.ldb` (SSTables). Durability
  contract (from `DBEngine.h`): every accepted batch is in the WAL before
  `put_batch()` returns; `flush()` rotates the WAL and swaps the manifest
  atomically; a full compaction merges tables when level-0 count crosses
  the trigger.
- `world/format/leveldb/LevelDBChunkCodec.{h,cpp}` — the chunk record
  codec over the legacy `"0"` / `"f"` / `"v"` / `"1"` / `"2"` record
  family, so real-device and PocketMine chunks decode.
- Table formats: reads accept real-device snappy tables and PocketMine
  zlib tables; writes emit zlib level-1 table blocks (valid everywhere).
- Threading mirrors the Anvil provider: the main tick thread snapshots the
  chunk and a single background worker transposes + batches it into the
  engine, so autosave never stalls a tick.

## Interfaces

All internal (not plugin-facing): `cursestone::world::format::leveldb::{LevelDB,
DBEngine}` behind the generic `WorldProvider` interface. Plugins and the
rest of the world code only ever see `WorldProviderManager`.

## Dependencies

None external. The engine is self-contained; the optional Google-LevelDB
CMake link and its `CURSESTONE_LEVELDB` build gate were removed as obsolete
scaffolding (the backend never included `<leveldb/db.h>`).

## Implemented

- Provider registration, per-world selection and the `/db` directory
  contract.
- Real-format engine: manifest, WAL, memtable flush (~4 MiB), SSTable
  writes, full compaction, `LOCK` handling.
- Chunk record read/write through the legacy record family.
- Snapshot + background-worker save pipeline.

## Pending / limitations

- Round-trip verification against real device worlds is UNVERIFIED: no
  automated check under `tools/` covers this backend, and CI builds do not
  exercise `world.format: leveldb`.
- Not enabled by default; nothing in production depends on it.
- `docs/plugin-api/versioning.md` and the release notes make no promises
  about this format yet.

## Expected final architecture

The shape is expected to stay (provider + engine + codec); promotion means:
markers removed, an automated round-trip check added under `tools/`,
interop verified against real device worlds, official documentation under
`docs/`, and this file deleted.

## Design decisions

- Self-contained engine instead of linking Google LevelDB: the vendored
  engine keeps the build dependency-free and controls the durability
  contract; the older external-library approach was retired.
- Legacy record family for chunk records: that is what real 0.15.x device
  worlds carry.
- zlib output tables: readable by both ecosystems; snappy stays read-only.
