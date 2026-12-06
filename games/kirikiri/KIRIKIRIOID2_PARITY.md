# Kirikiroid2 parity audit and implementation plan

**English (US)** | [Português (Brasil)](KIRIKIRIOID2_PARITY.pt-BR.md)

Baseline: Kotonoha `ae050695e3efdbc3c1727868a69b35494c1f4e58` (dev). Reference: [zeas2/Kirikiroid2](https://github.com/zeas2/Kirikiroid2/tree/master), tree `d1c2b1259423542c893e0b65eaeb46c848848f2b`. This is a subsystem inventory based on the recursive trees, the Kotonoha status/README, the TJS subset and upstream collection APIs. Not an exhaustive per-symbol equivalence proof. A fallback title is not original-menu compatibility.

| Priority | Upstream reference (under src/core unless noted) | Existing Kotonoha baseline | Work remaining / acceptance criteria |
| --- | --- | --- | --- |
| P0 | tjs2/tjsLex.cpp, tjsInterCodeGen.cpp, tjsInterCodeExec.cpp, tjsByteCodeLoader.cpp | Bounded source VM; TJS2100 constant extraction | Full grammar, compilation, object dispatch, reference/closure semantics, inheritance/super, properties, exceptions, complete bytecode validation and execution; differential source/bytecode fixtures. |
| P0 | tjs2/tjsArray.cpp, tjsDictionary.cpp, tjsVariant.cpp, tjsNative.cpp | Partial arrays/dictionaries, double-based values, native stubs | Collection APIs, integer/real/octet conversions, strict equality, dynamic dispatch, serialization; first slice covers dynamic dictionary keys and bounded array mutation. |
| P0 | base/ScriptMgnIntf.cpp, EventIntf.cpp, SystemIntf.cpp | Startup, retained inline blocks, pointer/key callbacks | Script lifecycle, timers, queued events, event cancellation, full System/Scripts services; deterministic scheduler and event order tests. |
| P0 | visual/WindowIntf.cpp, LayerIntf.cpp, LayerManager.cpp, MenuItemIntf.cpp | Virtual Window/Layer, partial mouse and keyboard, text/rect/image projection | Focus, modal windows, coordinate conversion, clipping, input capture, visibility and ordering, menu items and complete callback signatures; original scripted menu fixture. |
| P1 | visual/BitmapIntf.cpp, LayerBitmapIntf.cpp, RenderManager.cpp, TransIntf.cpp, gl/ | TLG decoding and shared SDL renderer; KAG layers/partial transitions | Bitmap drawing, compositing, masks, alpha, blend modes, affine transforms, resampling, front/back pages, transition handlers and pixel goldens. |
| P1 | visual/FontSystem.cpp, FreeTypeFontRasterizer.cpp, PrerenderedFont.cpp, GraphicsLoaderIntf.cpp | Shared text rendering, TLG/PIMG, standard images | Font metrics, glyph layout, prerendered fonts, async loading, TLG saving, investigate BPG/JXR/PVR/WebP support vs shared decoders. |
| P1 | base/StorageIntf.cpp, BinaryStream.cpp, TextStream.cpp, XP3Archive.cpp, ZIPArchive.cpp, TARArchive.cpp, 7zArchive.cpp | XP3 provider, patches, VFS, Fetch ranges | Native storage API, encoding, streams, archive dispatch and save serialization; malformed input and range tests. No third-party protection circumvention. |
| P1 | sound/WaveIntf.cpp, WaveLoopManager.cpp, WaveSegmentQueue.cpp, PhaseVocoderFilter.cpp, MIDIIntf.cpp, CDDAIntf.cpp | Shared audio and KAG voice/BGM | TJS WaveSoundBuffer, loop labels, fades, cues, DSP, MIDI/CDDA capability detection; audio timing fixtures. |
| P1 | visual/VideoOvlIntf.cpp, movie/ffmpeg/KRMoviePlayer.cpp, KRMovieLayer.cpp | Shared media infrastructure | Native VideoOverlay API, movie-as-layer, seeking, A/V synchronization and callbacks; synthetic clip tests. |
| P1 | src/plugins/InternalPlugins.cpp, addFont.cpp, csvParser.cpp, dirlist.cpp, saveStruct.cpp, varfile.cpp, layerExMovie.cpp, layerExPerspective.cpp, fftgraph.cpp | Plugin requests recorded; PSB/E-mote partial | Inventory each public plugin API; implement portable equivalents, not arbitrary DLL execution; unsupported plugins report explicit errors. Review each license independently. |
| P2 | tjs2/tjsMath.cpp, tjsDate.cpp, tjsRegExp.cpp, tjsRandomGenerator.cpp, tjsOctPack.cpp, tjsBinarySerializer.cpp | Not established for complete native library | Implement and differential-test Math, Date, RegExp, random, packing and serialization. |
| P2 | environ/Application.cpp, ConfigManager, android, cocos2d, ui, extension | Kotonoha launcher and SDL platform abstraction | Map preferences, input/IME, lifecycle, storage permissions, debugging, file selector and accessibility onto existing services; don't duplicate platform shell. |
| P2 | visual/ogl, visual/ARM, sound/ARM | Existing shared renderer and codecs | Profile first, optimize portable equivalents where justified; no requirement to reproduce backend-specific implementation details. |

KAG/KAGEnv and PSB/SCN are additional compatibility surfaces: dynamic macros, script variables, graphical buttons, transitions, text/ruby and backlog, complete save/restore, E-mote timelines. The reference is primarily a native TJS runtime, not a complete KAG conformance corpus.

## Implementation sequence

1. Establish TJS conformance fixtures, diagnostics and bounded collection operations.
2. Implement full TJS dispatch and bytecode execution with validated instructions and deterministic lifecycle. Do not mislabel extracted constants as execution.
3. Add timers, Window/Layer/events and graphics bridge; test original source-defined menus.
4. Add storage, audio, video and portable plugin services via existing engine abstractions.
5. Close KAG/PSB gaps, save-state round trips, and compare visual/audio outputs with lawful fixtures.
6. Run Linux CI, Windows/macOS/iOS/Android and WASM builds and tests; record unsupported calls and distinguish synthetic passes from retail compatibility.

Architecture: C++17; VMs in modules/vms, providers in modules/providers, pure formats in modules/formats, rendering in games/kirikiri and shared lib. Avoid importing upstream platform shells or source without license review. No commercial assets in Git.

## First implementation slice

Dynamic Dictionary indexing and missing-member void, Dictionary.clear, Array.count/length resize, multi-value push/unshift, shift, add, reverse and clear. Limits remain 1024 dictionary keys and 4096 array elements. Collection serialization, full dispatch and bytecode are still pending. Synthetic regressions added to KirikiriXp3Tests; full build/CI verification pending.

## Second implementation slice

Added bounded relative negative Array indexing, insert/erase/find/remove/join, strict comparison of the subset's value types, unary numeric plus and pure Math functions/constants. Token matching distinguishes quoted text from keywords and punctuation. Full TJS integer/real and object coercion, RNG, sort/split/serialization, native dispatch and bytecode remain pending. Added a synthetic regression for the collection and math APIs, plus negative-index validation. CI pending for this commit.

## Third implementation slice

Added bounded source Timer objects with interval/enabled and a zero-argument script callback or bound owner method, deterministic elapsed-time pumping on the title runtime thread, coalescing of overdue events, a shared event instruction budget and a synthetic scheduling test. Full upstream Timer capacity/mode, invalidation, event-object arguments and gameplay event dispatch are not implemented. CI pending.

## Fourth implementation slice

Standard KAG storage attributes for BGM/SE, stopse through the shared audio player, and eval exp dispatch through the existing retained source TJS VM. Existing file aliases and explicit loop behavior remain intact. Fixed timer-driven scenario transitions to copy the requested target before invoking the runtime. Added a synthetic callback regression. Multiple SE buffers, full audio controls and complete TJS evaluation remain pending.

## Fifth implementation slice

Corrected TJS2100 container chunk sizes (including headers) and exact file extent. Bootstrap inspection reads typed DATA pools with alignment, 32-bit string counts and UTF-16 surrogate decoding. Malformed or excessive pools are rejected without partial results. Added container and provider regressions. Inspection only, not OBJS or opcode execution. CI pending.

## Sixth implementation slice

Added bounded break/continue, do-while, corrected for/while body execution, script throw/try/catch (explicit script values only, not VM resource failures), Dictionary literals, compound arithmetic assignments and named/bound function aliases. Token scanning distinguishes quoted braces and punctuation. Parser nesting and instruction underflow are bounded. Synthetic conformance cases cover nested flow and budget isolation. Full TJS2 exceptions, scoping, arbitrary expression lvalues and bytecode remain pending.

## Seventh implementation slice

Added a bounded, typed TJS2100 DATA/OBJS reader and initial execution of single-context compiled top-level code (constants, register moves, arithmetic, comparisons, branches, limited global/native namespace reads/writes and direct calls). Instruction boundaries and operands are checked before dispatch. Unsupported code reports an error rather than inferring a KAG entry from an unused constant. A synthetic compiler-shaped fixture exercises real opcode execution and rejects a jump into an operand. This is NOT a general compiler or VM: multiple contexts, functions/classes, full dispatch, integer fidelity, exception opcodes, properties and native objects remain pending.

## Eighth implementation slice

Source classes can inherit other registered source classes with a bounded, cycle-checked chain. Methods share one object receiver, derived definitions override inherited methods, and explicit super.method calls use the declaring class rather than redispatching to the override. Added synthetic three-level inheritance and cycle rejection cases. Implicit superclass initialization, native super dispatch, class-body expressions, properties and compiled classes remain unsupported.

## Ninth implementation slice

Compiled functions now retain their decoded program, bind receivers, register in the global namespace, take arguments in the TJS frame, return values and can be called from source or bytecode. Added CALL/CALLD/NEW, CHGTHIS, direct/indirect property opcodes and native object dispatch through the existing Window/Layer/Timer/collection bridge. Program retention and recursion are bounded. A two-context fixture checks compiler-shaped registration and function invocation. Compiled class/property contexts, lexical closures, implicit object-scope proxy semantics, expanded argument arrays and general exception opcodes are still pending.

## Tenth implementation slice

Added compiled exception entry/exit/throw dispatch across function contexts, validated handler targets, bounded exception nesting, and register-range clearing. Resource and unsupported-opcode errors are deliberately not script-catchable. The fixture throws from a compiled function and verifies the caller receives the value. Fixed active storage stack cleanup on asset-read failure. General native exception object conversion remains pending.
