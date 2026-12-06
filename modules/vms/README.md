# Script virtual machines

**English (US)** | [Português (Brasil)](README.pt-BR.md)

The modules in this directory execute scripts independently of game presentation and archive decoding.

| Directory | Runtime | CMake target |
| --- | --- | --- |
| `amagami` | `Amagami::Vm` (SCF) | `kotonoha_vm_amagami` |
| `artemis` | `Artemis::AstVm` (AST / Lua-table scripts) | `kotonoha_vm_artemis` |
| `kag` | `Kotonoha::Vms::Kag` (KAG3 / KiriKiri tags) | `kotonoha_vm_kag` |
| `meo` | `Meo::Vm` (MEO XML / scenario VM) | `kotonoha_vm_meo` |
| `n2system` | `N2System::ScriptVm` | `kotonoha_vm_n2system` |
| `pmail` | `Pmail::Vm` | `kotonoha_vm_pmail` |
| `ponscripter` | `PonscripterLabel` / ONScripter VM | `kotonoha_vm_ponscripter` |
| `reallive` | `RealLive::Session` | `kotonoha_vm_reallive` |
| `renpy` | `Ddlc::Vm` | `kotonoha_vm_renpy` |
| `snow-radish` | `SnowRadish::Vm` (ADV3) | `kotonoha_vm_snow-radish` |
| `summer-radish` | `SummerRadish::Machine` | `kotonoha_vm_summer-radish` |
| `tjs2` | `TJS::tTJS` (TJS2 script engine) | `kotonoha_vm_tjs2` |

Each VM is a static CMake library linked by its game target. The common base is `Kotonoha::Vm` (`lib/include/Kotonoha/core/Vm.hpp`); `execute(budget)` delegates to `dispatch(budget)`. Execution budgets are advisory for runtimes that yield at interaction boundaries.

Keep script execution in VM modules and presentation, parsers, and game-specific platform logic in the corresponding port. Avoid cyclic dependencies between format readers and script interpreters. See [asset providers](../providers/README.md) and [ports](../../games/README.md).
