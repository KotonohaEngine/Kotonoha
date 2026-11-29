# REA compatibility survey — `Z:\data2\Games`

[Português (Brasil)](REA_GAME_COMPATIBILITY.pt-BR.md)

Date: 2026-11-28. This survey uses static reverse engineering only (REA/Ghidra
inventory, PE resources/imports, archive headers and script/media magic bytes).
**No retail executable was run and no commercial game data was copied into the
repository.** Target strings and symbols are treated as untrusted data.

Each target was investigated individually by a subagent. Full per-target reports
are kept outside the repository at
`C:\Users\Nero\AppData\Local\Temp\opencode\game-reports\<target>.md`.

## Coverage matrix

Coverage is an estimate of the share of the target's runtime/data formats that
Kotonoha already supports. It is **not** a claim of story parity or of a
successful retail boot. All 23 targets were investigated individually; every value below comes from a
completed per-target REA report.

| Target | Identified system | Est. coverage | Main blockers |
|---|---|---:|---|
| `AIR` | LucaSystem (Steam, `files/*.PAK`; not RealLive) | ~90% | Headless boot verified (`mounted 31 PAK archives`); CZ2 geometry verified across all 13 sizes (100 columns, `fontSize+1` pitch, origin 0,0, consistent U+3042 bbox 1–3 px inset); `AVG_*` save projection on local saves (110/3/0 populated words); typographic baseline and full dialogue parity remain |
| `AIR_PT-BR` | Classic RealLive (`RealLive.exe`, `.g00`/`.nwa`/`.ogg`, rlBabel) | ~85–90% | `#SAVE_FORMAT=3` native saves, visual/timing parity, WebM sync; Steam `.PAK` AIR is a separate engine |
| `Clannad_PT-BR` | RealLive (`REALLIVE.EXE`, `.g00`, `.nwa`/`.ovk`, external `CLANNAD_FV.ICO`) | ~85–90% | External icon now wired centrally; 3,482 G00/38 GAN asset breadth; `#SAVE_FORMAT=3` native saves |
| `DDLC` | Ren'Py 6.99 / CPython 2.7 (`RPA-3.0`, `.pyo`, `python27.dll`) | ~85–90% | PE `RT_GROUP_ICON` icon covered centrally; Windows now configures a bundled `python/lib/python3.14` stdlib (local boot verified); exact runtime pinning and `%APPDATA%/RenPy` fidelity pending |
| `DDLC_PT-BR_Patch` | VNX pt-BR patch (`RPE-1.0` `.rpa`, `.rpx`, `.rpyc`) | ~90% | Language selector for translated `.rpyc`, font fallback for pt-BR accents, read-only `mountOverlay` instead of self-copy |
| `MEO` | MEO/FILMEngine (`MZP\0` CMP, `.gem`/`.gesl`, `RT_GROUP_ICON` ID 1) | ~65% | Retail `Save*.DAT` codec, `.MAP` hit regions and `FONTDATA.DAT`, x86 plugin/AV parity |
| `NEKOPARA_VOL0_PT-BR` | Kirikiri2/Z (`XP3`, KAG3 `.ks`/`.scn`, VNX overlay) | ~32% | Shared `Kirikiri::parseXp3Header()`/`recoverXp3Directory()` recognises the altered PackinOne magic (0x20,0x1a) and validates index bounds when present; a full-file static scan finds **no readable `XP3\x03` index chunk** in the local archives, so the unprotected exception and payload keys remain unrecoverable locally; VNX overlay and TJS2100 bootstrap parser still the only usable paths |
| `NUKITASHI` | Artemis Engine (`pf8` PFS, `iarsys64.dll`, ASF/WMV movies) | ~85% | Real-archive PFS/SHA-1 XOR validation, WMV demux; `BOWG`/`BOWX` decoded by `modules/formats/data/artemissave/` |
| `NUKITASHI 2` | Artemis Engine Rev.3139 (`pf8`/`pf6` PFS, Lua, Theora) | ~85-90% | 81 Lua system scripts, `.rft3`/`.asb`/shader assets; `BOWG`/`BOWX` now decoded by `modules/formats/data/artemissave/` |
| `PureMail` | Pure Mail DVD (`pmail.exe`, indexed `pack/*.dat`, `pmail.ico`) | ~85–90% | Launcher 311 KB embedded payload, CPU-dependent AVI selection; icon wired centrally |
| `SayaNoUta_PT-BR` | PONScripter loose overlay (`ponscr.exe`, `.utf`, `.ogg`/`.jpg`, `icon.ico`) | ~85–90% | `.sfl` RIFF SFPL loop cues; save byte fidelity; icon now wired centrally |
| `SchoolDays` | School Days HQ (29 GPK/PE-overlay, KTRF/ORS, route DLLs) | ~85–90% | Full 55-route/22-ending proof, frame-exact transitions, retail icon import unresolved (REA session contended) |
| `SHD` | School Days-family loose `Packs/` tree | ~25% boot / ~70% data | Needs a loose-directory mount; 1,824 vs 1,859 script delta; no `LxH.GPK` |
| `SnowRadishVacation` | Overflow ADV 3.05 (`of_adv3.exe`, XOR-LZSS `.DAT`, `snowrad.ico`) | ~90% data / ~70–75% fidelity | Native `SAVESY`/`SAVEIF` `.SAV` + `MAINSYS.INI`, AUTORUN/embedded installer, GDI fonts; icon now wired centrally |
| `SteinsGate` | N2System SG (`STEINSGATE.exe`, SG-NPA XOR header, `.nsb`, `.ngs` MPEG-2) | ~85–90% | Retail save container, RT_ICON #1 icon parity, 46 unhandled NSB opcodes |
| `SummerRadishVacation` | CMP disc 1 (`MZP\0`/XOR CMP, XML scripts, `icon.ico` group 102/103) | ~78% | Native `GLOBAL.DAT`/`LOCAL*.DAT` saves, omake stubs, typography; icon now wired centrally |
| `SummerRadishVacation2` | CMP/XML SRV2 (`SummerRadish2.exe`, SRV2 XOR CMP, `.ALP` masks) | ~85–90% | Retail-data validation (65 routes, 6,955 voices), native saves, icon branding |
| `WASM` | 14 Emscripten Kotonoha web builds (not a native game) | n/a | No `preload.json` in any build, so the predictive graph is empty; manifests index EXEs/saves |
| `[991126-160428]…` | Overflow 16-title pack (ISO/MDS/CCD/IMG, ZIP/RAR/LZH/MZP) | ~45–55% | MDS/MDF, CloneCD CCD/IMG/SUB and split `I00–I03` images; unported Shiny/Island/Strip Days, 3DS ROM, LHA/RAR layers |
| `Kaigen's Ambition` | NitroSystem (2005), `Ambition.exe` stub + `system.dll`, 7 version-3 `.pak` (zlib TOC), 72 `.nps` XML-tag scripts | ~85% | Two documented local playthroughs: highlighted-route hook (731 dialogue lines) and `KOTONOHA_NPS_CHOICE=1` route through `Select Faction` → `#takigawachosen` → external `script/map_screen.nps` (38 lines); PAK v3 16-byte mask fix loads title backgrounds and `bgm19/bgm17`. Full input fidelity and all branches remain unverified |
| `Full Metal Daemon Muramasa` | Nitro+ N2System (JAST JAST037), Setup Factory 9.5 wrapper, `NPK3` v1 archives | ~37% | Installer statically extracted to `Z:\data2\Games\Full_Metal_Daemon_Muramasa` (17 files, 3.62 GiB); shared `modules/formats/data/npk3/` validates all 8 local NPK3 headers (44,085 declared entries total); encrypted records, retail EXE and script/voice/save parity still unverified |
| `Hanachirasu` | NitroSystem v2 family, 6 classic `NPA\x01` archives, NSB scripts + `lua5.1.dll` (dynamically loaded) | ~80% | All six NPAs decrypt; `boot.nss` expands its flat `#include` library, authored functions execute and `CreateChoice`/`select`/`case` yields the real title menu — documented boot-to-choice playthrough (`game-reports/HanachirasuPlaythrough.md`): `ShowTitle` -> `choices=1` -> `auto choice 0`; NSS dialogue/branch variety still unverified |
| `Demonbane` | Nitro+ `db_usa.exe` + 5 encrypted `NPA\x01` archives + 11 MPEG-PS `.ngs` movies | ~80% | Distinct auto-detected NPA table decodes all 807 local `.nss` scripts; UTF-8→CP932 path resolution loads external `call_chapter` bodies, so boot reaches `ShowTitle` → title choice → story-mode `choices=6` through 20k+ indexed calls. Shared `MpegPs`/FFmpeg path probes local `.ngs` as a playable 10.3 s movie; full dialogue fidelity still pending |

## Cross-cutting findings

### Window icons

Real games set the window icon in three different ways, all of which are now
handled centrally by the engine:

- Embedded Win32 icon resources (`LoadIconW`, `RT_GROUP_ICON`/`RT_ICON` groups,
  e.g. AIR has 256/48/32/16 px variants) — no external `.ico` file.
- External `.ico` files next to the launcher (Summer Radish `icon.ico`).
- Embedded `1 ICON` resources compiled into the PE (School Days, generic Kotonoha
  brand).

`Kotonoha::extractPeIcon()` converts local PE `RT_GROUP_ICON`/`RT_ICON`
resources into standalone ICO bytes, decoded by the shared `MediaDecoder`;
N2System resolves per-title retail icons from untracked local `game-assets/`.
`Kotonoha::Runtime::windowIcon()` plus `Kotonoha::Engine::applyWindowIcon()`
replace per-port `SDL_SetWindowIcon` calls. See [Window icon](WINDOW_ICON.md).

### Local headless boot validation

Boot checks with `SDL_VIDEO_DRIVER=dummy`, `--no-launcher --frames 200` against
local `Z:\data2\Games` data succeed for Example, `AIR_PT-BR`, `Clannad_PT-BR`,
Snow Radish, Summer Radish, Pure Mail, Saya no Uta, Hanachirasu, Kaigen's
Ambition, Demonbane and AIR Steam (through the LucaSystem port, `files/*.PAK`);
the RealLive provider still requires loose `Seen.txt`/`Gameexe.ini`. DDLC
boots when `PYTHONHOME`/`PYTHONPATH` point at a Python 3.14 standard library;
MEO boots when pointed at `MEO/Personal/MISSEACHOTHER`, which contains a ready `PACKS/` tree (the MSI also holds Setup Factory streams).

### Web prefetch

The `WASM` folder contains 14 Kotonoha builds with the browser bridge
(`KotonohaSceneEntered`, `KotonohaAssetCache.prefetchGraph`,
`KotonohaCppPrefetchActive`) and a `KotonohaPreloadCache.js` identical to the
repository copy. None ships a `preload.json`, so the `nodes` graph is empty and
`Prefetch::Scheduler` receives no hints on a first run. Manifests also index
retail executables and personal saves; `tools/web/generate_manifest.py` now
excludes `.exe`, `.dll`, `.sav` and `Save/`/`SAVEDATA/` folders so the HTTP
manifest only describes game assets.

### Shared resources

All new behavior lives in `lib/` (icon API, prefetch) or shared tooling
(`tools/web/generate_manifest.py`). No game-data binaries and no per-game copies
of the icon loader were added to the repository.

The G00/PDT image decoder (plus ANM sprite regions), the `MZP\0` CMP byte
codecs and the NWA/OVK voice codec are now shared under
`modules/formats/image/g00/`, `modules/formats/image/tex/` and
`modules/formats/audio/nwa/`. G00 was moved out of `games/reallive/src`; NWA and
the OVK/NWK slice-table parser are header-only pure-stdlib interfaces exposed
through `RealLive/VoiceCodec.hpp`. CMake, Xcode and Visual Studio source lists
remain valid. GAN animation containers now have a shared pure-stdlib header parser in
`modules/formats/animation/gan/` (version fields, label, `0x4e20` marker and
control records). `parseGanFrames()` groups the alternating `(id,value)` and
`(value,id)` tables terminated by the two `999999` sentinels into complete
frames, normalizing every record to `(id,value)`. `projectGanTiming()` exposes
the header's frame count, loop point, duration and opacity, and
`ganFrameLayers()` merges both tables per frame. The local `sccec00.gan` sample
yields 42 frames with 463 normalized records and timing
`frames=51 duration=400 opacity=255`. Header entry `30000` gives the image
layer count (30100, 30101, ...); `resolveGanLayers()` maps their pattern
indices into G00/PDT regions decoded by `modules/formats/image/g00/`, and
`composeGanFrame()` alpha-blends those regions into a neutral RGBA canvas. The
local `sccec00.gan` + `SCCEC00.g00` pair resolves 126 sprite references across
42 frames over 50 regions; frame 0 paints 399 pixels on a 480x1500 canvas, and
`buildGanTimeline()` schedules 42 frames at 7 ms per step from the header's
`duration=400`/`frameCount=51`. GAN containers carry no embedded pixel magic,
so 1:1 palette/playback parity is still unverified.

REA of `nekopara_vol0.exe` (SHA `8f2d864e…`) recovered the compiled script
container: the `TJS2100` magic at `0x72abc8` is written by `FUN_004d4360`
together with a u32 size and `DATA`/`OBJS` chunks. A pure-stdlib parser now
lives in `modules/formats/data/tjs2100/` with synthetic regressions. The
PackinOne XP3 flag (`0x80000000`) still requires proprietary keys, so the
NEKOPARA estimate stays at ~30%. A static feasibility review
(`game-reports/DrmKeyDerivationPlan.md`) concludes that directory recovery may
be feasible, but payload-key recovery is not established for NEKOPARA,
Pack Collection or Muramasa NPK3 without additional evidence.

A first step toward the AIR Steam PAK blocker is the pure-stdlib header probe
in `modules/formats/data/reallivepak/`. It validates the 32-byte header and the
version marker at `0x20` without guessing the entry table. Local samples parse
correctly: `SCRIPT.PAK` (offset `0x394`, 35 entries, base id 1), `PARAM.PAK`
(`0xb8`, 5, 990), `MUSIC.PAK` (`0x800`, 28, 100001) and `SYSCG.PAK` (`0x800`,
51, 60001). A second step parses the named 18-byte directory records at
`dataOffset + 0x20` (signature `0x01000011`, `-6`, 8-byte ASCII name):
`SCRIPT.PAK` recovers 69 entries `#12001`–`#12069` (the header's `35` is not the
named-record count). The offset/size table is now found data-driven as the longest monotonic run of
`u32` pairs between `0x20` and `0x200`: `SCRIPT.PAK` has 35 entries (first
offset `0xe5`, size 338074), `PARAM.PAK` 5, `MUSIC.PAK` 27 and `SYSCG.PAK` 48.
`extractPakEntry()` copies a payload from that table; the retail `SCRIPT.PAK`
entry 1 yields 289,674 bytes containing its original scene text. The XOR/LZSS
decoder is now a shared pure-stdlib codec in
`modules/formats/data/rlcompression/`; the legacy
`libreallive::compression::Decompress` delegates to it and
`decodePakEntry()` runs it for payloads declaring a compressed section.
Synthetic vectors and local retail samples pass. The AIR estimate stays below
100%.

The School Days `FlgH`/`SLog` retail save codec is now shared in
`modules/formats/data/schooldayssave/` with the same
`Kotonoha/routing/SchoolDaysPersistenceCodec.hpp` interface; the game target
links the module and its existing save tests still pass. `BOWG/BOWX` is now
decoded by `modules/formats/data/artemissave/`; `AVG_*` save headers are now parsed by
`modules/formats/data/reallivesave/` (marker `0x2712`, version, 32-byte label
and payload span); full game-state projection remains in the runtime.

### Retail-asset validation (local files, never committed)

With the user's local `Z:\data2\Games` copies:

- `RealLiveG00RetailArtTests.exe Z:\data2\Games\AIR_PT-BR` → `REALLIVE BG008
  retail art decode PASS`.
- `RealLiveVoiceTests.exe Z:\data2\Games\Clannad_PT-BR` → `0 loose Ogg voices;
  191 packed voice archives (42729 indexed); 51 NWA PCM tracks; 51 track
  mappings verified`.

These runs confirm that the centralized decoders consume the original assets
exactly; no commercial bytes were copied into the repository.
