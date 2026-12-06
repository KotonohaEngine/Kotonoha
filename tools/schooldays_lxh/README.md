# School Days HQ L×H — local staging helper (Windows)

**English (US)** | [Português (Brasil)](README.pt-BR.md)

This helper **does not distribute** the L×H patch. It requires a private overlay
directory supplied by the user and never modifies the retail executable, GPKs,
saves, DLLs, or third-party repository files.

## Profile layout

- Executable: `build/school-days-dev-control4/games/school-days/Release/SchoolDays.exe`.
- Default overlay folder: `<Release>/display-options`, recognized by
  `SchoolDaysAssets.cpp::SelectDisplayOptionsOverlay`.
- L×H ON content: seven ORS scripts in `Script/English/05`, seven PNG cards, and
  seven WMV/OGG pairs in `LxH`, staged strictly inside the local build tree.
- Original English GPK preserved: the seven extended scene scripts are replaced
  in memory via Asset Overlay while all other endings read their original ORS.

## Persistent L×H ON/OFF runtime toggle (without deleting files)

`SchoolDays.exe` accepts `--lxh on`, `--lxh off`, or `--lxh auto`. Close the
game before switching modes; the selection is locked at session startup so
scripts never swap mid-ending or mid-save.

```powershell
$release = 'build/school-days-dev-control4/games/school-days/Release'
& "$release/SchoolDays.exe" --lxh off   # Original HQ without LxH epilogues
& "$release/SchoolDays.exe" --lxh on    # HQ + LxH (requires all 28 files)
& "$release/SchoolDays.exe" --lxh auto  # Auto-detects complete package
```

The choice is persisted in `LxH.mode` inside the active documents profile (when
`--documents` is passed, inside that isolated directory). Passing `--no-config`
applies the requested mode only for that run. When `LxH.mode` is absent, `auto`
is used.

## Stage or remove the private overlay on disk

```powershell
$release = 'build/school-days-dev-control4/games/school-days/Release'
$patch   = 'path/to/private-lxh-overlay'
python tools/schooldays_lxh/install_local_l4.py --release $release --enable $patch
python tools/schooldays_lxh/install_local_l4.py --release $release --status
python tools/schooldays_lxh/install_local_l4.py --release $release --disable
```

The script verifies each asset's SHA-256 and records a local manifest so
`--disable` removes only its 28 staged files without overwriting unrelated files.
Prefer `SchoolDays.exe --lxh off` to toggle L×H without removing staged files,
and always isolate automated QA runs with `--documents`.
