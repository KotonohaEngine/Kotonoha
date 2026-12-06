# Isolated QA Lab — Kotonoha (School Days HQ)

**English (US)** | [Português (Brasil)](README.pt-BR.md)

This harness lives **entirely under `tools/qa-lab/`** and orchestrates fast,
reproducible, isolated `SchoolDays` test runs (startup, renderer selection,
upscaler backend/preset/factor, window scale, settings persistence, and generic
engine MCP transport checks). It **does not** certify full retail scenes,
natural route choices, human-verified audio/video playback, or physical device
QA.

## Layout

```text
tools/qa-lab/
  lab_core.py       matrix generator, directory isolation, runner, analyzer
  lab_cli.py        command-line orchestration
  lab_mcp.py        stdio MCP server exposing 5 lab control tools
  test_lab.py       unit tests and MCP handshake verification
  README.md         this guide (en-US)
  README.pt-BR.md   Portuguese guide (pt-BR)
  state/            git-ignored local run outputs
    runs/run-*/     per-case documents/, settings.json, logs, report.json
```

All reports, `settings.json`, synthetic fixture saves, staged binaries, and logs
stay inside `tools/qa-lab/state/`. Every case runs with isolated `--documents`,
`--config`, `--log`, and working directory, leaving retail GPKs, `LxH.GPK`,
personal saves, and Git untouched.

## Running from the terminal

```powershell
python tools/qa-lab/lab_cli.py check
python -m unittest discover -s tools/qa-lab -p test_*.py -v

# Quick synthetic smoke run (4 isolated processes)
python tools/qa-lab/lab_cli.py run --mode smoke --count 4 --parallel 2 --wait

# Larger headless settings matrix
python tools/qa-lab/lab_cli.py run --mode matrix --count 32 --parallel 2 --wait

# Real GPU serial run (only when no SchoolDays.exe instance is running)
python tools/qa-lab/lab_cli.py run --mode gpu --count 12 --parallel 1 --wait

# Inspect background runs
python tools/qa-lab/lab_cli.py status --run-id run-xxxxxxxxxxxx
python tools/qa-lab/lab_cli.py report --run-id run-xxxxxxxxxxxx
python tools/qa-lab/lab_cli.py list
```

## Responsible use

- Never run `gpu` mode while an interactive `SchoolDays.exe` session is open.
- `--node 0` against synthetic fixtures is a **synthetic smoke check**, not a
  natural HQ ending playthrough.
- Never run blanket recursive deletes on local directories holding retail GPKs
  or junctions; clean up only obsolete runs under `state/runs/`.
