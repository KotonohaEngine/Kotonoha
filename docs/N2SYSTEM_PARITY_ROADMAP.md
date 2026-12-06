# N2System parity roadmap

Reference: [NitroSharp rebuild](https://github.com/CommitteeOfZero/nitrosharp/tree/rebuild), tree e3869842bb5bdd5ed95344027297620cd54454a6. Kotonoha baseline dev 35961e60b922e920b2d99b5ec14bc41159743f9c. This is a subsystem inventory, not a verified per-symbol equivalence claim. See [existing parity report](NITROSHARP_PORT_PARITY.md) and issue #83.

| Reference area | Work to finish | Acceptance |
| --- | --- | --- |
| NsScript/Syntax, Compiler, ScriptCompiler | Tokenization, grammar/AST, includes, diagnostics, symbols, function parameters/returns, expression precedence, loops/break/select, NSX emission and source maps | Port equivalent original synthetic language and golden tests; compare bytecode and results |
| NsScript/VM, BuiltInFunctionDispatcher, primitives | NSX module loading alongside NSB, typed values, globals/flags, complete builtin signatures and return/error semantics | Per-opcode/overload fixtures and unknown-operation diagnostics |
| Rebuild/World, Entity, AliasMap, Process, Thread | Per-process scope, query/alias behavior, thread scheduling, lifecycle and waits | Deterministic concurrent lifecycle fixtures |
| Rebuild/Builtins, GameContext, Input | Native menus, focus, mouse/keyboard/gamepad, sliders, choice waits, system variables, profile/config | Authored title/settings/save/load/backlog interactions |
| Rebuild/Graphics and Animation | Composite Bezier, transforms, layering, clipping, gradients, mask transitions, lens, outline, cube, render targets and shader equivalence | Reference-frame comparisons across backends |
| Rebuild/Text and NsScript/Syntax/Markup | Dialogue markup, ruby, font weights, glyph metrics, kerning, Japanese line breaks, typewriter and backlog | Text/layout/markup fixtures; reference screenshots |
| Rebuild/Media | Audio/video decode, clocks, loop points, seeking, routing and timestamp restoration | Timeline and A/V sync regression |
| Rebuild/Content, FilePathResolver, GameProfile | Archive variants, file resolution, texture loaders, game-specific profile and system script selection | Synthetic archive fixtures and local retail data |
| Rebuild/GameContext, VM snapshots, SourceGenerators | Versioned save schema, process/thread/entity/media state, migrations, reference save interoperability where documented | Corruption, round-trip, resume and cross-version tests |
| Tests, graphics/compiler tooling | Reproducible C++17 tests, diagnostics, cross-platform build integration and parity matrix | CTest/CI and legally obtained local game data |

## Execution order

1. Repair the current source execution path (conditions, assignments, loops and exits) with regressions before extending the compiler.
2. Build a real NSS compiler and NSX VM support; audit builtins one by one against the pinned source.
3. Close scheduling, entity, input and original UI semantics.
4. Implement text/animation/graphics parity using shared Kotonoha APIs rather than duplicating SDL/FFmpeg or C# infrastructure.
5. Complete content/profile and media/persistence fidelity.
6. Validate title-to-ending paths, save/resume and reference output on Windows, Linux, macOS, iOS, Android and WebAssembly where supported.

Use C++17 and existing modules/vms/n2system, modules/providers/n2 and games/n2system boundaries. Preserve existing NSB and PONscripter behavior. Record unsupported cases explicitly; synthetic success is not a retail compatibility claim. Do not commit retail game assets. Keep upstream licensing notices if adapting code.

## Incremental implementation log — 2026-12-03

| Change | Evidence | Remaining limitation |
| --- | --- | --- |
| Braced source control flow and expressions | [68a40e8](https://github.com/Ruaneri-Portela/Kotonoha/commit/68a40e80e2f2cb008459508259852faae2b21645), [8d722d9](https://github.com/Ruaneri-Portela/Kotonoha/commit/8d722d9601630864442aa629bcb5d9934cec29c5); ScriptVmTest | Line-oriented subset, not complete grammar, AST or NSX compiler |
| Unicode scalar reveal and restore | [570a6d9](https://github.com/Ruaneri-Portela/Kotonoha/commit/570a6d9706fa60b3e908ccd4d418c2043da54109); ScriptVmTest | Grapheme clusters, line breaking and shaping require renderer work |
| Dialogue markup | [7de226a](https://github.com/Ruaneri-Portela/Kotonoha/commit/7de226a44e8c52adc586a107d959510d80d3e9b5); NsbVmTest | Structured ranges/commands, flattened presentation; ruby/font/style rendering and timed voice/halt remain |
| Composite Bezier | [7d27232](https://github.com/Ruaneri-Portela/Kotonoha/commit/7d27232adef81c5f01c58c5843611cee7e9ce2f4); AnimationTimingTest, NsbVmTest | SceneGraph API with equal-time segments and N2RS v2; authored composite operand dispatch and exact reference timing remain |
| Audio gain ramps | [af3f701](https://github.com/Ruaneri-Portela/Kotonoha/commit/af3f701dbe7724407b65f64ded91b91c883ca9d5); ScriptVmTest, NsbVmTest | N2RS v3 persists master gain and fade origin; old gain ramps are reconstructed approximately; playback clocks, seek, loop regions and per-sound routing remain |
| Original UI builtins | [3bd345c](https://github.com/Ruaneri-Portela/Kotonoha/commit/3bd345c782780d3742b4bd6cec950630a00ef770); NsbVmTest | Position/CursorPosition output refs, backlog and scrollbar value; host UI/menu and platform-specific variants still need integration |
| NSB numeric operations | [e815e90](https://github.com/Ruaneri-Portela/Kotonoha/commit/e815e900cd85ced249a53eab6da9bc9fce001421); new NsbVmTest fixtures | Fractional arithmetic, symmetric equality and safe integer operations; exact reference conversion/overflow policies remain unverified |

CI evidence: [port-contracts run 47247578944](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47247578944) passed the targeted N2System VM, NSB, animation and image-effects test executables before failing in a shared Web frontend test (addEventListener). The [Linux SDL3 run 47247229658](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47247229658) passed for the audio change. The numeric patch's [port-contracts run 47247967117](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47247967117) likewise passed ScriptVmTest, NsbVmTest (including fractional arithmetic and overflow), AnimationTimingTest and ImageEffectsTest; the same shared Web frontend failure followed. A cancelled full CTest run is not a pass. No retail game validation was performed here.

### Known unimplemented or incomplete execution paths

- NSS grammar/AST and NSX generation/loading have partial implementations (see NSX section below); multi-module source compilation, complete grammar, process-local parameter and return semantics, and full builtin overloads remain open.
- NSB fallback dispatch now records the first module/line and count per unsupported opcode (`NsbVm::unsupportedOpcodes()`), while retaining permissive execution. Explicitly partial families include image/font/file loading, mask/camera/effect creation, render targets, shader and vertex operations, sound amplitude, loop region, pan, frequency, reset and console-specific operations.
- Composite movement is supported as NSX typed stack data and by SceneGraph, but the curve source grammar and host dispatch still require integration; native text ranges/commands require a renderer and scheduler consumer.
- Original UI still needs exact authored input/focus, scrollbar skin/attachment and save/load/backlog integration.
- No claim of parity for original save formats, Japanese typography, GPU effects, media time synchronization, archive/profile variations or all target platforms.

Keep issue #83 open. Advance a subsystem to complete only after its acceptance tests and representative legally obtained title data have passed.

## Further implementation — media, diagnostics and waits

| Change | Evidence | Remaining limitation |
| --- | --- | --- |
| Unsupported opcode diagnostics and movie lifecycle | [36ed257](https://github.com/Ruaneri-Portela/Kotonoha/commit/36ed257277017fd7670280b9c83a05a102a7710c); [port-contracts run](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47248538651) passed N2System tests | Counts missing/partial operations; not a complete static inventory. WaitPlay matches the active movie, but complete sound waits, timeout and simultaneous playback still need work. |
| Repeated audio requests and completion | [7bfbcb3](https://github.com/Ruaneri-Portela/Kotonoha/commit/7bfbcb3cae69e7dfb51ee854f7a3425058fbbcd9); [port-contracts run](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47248696591) passed N2System tests | New playback IDs are runtime-only; host still has one SE decoder, no persisted playback timestamp or loop region; actual media integration requires platform/game testing. |
| Typed animation waits and deadlines | [88b50a6](https://github.com/Ruaneri-Portela/Kotonoha/commit/88b50a6cd063e0e4231db699ab09522ff0fc9f7e); N2RS v4 stores wait kind and remaining deadline, older snapshots retain legacy any-animation waits | New regression fixture covers independent move/fade and timeout restore; CI result pending at time of writing. Descendant propagation and all animation overloads remain incomplete. |

Both completed port-contracts runs failed later in the shared Web frontend test (addEventListener), not in the targeted N2System executables. Do not count those workflows or cancelled full CTest runs as green. Keep issue #83 open; the complete compiler/NSX path, text and graphics integration, process scopes, media/persistence fidelity, and reference-title validation remain open.

## NSX compiler, wire format, VM and host — incremental implementation

| Change | Evidence | Remaining limitation |
| --- | --- | --- |
| Legacy NSS lexical boundaries and scene/return handling | [604e6f0](https://github.com/Ruaneri-Portela/Kotonoha/commit/604e6f09441068b6d5255912e50d9dcb087b17ee); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47249624053) targeted tests passed | Legacy parser is not the complete grammar; raw dialogue requires separate handling. |
| NSX wire decoder and bounded section validation | [f7e024c](https://github.com/Ruaneri-Portela/Kotonoha/commit/f7e024c052e3c48abe65a02ed6e504338c99a935); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47250021243) targeted tests passed | Cross-check against actual compiler output and representative modules. |
| NSX stack VM and typed builtin dispatch | [c5313cd](https://github.com/Ruaneri-Portela/Kotonoha/commit/c5313cd1a70510b47ac05f9f4ab2fcfd9ae67747); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47250491365) targeted tests passed | Scheduler, process state, save snapshots, and host integration are incomplete. |
| NSX writer and global slot table | [89c0f26](https://github.com/Ruaneri-Portela/Kotonoha/commit/89c0f26c6f70b991a0060a43d37d01109ef49648); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47250900315) targeted tests passed | Cross-compiler byte-for-byte fixtures remain necessary. |
| NSS AST/compiler to NSX | [420324f](https://github.com/Ruaneri-Portela/Kotonoha/commit/420324f7eb80b0d9defd683a105569d5691f92a1); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47251293849) targeted tests passed | Includes/import resolution, embedded PRE code, curve expressions and full grammar are incomplete. |
| Typed NSX scene/input adapter | [ae2859b](https://github.com/Ruaneri-Portela/Kotonoha/commit/ae2859bd519e4938696c8f9ae80298f60bdf54f1); [contracts](https://github.com/Ruaneri-Portela/Kotonoha/actions/runs/47252030397) | Core adapter is standalone; native game runtime has not switched to NSX. Coordinates, request actions, text, animation and builtins are partial. Unsupported calls fault explicitly. |

The new end-to-end synthetic test compiles NSS, encodes and decodes NSX, executes control flow, parameter slots, arithmetic, flags and choices. The host test additionally exercises scene entities, animation waits, position output references, effects, key input and choice selection. These tests establish functionality of the tested subset, not complete reference equivalence. Targeted tests in the completed contract runs listed above passed before the shared Web frontend failed with an addEventListener TypeError; full CTest cancellation is not a pass. The adapter's CI was still running at publication. No retail data or reference screenshots were available. Keep #83 open.
