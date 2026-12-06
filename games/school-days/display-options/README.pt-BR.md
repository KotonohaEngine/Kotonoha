# Arte customizada de Display Options do School Days

[English (US)](README.md) | **Português (Brasil)**

A página customizada de Display Options no Windows requer **arquivos PNG/CMAP externos de autoria do usuário** no caminho `System/Option/` deste diretório. Nenhuma arte comercial é distribuída.

- `Option_Display.png` e `Option_Display_Chip.png` compõem o painel/atlas customizado.
- Arquivos CMAP correspondentes são obrigatórios; `display_options_controls.json` documenta as 22 regiões de controle.
- General/Sound continuam usando os CMAPs originais do jogo. Não altere `Packs/System.GPK`.
- Recompile o alvo Windows `SchoolDays` para sincronizar `overlay/` ao lado do executável (alvo CMake `SchoolDaysOptionAssets`). Se `--asset-overlay` for selecionado explicitamente, forneça esses arquivos nesse overlay.

Consulte a [investigação original](../docs/configuration/DISPLAY_OPTIONS_USER_ART_2026-11-05.md) e os [metadados de configuração](../docs/configuration/display-options/README.pt-BR.md).
