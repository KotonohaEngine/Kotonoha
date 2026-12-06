# RealLive / RLVM parity plan

Reference: [eglaysher/rlvm](https://github.com/eglaysher/rlvm/tree/e38cda7783dc67539ce27901596ed93a2bb5c826) (master snapshot); Kotonoha dev baseline 35961e60b922e920b2d99b5ec14bc41159743f9c.

This is a work plan, not a parity certification. Existing five-edition opcode coverage measures handled signatures, not observable correctness. Preserve the MIT boundary described in docs/LICENSING.md; implement independently against documented behavior and original synthetic tests. Keep VM in modules/vms/reallive, formats/providers in their existing layers, SDL3 presentation in the runtime, and C++17.

## Confirmed gaps from source inspection
- [x] Str 1:10:14/0,1 (itoa_ws), 16/0,1 (itoa_w) missing; 15/0,1 (itoa_s) incorrectly treats the integer as a string. Verify 17 and width semantics, full signed range, Shift-JIS bytes.
- [x] Sys date 1:4:1100–1107/0 and 1110–1112/0 absent from runtime dispatch. Verify calendar fields, local timezone, weekday numbering, output references and coherent snapshots.
- [ ] Runtime mouse queries 220–249 currently return zero; 134 and 210 return a constant; 367 and several 370–389 setters do nothing. Identify edition-specific signatures before replacing, since matching a number alone does not establish equivalent semantics.
- [ ] Grp 1:33:303,403,1600,1700 currently acknowledged without effects; classify overloads and implement only with confirmed parameter contract.
- [ ] Original system save/config/gallery menus and CG unlock persistence, native save format compatibility (PORT_STATUS.md).
- [ ] Exact edit controls, glossary presentation, remaining native transitions and AV timing; current approximations require visual reference captures (PORT_STATUS.md).

## Full audit and implementation order
| Phase | Reference scope | Acceptance |
|---|---|---|
| P0 | All registered modules in src/modules/modules.cc, including mapped child/range modules | Inventory type/module/opcode/overload, names, parameters; classify missing, partial, implemented, reference-unsupported, edition-specific; never infer from opcode count alone |
| P1 | Str, Mem, Jmp, DLL, Debug; libreallive parser/expressions, machine stack/memory | Synthetic bytecode tests for overloads, strings, packed banks, call/return arguments, malformed input, snapshots |
| P2 | Sys, date, timer, frame, index series, timetable2, wait, Os, EventLoop | Cooperative waits, clock injection, input state, frame modes, configuration setters/getters; validate save/restore |
| P3 | Grp, G00, Scr, Bgr, Bra, Refresh, Shk, Shl | Native-resolution composition, clipping, copy/mask/filters, transitions and shake; pixel comparisons |
| P4 | Obj creation, management, properties, getters, range/child mappings; Gan | Hierarchies, child and range dispatch, ANM/GAN/HIK, text/digits, drift, animation mutators, lifetime, z-order and save restoration |
| P5 | Msg, Sel, rlBabel, text windows/waku | Text pacing, names, fonts, controls, selection visibility and hit testing, backlog and original scripted UI |
| P6 | Bgm, Pcm, Se, Koe, Mov, sound system and voice archives | Channel routing, gain, fade, loop, stop/wait, archive variants and media synchronization |
| P7 | Sys save/name/syscom, CGM table, global/local serialization | Per-game unlocks, persistent variables, slot metadata, original menu behavior, versioned saves and migration; native format separately verified |
| P8 | DLL implementations and title-specific workarounds | Explicit supported DLL contract, no native DLL execution; tests for known extensions and unsupported diagnostics |
| P9 | Reference test families (expressions, modules, graphics, sound, text, route replays) | Data-free CTest, optional retail assets supplied locally, native captures and complete routes; Linux/Windows/macOS/iOS/Android/WASM builds as available |

For each signature add tests for effects, return values and invalid input, not only successful dispatch. Unknown commands must remain diagnosable; do not convert them into no-ops for coverage. Test retail paths without distributing commercial assets. Keep historical PORT_STATUS.md intact.

## Progress
P0 is a preliminary subsystem audit, not a complete per-signature inventory. P1/P2 confirmed gaps above are the first implementation targets. Remaining phases require further source inspection and verification.

### First implementation batch

Implemented independent CP932/ASCII integer formatting for Str 14–17, including both overloads, sign and width semantics, and VM-level Sys date/time queries for 1100–1107 and 1110–1112. Added synthetic helper regressions to StringOpsTest. Actual milliseconds are returned from a single clock sample rather than reproducing the reference second-clock limitation. Build/CI and bytecode-level execution still require verification; no native parity claim is made. Other phases remain open.

### Second implementation batch

Added Sys SceneNum (1120), timer comparisons (115/125), live Ctrl/Shift queries (353/354), and complete frame-counter dispatch families (500–504, 510–514, 520–524, 530–534, 600–604, 610, 620–624, 630). The normal and extended frame banks are separate. Turn and easing modes are bounded and zero-duration/large signed ranges are safe. Added helper regressions to CTest and dedicated compiler CI; native timing curves, wait/click timer semantics, frame persistence, and actual game execution remain verification gates. AnyFrameActive deliberately checks the entire requested layer, rather than replicating the apparent upstream repeated-counter bug.

### CI repair and debug dispatch

Restored the shared rlcompression include path in the standalone parser workflow after the formats split. Added Debug 1:255:10/0,1 with Gameexe MEMORY gating and explicit rejection of other Debug signatures. Cursor visibility query 210 now reflects SDL state. Other broad module fallbacks and remaining mouse/graphics contracts still require individual review.

### CG table and gallery progress

Implemented bounded CGTABLE v1/v2 decoding through the existing RealLive compression codec, filename-to-flag lookup, Sys 1500–1504, script-driven graphic load tracking, intZ synchronization and an edition-specific atomic progress journal that merges on load. The existing shared save/menu UI is unchanged; original native gallery navigation and title-by-title CG unlock timing require retail verification. Added independent synthetic tests for both record layouts, invalid input and merge behavior.

### Cooperative waits

Implemented separate bounded timer banks, timeC/timeExC, waitC, GetClick/WaitClick with output references, cancellation result codes, pause-aware deadlines and safe reset on load/debug/title transitions. Zero-argument legacy click polls remain supported. The ambiguous old timeC read behavior is explicitly opt-in via KOTONOHA_LEGACY_TIMER_READ. Native click event timing and persistence of in-progress waits remain verification gates.

### System state and stack contracts

Added title/default graphic names to serialized VM state, true Gameexe default queries and window attributes, font shadow state, runtime volume/mute side effects, and bounded stack depth/pop. Native timing and other title-specific contracts remain open.

### Numeric opcode contracts

Sys 1003, 1004, 1005, 1006 and 1010 now implement power, scaled sine, coordinate ratios and scaled cosine rather than returning unrelated arithmetic or zero. Nonfinite/overflow inputs are handled deterministically. KOTONOHA_LEGACY_SYS_MATH retains the old negate/modulo semantics for 1003/1004 when explicitly selected. Added independent numerical regression vectors; compare exact original RealLive arithmetic edge cases when retail traces are available.

### Save slot queries

Implemented Sys 1410–1414 for Kotonoha .vn slots, using an isolated Session to read validated VM snapshots without changing the running game, file modification timestamps as legacy metadata, saved title bytes, bounded staged integer/packed/string copies, and menu aliases 3100/3101. Missing/invalid slots return zero without overwriting outputs. Original AVG/RealLive save import/export, native savepoint behavior, and native slot UI remain open. Added portable regressions for binary snapshot extraction and saved flag copies.

### RealLiveMax EventLoop and G00 preloading

Implemented EventLoop dialogue pause/page aliases, VM return aliases 300–302, cooperative yield, BGM loops with queued fade-out/fade-in, PCM playback with channel selection and fade-in, skip control, individual/all text-window visual overrides and interface toggle. Unsupported interrupts and unknown signatures now report unsupported rather than silently succeeding. G00 1000–1002 preload and clear explicit 256-slot registrations, warming the existing decoded/texture cache without unlocking CGs. Added independent tests. Multi-window page histories, object interface-hide tags, exact audio cross-transition timing, implicit cache eviction and persistence of queued audio remain verification gates.

### Object management and promotion

Separated resource release, parameter initialization and combined reset; implemented per-layer and both-layer lifecycle operations, inclusive ranges, same/cross-layer copies, wipe-copy count semantics, foreground retention during promotion and presentation v8 wipe-copy serialization with v1–v7 migration. KOTONOHA_LEGACY_OBJECT_MANAGEMENT restores older conflicting swap/reset/copy behavior when needed. Added synthetic promotion/range tests. Child-object hierarchy, visual transformations, original edition-specific opcode aliases and native route comparisons remain open.
