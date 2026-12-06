# Laboratório QA isolado — Kotonoha (School Days HQ)

[English (US)](README.md) | **Português (Brasil)**

Este laboratório fica **inteiramente em `tools/qa-lab/`** e orquestra testes
sintéticos e isolados do `SchoolDays` (inicialização, renderer, upscale/backend,
preset, fator, escala, persistência de configurações e verificação do transporte
MCP genérico da engine). Isto **não** substitui cenas retail, escolhas naturais,
playback audiovisual completo nem QA físico em hardware.

## Estrutura

```text
tools/qa-lab/
  lab_core.py       gerador de matriz, isolamento, execução e análise
  lab_cli.py        orquestração via linha de comando
  lab_mcp.py        servidor MCP stdio com 5 ferramentas de controle
  test_lab.py       testes unitários do laboratório e handshake MCP
  README.md         guia em inglês (en-US)
  README.pt-BR.md   este guia (pt-BR)
  state/            saídas locais ignoradas pelo Git
    runs/run-*/     caso, documents/, settings.json, logs, report.json
```

Todos os relatórios, `settings.json`, saves de fixture, binários copiados e logs
ficam estritamente em `tools/qa-lab/state/`. Os argumentos `--documents`,
`--config`, `--log` e o diretório de trabalho apontam para a rodada isolada, sem
alterar os 29 GPKs originais, `LxH.GPK`, saves pessoais ou o Git.

## Execução pelo terminal

```powershell
python tools/qa-lab/lab_cli.py check
python -m unittest discover -s tools/qa-lab -p test_*.py -v

# Execução rápida: 4 processos sintéticos isolados
python tools/qa-lab/lab_cli.py run --mode smoke --count 4 --parallel 2 --wait

# Matriz maior headless
python tools/qa-lab/lab_cli.py run --mode matrix --count 32 --parallel 2 --wait

# Somente quando nenhum SchoolDays.exe estiver aberto: GPU real, serial
python tools/qa-lab/lab_cli.py run --mode gpu --count 12 --parallel 1 --wait

# Consultar execuções assíncronas
python tools/qa-lab/lab_cli.py status --run-id run-xxxxxxxxxxxx
python tools/qa-lab/lab_cli.py report --run-id run-xxxxxxxxxxxx
python tools/qa-lab/lab_cli.py list
```

## Uso responsável

- Não execute o perfil `gpu` junto com uma sessão ativa de `SchoolDays.exe`.
- `--node 0` com fixture sintética é **smoke sintético**, não rota natural do HQ.
- Não apague recursivamente diretórios locais que contenham GPKs ou junctions
  para instalações comerciais; limpe apenas rodadas obsoletas em `state/runs/`.
