# Ferramentas do Kotonoha (`tools/`)

[English (US)](README.md) | **Português (Brasil)**

Todos os scripts de build, empacotamento, validação e desenvolvimento estão organizados por plataforma e responsabilidade:

| Diretório | Política de Linguagem | Conteúdo |
|---|---|---|
| `tools/windows/` | Somente PowerShell (`*.ps1`) | `BuildWindows.ps1`, `BuildWasm.ps1`, `PrepareVisualStudio.ps1`, `GenerateVisualStudioExports.ps1` |
| `tools/apple/` | Python (`*.py`) + fixture CMake | Scripts de macOS e iOS (`PrepareApple.py`, `BuildApple.py`, `BuildIOS.py`, `BuildMatrix.py`, `SmokeTestApps.py`, `StandardizeXcodePreActions.py`, `capture_menu.py`, `check_xcode_sources.py`, `check_xcode_presence.py`, `check_renpy_apple_bundle.py`, `test_nested_python_bundle.cmake`) |
| `tools/android/` | Scripts Python (`*.py`) | Driver Gradle e validações Android (`BuildAndroid.py`, `check_android_neon.py`, `check_school_days_apk.py`, `make_school_days_setup_fixture.py`, `test_school_days_launcher_strings.py`, além de `s0-spike/`) |
| `tools/linux/` | Somente Python (`*.py`) | Driver de build CMake/CTest/CPack para Linux (`BuildLinux.py`) |
| `tools/web/` | Python (`*.py`) e Node (`*.js`) | Driver genérico de build WASM para Linux/macOS (`BuildWasm.py`), servidor HTTP Range, geradores de manifesto/ícones PWA, checagens Asyncify/disco e testes web |
| `tools/brand/` | Python (`*.py`) | Gerador canônico de ícones/splash da marca e testes de regressão |
| `tools/checks/` | Python (`*.py`) | Validadores multiplataforma de metadados, higiene, VFS, CPack, Visual Studio e contratos de ports |
| `tools/qa-lab/` | Python (`*.py`) | Laboratório sintético de QA e harness MCP do School Days |
| `tools/schooldays_lxh/` | Documentação | Documentação do overlay LxH local do School Days |
| `tools/schooldays_parity/` | Python (`*.py`) | Ferramentas de análise de paridade retail do School Days |
