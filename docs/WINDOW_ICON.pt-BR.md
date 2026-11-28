# Ícone da janela

A Kotonoha centraliza a identidade visual da janela na engine. Portas de jogos
nunca chamam `SDL_SetWindowIcon` diretamente: elas descrevem um ícone e a
engine o aplica uma vez, quando a janela SDL é criada.

## API

`Kotonoha::Runtime::windowIcon()` retorna um `Kotonoha::WindowIcon`:

| Campo | Significado |
|---|---|
| `assetId` | Id lógico resolvido por `AssetProvider` (overlays e cache funcionam). Tentado primeiro. |
| `path` | Caminho direto no sistema de arquivos, usado quando `assetId` está vazio ou não pode ser decodificado. |

`Kotonoha::Engine::setWindowIcon(const std::string &assetId)` troca o ícone em
tempo de execução a partir de um id de `AssetProvider`. Retorna `false` e mantém
o ícone anterior quando o asset não pode ser decodificado.

## Ordem de resolução

1. O descritor `windowIcon()` do runtime.
2. `assets/icon.png` dos diretórios de assets da engine (`FileResolver::findEngineAsset`).
3. Um aviso no log; o jogo ainda inicia.

O `Runtime::windowIcon()` padrão prefere `icons/<game>.png`, usando
`gameTitle()` do runtime (ou `name`) sanitizado para letras, dígitos, `-` e `_`.
Um arquivo complementar opcional `icons/<game>-64.png` é registrado com
`SDL_AddSurfaceAlternateImage` para telas de alta densidade. Entradas ICO, PNG e
BMP são decodificadas por `MediaDecoder`, o mesmo caminho RGBA neutro usado por
todas as outras imagens da engine.

`games/school-days/src/SchoolDaysRuntime.cpp` sobrescreve o hook para usar
`assets/SchoolDays.ico`, de propriedade do fork; todas as outras portas usam o
ícone de marca compartilhado.

## Adicionando um ícone específico de jogo

Coloque um PNG nos assets da engine distribuídos em `assets/icons/<game>.png`
(disponível também via `--asset-overlay`). Nenhum código de porta é necessário
quando o título corresponde. Caso contrário, sobrescreva o hook:

```cpp
Kotonoha::WindowIcon windowIcon() const override { return {"MY_ICON_ID", {}}; }
```

Mantenha dados comerciais de jogos fora do Git; apenas assets pertencentes à
engine devem estar em `assets/`.
