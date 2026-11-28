# Window icon

Kotonoha owns window branding in the engine. Game ports never call
`SDL_SetWindowIcon` directly: they describe an icon and the engine applies it
once when the SDL window is created.

## API

`Kotonoha::Runtime::windowIcon()` returns a `Kotonoha::WindowIcon`:

| Field | Meaning |
|---|---|
| `assetId` | Logical id resolved through `AssetProvider` (overlays and caching work). Tried first. |
| `path` | Direct filesystem path, used when `assetId` is empty or cannot be decoded. |

`Kotonoha::Engine::setWindowIcon(const std::string &assetId)` replaces the icon
at runtime from an `AssetProvider` id. It returns `false` and keeps the previous
icon when the asset cannot be decoded.

## Resolution order

1. The runtime's `windowIcon()` descriptor.
2. `assets/icon.png` from the engine asset directories (`FileResolver::findEngineAsset`).
3. A warning in the log; the game still launches.

The default `Runtime::windowIcon()` prefers `icons/<game>.png`, using the
runtime's `gameTitle()` (or `name`) sanitized to letters, digits, `-` and `_`.
An optional `icons/<game>-64.png` companion is registered through
`SDL_AddSurfaceAlternateImage` for high-DPI displays. ICO, PNG and BMP inputs
are decoded by `MediaDecoder`, the same neutral RGBA path used by every other
engine image.

`games/school-days/src/SchoolDaysRuntime.cpp` overrides the hook to use the
fork-owned `assets/SchoolDays.ico`; all other ports use the shared brand icon.

## Adding a game-specific icon

Put a PNG in the distributed engine assets under `assets/icons/<game>.png`
(or provide it through an `--asset-overlay`). No port code is needed when the
title matches. Otherwise override the hook:

```cpp
Kotonoha::WindowIcon windowIcon() const override { return {"MY_ICON_ID", {}}; }
```

Keep binary game data out of Git; only engine-owned assets belong in `assets/`.
