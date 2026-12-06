# School Days HQ L×H — instalação local na L4 (Windows)

[English (US)](README.md) | **Português (Brasil)**

Este procedimento **não distribui** o patch L×H. Requer a pasta privada
montada pelo próprio usuário. Não altera EXE comercial, GPKs, saves, DLLs nem
qualquer recurso de terceiros no repositório.

## Perfil usado

- Executável: `build/school-days-dev-control4/games/school-days/Release/SchoolDays.exe`.
- Pasta de overlay padrão: `<Release>/display-options`, reconhecida pela
  `SchoolDaysAssets.cpp::SelectDisplayOptionsOverlay`.
- Conteúdo L×H ON: sete ORS em `Script/English/05`, sete cartões PNG e
  sete pares WMV/OGG em `LxH`. Esse conteúdo fica **somente na pasta build**.
- GPK original inglês preservado: os arquivos das sete cenas são substituídos
  em memória pelo Asset Overlay. Os outros finais seguem com seu ORS original.
- As opções gráficas da L4 em `System/Option` permanecem inalteradas.

## Controle L×H ON/OFF persistente (sem remover arquivos)

`SchoolDays.exe` aceita `--lxh on`, `--lxh off` ou `--lxh auto`. Feche o jogo
antes de trocar o modo; a seleção é fixada no início da sessão para não trocar
roteiros durante um final ou save.

```powershell
$release = 'build/school-days-dev-control4/games/school-days/Release'
& "$release/SchoolDays.exe" --lxh off   # HQ original, sem os epílogos
& "$release/SchoolDays.exe" --lxh on    # HQ + L×H, exige os 28 arquivos
& "$release/SchoolDays.exe" --lxh auto  # detecta o pacote completo
```

A escolha é guardada em `LxH.mode` na raiz do perfil de documentos (ao passar
`--documents`, fica nesse diretório isolado). A próxima execução sem `--lxh` lê
a escolha anterior. `--no-config` usa o modo solicitado **somente para aquela
execução**. Se `LxH.mode` não existir, vale `auto`.

## Instalar ou retirar fisicamente o overlay privado

```powershell
$release = 'build/school-days-dev-control4/games/school-days/Release'
$patch   = 'path/to/private-lxh-overlay'
python tools/schooldays_lxh/install_local_l4.py --release $release --enable $patch
python tools/schooldays_lxh/install_local_l4.py --release $release --status
python tools/schooldays_lxh/install_local_l4.py --release $release --disable
```

O utilitário verifica o SHA-256 de cada recurso e grava um manifesto local para
remover somente seus 28 arquivos no comando `--disable`. Prefira
`SchoolDays.exe --lxh off` para alternar sem remover arquivos. Para automação/QA,
sempre aponte `--documents` para um diretório isolado para não alterar saves
pessoais.
