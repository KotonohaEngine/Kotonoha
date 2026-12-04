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
