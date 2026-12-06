# FileSystem — standard engine subsystem

**English (US)** | [Português (Brasil)](README.pt-BR.md)

The authoritative design is the [architecture specification](SPECIFICATION.md) (original Portuguese version: [SPECIFICATION.pt-BR.md](SPECIFICATION.pt-BR.md)). **FileSystem is the standard file and asset access subsystem of Kotonoha Engine.** Virtual asset mounts are read-only by design; persistent data uses shared storage paths and atomic-write APIs.

## Core capabilities

- `Kotonoha::Filesystem::FileHandle` (read/seek/tell/size), `IMount`, `FileInfo` and typed errors.
- `SDLFileSource`: local file bytes through SDL3 IOStream; no `std::ifstream`.
- `DirectoryMount`: indexed case-insensitive directory, safe relative lookup and symlink containment.
- `LayeredMount`: source-file overlays with explicit priority, merged listings and separate logical-override lookup. A replaced package is never merged by entries with the original.
- `ISO9660Mount`: reuses the existing `DiscImage` parser and range reads, without temporary full-disc extraction.
- `Filesystem::mount(source)`: local directories, recognized ISO/BIN layouts and USTAR/PAX/GNU-longname TAR files. Unsupported sources fail explicitly.

Saves, preferences and Documents remain outside read-only asset mounts. Use `StoragePaths.hpp`, `AtomicFile.hpp` and stream adapters for persistent data.

## Checks

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DKOTONOHA_BUILD_EXAMPLE=ON
cmake --build build --target KotonohaFileSystemTests
ctest --test-dir build -R '^Kotonoha\.FileSystem$' --output-on-failure
```

Synthetic tests cover directory/ISO reads, seek/EOF, overlays, collisions, symlink traversal, and independent handles. The native synthetic suite passed on commit `e6c2e7b`; Android, WebAssembly and Apple runtime coverage must still be verified separately.

## Compatibility and remaining platform work

The physical-path compatibility adapter remains for older providers. Several package providers accept virtual inputs; see the compatibility matrix for remaining source-level work. Native media uses custom FFmpeg AVIO. An Emscripten Fetch provider now supports asynchronous preloads and bounded Range requests but requires browser validation. Missing cached regions raise `WouldBlock` without blocking the browser main thread. `BrowserBlobAdapter` is available for managed virtual video, but the worker/Asyncify suspension bridge and remaining legacy HTML media paths are not yet migrated.

The legacy StoragePaths implementation was moved to `lib/src/filesystem/StoragePaths.cpp`; all first-party includes now use `Kotonoha/Filesystem/StoragePaths.hpp` and the deprecated `core/FileSystem.hpp` shim has been deleted. The save directory policy and public symbols are unchanged.

Mount detection accepts `.tar`, `.iso`, `.bin` and `.img` (disk types verified by the existing `DiscImage` parser); unknown ordinary files raise `UnsupportedMount`. Compressed `.tar.gz`, UDF and CUE multi-track mounting are not currently supported.

The virtual `MediaPlayer::open(FileHandle, logicalName, ...)` overload can now prepare a browser-supported format as an owned `blob:` URL through `BrowserBlobAdapter` (64 MiB limit). Native playback keeps custom FFmpeg AVIO. The older path/AssetProvider web playback routes still require migration; browser behavior has not been tested.

## Browser automatic fallback

On Emscripten, missing or size-invalid `game-assets` entries can be resolved by `FallbackMount(local, FetchAssetProvider)` after the HTML preRun fetches the manifest. The default asset provider and `Filesystem::mount("/game-assets")` support this routing. The HTML bootstrap fails closed if the required preload exceeds 128 MiB or the remote manifest fails. No HTTP bytes are staged into MEMFS. See [web build instructions](../BUILD_WEB.md) and [migration matrix](MIGRATION.md). A remote manifest cannot by itself migrate an unconverted game-specific package indexer.

The direct mount migration has been extended to Snow ADV3, Luca PAK, Kirikiri XP3 and the loose Pmail provider, in addition to CMP Summer and RPA DDLC. Physical-path adapters remain only where an actual runtime still requires them; see the [migration matrix](MIGRATION.md). Module compilation and retail game runtime checks are not a substitute for platform/browser validation.
