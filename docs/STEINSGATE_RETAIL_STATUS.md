# Steins;Gate retail investigation status

**English (US)** | [Português (Brasil)](STEINSGATE_RETAIL_STATUS.pt-BR.md)

Status date: 2026-12-08. This is a bounded investigation report, not a
compatibility claim or a complete game-port specification. Retail archives and
the original executable remain local and are not included in Git.

## Scope and findings

The current investigation is focused on the Steins;Gate N2System port. The
NPA reader identified the local `nss.npa` sample as SG-NPA with 414 entries.
The retail script parser found 207 `.nsb` entries. Opcode `0xFB` occurs twice:
in `nss/sg01_03.nsb` and `nss/sg01_12.nsb`, both under `chapter.main`. Both
sites have the same nearby sequence:

```text
Wait [16]
0xFB (no arguments)
Variable [$SF_Phone_End]
Integer [0]
Equal
If [label...]
```

Thus the bytecode shows a phone-end flag check immediately after `0xFB`.
It does **not** establish the opcode's meaning or the branch's full runtime
behavior. In `modules/vms/n2system/src/NsbVm.cpp`, opcode `0xFB` has no
dedicated case; it currently reaches the generic unsupported-opcode path,
which records the opcode and continues permissively. No behavior was added
for `0xFB` because its retail semantics are not yet confirmed.

Static REA analysis of the local retail executable found five references to
`$SF_Phone_End`. The examined native routines show that:

- `FUN_004a6760` clears `$SF_Phone_End` while opening the phone.
- `FUN_004a6860` first requires a phone state other than `-1` and an active
  state byte, then reads `$SF_Phone_End`. When the flag is set, it proceeds
  only if the phone UI state is `1` and the phone state is neither `0x17` nor
  `0x1c`; that path calls `FUN_004c3a00` and reports success.
- `FUN_004b71a0` and `FUN_004b7c00` set the flag on phone-operation paths.
- `FUN_004c9590` resets phone state and sets the flag.

In `FUN_004b71a0`, one observed path sets `$SF_Phone_End` to `1` after the
phone-operation queue count exceeds `3`, alongside updates to other phone
state. This establishes a native producer and a gated consumer for the flag;
it does not establish that either is called by opcode `0xFB`. The native
evidence is decompiler output and its control-flow recovery may be incomplete.
The earlier bounded retail progression probe stalled before its first story
choice while waiting on phone state; it has not yet been rerun with the
decoded script context.

Follow-up analysis traced the generic native dispatch to
`FUN_004497c0`, which indexes the executor's handler vector at `[ESI+0x26c]`.
The executor constructor `FUN_00447870` initializes that vector, and
`FUN_0044af50` registers handlers through `FUN_0041eeb0`. The registration
helper has 271 references across multiple routines; that reference set does
not identify which handler, if any, is assigned to index `0xFB`. The exact
retail handler and its behavior therefore remain unresolved, and no VM
implementation was changed.

## Verification performed

On Windows x64 with MSVC Release, the archive test executable was built and
run. The synthetic AFS/NPA and SG-NPA suites passed. The optional local
Steins;Gate archive smoke test also passed:

```text
N2System AFS/NPA archive tests passed
N2System SG-NPA archive tests passed
N2System optional archive sample: format=SG-NPA entries=414 cipher=
N2System optional archive sample passed: format=SG-NPA, 414 entries, 0 PNG headers, cipher=
```

`KotonohaN2SystemNsbVmTests.exe` was built and passed:

```text
N2System NsbVm tests passed
```

The script scan decoded the retail archive and reported:

```text
HIT script=nss/sg01_03.nsb pc=1050 line=1051 owner=chapter.main
  1048 line=1049 0x039[16]
  1049 line=1050 0x08e
  1050 line=1051 0x0fb
  1051 line=1052 0x08e
  1052 line=1053 0x0d1[$SF_Phone_End]
  1053 line=1054 0x0d0[INT][0]
  1054 line=1055 0x0c0
  1055 line=1056 0x098[label.if.1011]
HIT script=nss/sg01_12.nsb pc=1036 line=1037 owner=chapter.main
  ... same opcode/flag-check sequence ...
TOTAL scripts=207 opcode_fb=2 entries=414 format=SG-NPA
```

These are archive/parser and synthetic VM checks, not a successful retail
playthrough or a visual comparison. No retail executable was modified. No
commercial asset or decoded retail script was added to the repository.

## Remaining work and parity status

1. Identify the exact retail handler registered at index `0xFB` and determine
   its semantics and branch behavior; do not infer behavior from the opcode
   number or nearby flag checks.
2. Connect the confirmed bytecode operation to the native
   `$SF_Phone_End` transitions.
3. Implement only confirmed behavior, add a synthetic regression, and rerun
   the bounded retail progression through a real in-story choice.
4. Continue title-wide gameplay, save/resume, input, rendering, audio/video,
   and ending-path comparisons against the retail reference.

Steins;Gate is **not yet demonstrated fully playable or at 1:1 parity**.
Nukitashi, other Nitroplus titles, and the remaining games have not been
demonstrated fully playable or at 1:1 parity by this investigation. Keep
compatibility claims limited to the specific checks above.
