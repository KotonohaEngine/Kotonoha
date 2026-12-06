# LuckSystem Yoremi parity plan

Reference: [Yoremi main](https://github.com/yoremi-trad-fr/LuckSystem-2.3.2-Yoremi-Update/tree/f537bbb690d737204da5d28257ec13e477bf4eb2), including releases through V3.34. Baseline: Kotonoha dev at e63b01986f7c44f1a40d8b3e732f675784fc22fe. This is a preliminary source audit, not proof of retail compatibility.

| Priority | Reference area | Kotonoha baseline / work |
| --- | --- | --- |
| P0 | V3.21 MVT/BGMOVIE | AIR loose WebM works; archived MVT unwrap and movie-specific resource IDs missing. Add native extraction and playback, test collision and malformed wrapper. |
| P0 | V3.28 CZ2 | Decoder and glyph editing exist; preserve minimum original encoded length on shrinking and validate palette mapping and preload. |
| P0 | V3.26 CZ3/CZ4 | Extended geometry decoding exists; full PNG import/export and round-trip preservation of opaque headers missing. |
| P1 | V3.25 audio | OggPak/direct Ogg decoding exists; add archive batch export and conversion, with safe naming and bounded memory. |
| P1 | V3.24/28 fonts | Bitmap metrics and glyph add/edit exist; add atlas rebuild, target-sized alias/regrid, metrics presets, charset import and validation. |
| P1 | V3.20, V3.1.9, V3.32 scripts | AIR MESSAGE relocation and fixed-length generic patches exist; add per-title opcode schemas, dialogue LOG_BEGIN, all local/cross-file targets, LBEE BATTLE and opaque operand preservation, odd-size alignment tests. |
| P2 | V3.22 Siglus | Add translation interchange/matching with explicit ambiguity reports and round-trip tests, never silently apply uncertain matches. |
| P2 | V3.27/29/30/33/34 menus | Native UI/localization tables for AIR, Kanon, Harmonia, LOOPERS, LBEE and LUNARiA; no Windows proxy DLL or process injection required in a native engine. |
| P2 | V3.31 GUI and earlier CLI | Expose import/export tools through existing launcher/debug UI; do not duplicate Go/Wails UI. |
| P2 | Non-AIR runtime | Profile AIR, CartagraHD, Harmonia, Kanon, LB_EN, LOOPERS, LUNARiA, PlanetarianSG, SP; compare instruction semantics, assets, menus, rendering, audio, saves, and mini-games. Reference is an editor, not a complete game VM. |

Implementation order: MVT and archive resource separation; CZ/font preservation; asset tools; profile-driven script relocation; native title-specific VM and menus; retail validation. Keep C++17, VFS, SDL3, no commercial assets, no copied source absent license verification. Unknown opcodes must remain lossless and unsupported runtime behavior explicit. Validate with synthetic data first, then opt-in legally obtained retail data; do not mark titles supported without gameplay tests.

## Implementation progress

Implemented in source: MVT streaming and single-entry export, CZ2 minimum length, same-dimension CZ3/CZ4 replacement, native single-entry audio export, larger-target CZ2 font alias (exact palette matching), and catalog-based opcode inventory. Synthetic codec and provider tests added. Pending: full image export/other encoders, audio batch conversion, font rebuild and metric presets, variable-length non-AIR script edits and relocation, Siglus bridge, native localized menus and non-AIR gameplay. No retail compatibility claim.

Second increment: all five CZ variants now support same-dimension image replacement (indexed images require exact palette matches); PNG single/batch export via FFmpeg; native voice/BGM/SE batch export; catalog-driven raw MESSAGE/LOG_BEGIN resizing with branch profiles (Air, modern, SP, Cartagra and LBEE). The latter relocates documented branch layouts only and refuses unverified ONGOTO layouts or malformed targets. It is not a complete script decompiler or VM. Isolated profile CI added. Remaining: audio conversion, complete font creation, full typed script interchange, all per-title VM handlers, native menu localization, Siglus matching and retail validation.

Further increment: `patch-text` accepts UTF-8 translation files for documented MESSAGE/LOG_BEGIN layouts, `font-adjust` applies signed metrics to an explicit Unicode charset (shared draw slots adjusted once), and `games/luca-system/tools/luca_convert_audio.py SOURCE DESTINATION --to mp3|native` converts extracted audio individually or in batches using an installed FFmpeg executable with libmp3lame/libvorbis. Full title-specific VM execution, full font creation, BATTLE/SELECT typed interchange, native menu localization, Siglus bridge and retail validation remain open. The conversion helper is optional host tooling, not a runtime dependency.

Font rebuild increment: `LucaPak font-create INPUT.pak INFO_SELECTOR ATLAS_SELECTOR FONT_FILE CHARSET_UTF8 OUTPUT.pak` now builds a new BMP glyph map and CZ2 alpha atlas from TTF/OTF using the target font geometry and palette. It rejects absent glyphs or glyphs too large for the cell, retains the minimum original entry sizes, and currently requires atlas and info in the same PAK. Codec and mapping tests added; native host-tool and retail preload validation still required. Remaining parity gaps include BATTLE/SELECT typed import/export, complete per-title opcode execution, Siglus bridge and localized menus; the reference itself is not a complete VM.

## Dialogue and menu parity increment

- Native typed MESSAGE, LOG_BEGIN and SELECT read/edit, and LBEE BATTLE text subtypes 101/102/103 (recognized bilingual pairs; opaque variants preserved). FixedFlag words are excluded from operand decoding. Multi-field manifests check the original source and current target before editing, and relocate documented branch targets.
- `LucaPak text-export SCRIPT.PAK PROFILE OPCODE.txt OUTPUT.tsv`; `python3 tools/luca_siglus_bridge.py OUTPUT.tsv SIGLUS_DIR BRIDGE_DIR`; `LucaPak patch-text-file SCRIPT.PAK NEW.pak PROFILE OPCODE.txt BRIDGE_DIR/edits.tsv`. Unique exact matches are applied automatically; fuzzy/duplicate/unmatched candidates require review. This is a conservative alternative, not equivalence to all upstream alignment heuristics.
- `python3 tools/luca_menu_catalog.py INPUT.json MENU_DIR --language fr` also accepts literal PATCHES `.py` tables and flat/native JSON dictionaries; it never executes imported Python. Use `LucaSystem --translation MENU_DIR/translation.json`; conflicting keys are reported rather than guessed. AIR title, pause and settings text can use native translated labels; original artwork remains when labels are unchanged. This does not recreate the original menus of other titles or Windows proxy behavior.
- Added independent native build/CTest workflow and fixed cross-scenario instruction reference lifetime. Standalone codec, scene, profile and Siglus regressions passed on earlier commits; full native and retail results must still be checked.

Remaining: verified execution of non-AIR title-specific opcodes and original menu/mini-game behavior, comprehensive script schemas (including unrecognized BATTLE and other opaque variants), parity with all Siglus matching heuristics, integrated GUI workflows, title-specific asset/font fixtures, and retail validation. No percentage or full compatibility claim until those are tested. Yoremi is primarily a translation/editor tool, not a complete implementation of the original VM.
