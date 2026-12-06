# Ponscripter — auditoria de paridade e plano de implementação

Data: 2026-12-03. Base: branch `dev` do Kotonoha. Referência: [sekaiproject/ponscripter-fork](https://github.com/sekaiproject/ponscripter-fork), branch master. Escopo: VM, provider e runtime; não incluir assets comerciais. Preservar C++17, SDL3 e arquitetura MIT; upstream GPL-2.0-or-later: não transplantar código.

## Inventário de comandos

Comparação estática das chaves de dispatch em [ScriptParser.cpp](https://github.com/sekaiproject/ponscripter-fork/blob/master/src/ScriptParser.cpp) e [PonscripterLabel.cpp](https://github.com/sekaiproject/ponscripter-fork/blob/master/src/PonscripterLabel.cpp) com `modules/vms/ponscripter/src/PonscripterCommands.cpp`. Chaves duplicadas são deduplicadas; registro não equivale a implementação e aliases não são funcionalidades independentes.

- Chaves upstream: 348.
- Chaves locais: 282.
- Interseção: 266.
- Não registradas: 82.

### Ausentes do dispatch local (lista nominal)

`checkpage`, `endroll`, `exec_dll`, `getcursor`, `getcursorpos`, `getenter`, `getfunction`, `getinsert`, `getlog`, `getpage`, `getpageup`, `getreadlang`, `getreg`, `getret`, `gettab`, `gettag`, `gettext`, `gettextspeed`, `getversion`, `getzxc`, `h_breakstr`, `h_centreline`, `h_indentstr`, `h_ligate`, `h_speedpercent`, `h_textextent`, `h_textheight`, `humanorder`, `indent`, `input`, `isdown`, `ispage`, `isskip`, `jumpb`, `jumpf`, `langall`, `langen`, `langjp`, `loadgosub`, `logsp`, `logsp2`, `logsp2utf`, `loopbgm`, `loopbgmstop`, `lr_trap`, `maxkaisoupage`, `movemousecursor`, `nsadir`, `ofscopy`, `ofscpy`, `repaint`, `roff`, `rubyoff`, `rubyon`, `sar`, `savedir`, `say`, `selectbtnwait`, `shell`, `showlangen`, `showlangjp`, `soundpressplgin`, `sp_rgb_gradation`, `spclclk`, `spi`, `split`, `splitstring`, `spreload`, `steamsetachieve`, `tachistate`, `tateyoko`, `textbtnwait`, `texthide`, `textshow`, `transmode`, `trap`, `useescspc`, `usewheel`, `vsp2_when`, `vsp_when`, `watch_var`, `zenkakko`.

### Registrados, mas candidatos a implementação parcial ou ausente

Busca conservadora por literal do nome no corpo do handler. Pode sinalizar falsos positivos em famílias (por exemplo mov3–mov10) e não detecta lógica incompleta que mencione o nome. Revisão semântica e testes são obrigatórios.

| Handler | Candidatos |
| --- | --- |
| cmdLifecycle | `nsaoffset`, `humanz`, `filelog`, `labellog`, `kidokuskip`, `kidokumode`, `mode_ext`, `mode_saya`, `mode_wave_demo` |
| cmdVars | `mov3`, `mov4`, `mov5`, `mov6`, `mov7`, `mov8`, `mov9`, `mov10`, `sin`, `cos`, `tan`, `fileexist` |
| cmdEffects | `effectblank` |
| cmdTextAndWindow | `h_rendering`, `prendering`, `h_fontstyle`, `pfontstyle`, `h_defwindow`, `pdefwindow`, `h_usewindow`, `pusewindow`, `h_usewindow3`, `pusewindow3`, `h_locate`, `plocate`, `pligate`, `pbreakstr`, `pindentstr`, `pcenterline`, `pspeedpercent`, `bidirect`, `gettextextent`, `gettextheight`, `localestring`, `setwindow2`, `defaultspeed`, `defaultfont`, `automode`, `autoclick`, `locate`, `clickstr`, `linepage`, `linepage2`, `shadedistance` |
| cmdButtonsAndInput | `exbtn_d`, `btntime`, `btntime2`, `btndown`, `transbtn`, `resettimer`, `gettimer`, `getbtntimer`, `cellcheckspbtn`, `cellcheckexbtn`, `existspbtn` |
| cmdAudioAndVideo | `mp3fadein`, `dwaveplay`, `dwaveplayloop`, `clickvoice`, `selectvoice`, `menuselectvoice` |
| cmdMenusAndSystem | `menusetwindow`, `lookbackcolor`, `lookbacksp`, `menu_automode`, `menu_click_def`, `menu_click_page`, `menu_waveon`, `menu_waveoff`, `saveon`, `saveoff`, `getscreenshot`, `deletescreenshot`, `lsp_savethumb` |

### Interseção nominal (não certificada)

`abssetcursor`, `add`, `allsp2hide`, `allsp2resume`, `allsphide`, `allspresume`, `amsp`, `amsp2`, `arc`, `atoi`, `autoclick`, `automode`, `automode_time`, `avi`, `bar`, `barclear`, `bg`, `bgcopy`, `bgcpy`, `bgm`, `bgmonce`, `bgmstop`, `bgmvol`, `bidirect`, `blt`, `br`, `br2`, `break`, `btn`, `btndef`, `btndown`, `btntime`, `btntime2`, `btnwait`, `btnwait2`, `caption`, `cell`, `cellcheckexbtn`, `cellcheckspbtn`, `chvol`, `cl`, `click`, `clickstr`, `clickvoice`, `cmp`, `cos`, `csel`, `cselbtn`, `cselgoto`, `csp`, `csp2`, `date`, `debugtablegoto`, `dec`, `defaultfont`, `defaultspeed`, `definereset`, `defmp3vol`, `defsevol`, `defsub`, `defvoicevol`, `delay`, `deletescreenshot`, `dim`, `div`, `draw`, `drawbg`, `drawbg2`, `drawclear`, `drawfill`, `drawsp`, `drawsp2`, `drawsp3`, `drawtext`, `dwave`, `dwaveload`, `dwaveloop`, `dwaveplay`, `dwaveplayloop`, `dwavestop`, `effect`, `effectblank`, `effectcut`, `end`, `erasetextwindow`, `exbtn`, `exbtn_d`, `existspbtn`, `fileexist`, `filelog`, `for`, `game`, `getbgmvol`, `getbtntimer`, `getcselnum`, `getcselstr`, `getmousepos`, `getmp3vol`, `getparam`, `getscreenshot`, `getsevol`, `getspmode`, `getspsize`, `gettextextent`, `gettextheight`, `gettimer`, `getvoicevol`, `globalon`, `gosub`, `goto`, `h_defwindow`, `h_fontstyle`, `h_locate`, `h_mapfont`, `h_rendering`, `h_usewindow`, `h_usewindow3`, `humanz`, `if`, `inc`, `intlimit`, `isfull`, `itoa`, `itoa2`, `kidokumode`, `kidokuskip`, `labellog`, `ld`, `len`, `linepage`, `linepage2`, `loadgame`, `localestring`, `locate`, `lookbackbutton`, `lookbackcolor`, `lookbackflush`, `lookbacksp`, `lsp`, `lsp2`, `lsph`, `lsph2`, `menu_automode`, `menu_full`, `menu_window`, `menuselectcolor`, `menuselectvoice`, `menusetwindow`, `mid`, `mod`, `mode_ext`, `mode_saya`, `mode_wave_demo`, `monocro`, `mov`, `mov10`, `mov3`, `mov4`, `mov5`, `mov6`, `mov7`, `mov8`, `mov9`, `movl`, `movz`, `mp3`, `mp3fadeout`, `mp3loop`, `mp3save`, `mp3stop`, `mp3vol`, `mpegplay`, `msp`, `msp2`, `mul`, `nega`, `next`, `notif`, `ns2`, `ns3`, `nsa`, `numalias`, `pbreakstr`, `pcenterline`, `pdefwindow`, `pfontstyle`, `pindentstr`, `play`, `playonce`, `playstop`, `pligate`, `plocate`, `pmapfont`, `prendering`, `pretextgosub`, `print`, `prnum`, `prnumclear`, `pspeedpercent`, `pusewindow`, `pusewindow3`, `puttext`, `quake`, `quakex`, `quakey`, `reset`, `resettimer`, `return`, `rmenu`, `rmode`, `rnd`, `rnd2`, `savefileexist`, `savegame`, `savename`, `savenumber`, `saveoff`, `saveon`, `savescreenshot`, `savescreenshot2`, `savetime`, `select`, `selectcolor`, `selectvoice`, `selgosub`, `selnum`, `setcursor`, `setwindow`, `setwindow2`, `setwindow3`, `sevol`, `shadedistance`, `sin`, `skip`, `skipoff`, `spbtn`, `spstr`, `stop`, `stralias`, `strsp`, `sub`, `systemcall`, `tablegoto`, `tablegoto1`, `tal`, `tan`, `texec`, `textclear`, `textgosub`, `textoff`, `texton`, `textspeed`, `time`, `transbtn`, `underline`, `versionstr`, `voicevol`, `vsp`, `vsp2`, `wait`, `waittimer`, `wave`, `waveloop`, `wavestop`, `windowback`, `windoweffect`.

## Matriz de subsistemas e critérios

| Prioridade | Subsistema | Trabalho necessário / verificação |
| --- | --- | --- |
| P0 | ScriptParser, ScriptHandler, expression, encoding | Despacho, expressões, coerção, aliases, comandos de texto, marcadores ~, lógica de leitura e callbacks; testar UTF-8, CP932 e scripts malformados. |
| P0 | Estado e persistência | Variáveis, limites persistentes, histórico, kidoku, saves, loadgosub, saveon/off; preservar leitura de saves antigos; comparar formato original separadamente. |
| P0 | Texto, Fontinfo, PonscripterLabel_text | Janelas proporcionais, aliases h_/p_, fontes, métricas reais, quebra/indentação, ruby, idiomas, texto vertical, tags e espera no meio da linha; testar layout com fontes controladas. |
| P0 | Input, event, rmenu | Botões e timeout, teclas, cursor, trap, menus, lookback e escolhas; testar mouse, teclado, toque e retorno do modal. |
| P1 | AnimationInfo, DirtyRect, image, effects | Estado de sprites, camadas, regiões, screenshots, efeitos breakup/cascade/trig, gradientes e texto renderizado em sprites; comparar pixels e tempos. |
| P1 | sound, AVIWrapper, MadWrapper | Canais carregados, loopbgm com intro, fades, eventos de voz e formatos; callbacks de conclusão, persistência e sincronização. |
| P1 | DirectReader, SarReader, NsaReader, DirPaths | SAR/NSA/NS2/NS3, compressão e precedência de montagem, diretórios; fixtures independentes, validação de limites, caminhos e busca case-insensitive. |
| P2 | Ponscripter.cpp, mensagens, integração de plataforma | CLI, configuração, idioma, fullscreen, registro e integrações opcionais. Comandos shell/exec_dll devem ser tratados por política de host, nunca execução arbitrária padrão; Steam por adaptador explícito. |
| P2 | Builds e qualidade | Linux/macOS/Windows, iOS/Android/WASM, testes sintéticos e comparação de jogos legalmente obtidos. Sem alegação de compatibilidade universal. |

## Ordem de execução

1. Registrar este inventário antes de mudar o motor.
2. Implementar consultas e aliases de comportamento verificável; cobrir regressões C++17.
3. Completar operações de variáveis/strings, temporizadores, fluxo e persistência.
4. Implementar estado de texto, configuração de fonte, input e menus com callbacks reais.
5. Completar compositor, áudio, arquivos e integração com host; testar fixtures e diferenças de plataforma.
6. Executar CI, comparar cenas e marcar cada item concluído somente com evidência. Não usar no-ops para inflar cobertura.

## Limitações da auditoria

Inventário de despacho, não auditoria linha a linha de toda a semântica. A documentação local `games/ponscripter/STATUS.md` confirma implementação prévia de vários comandos, assets e menus, mas também divergências de compositor, texto e builds. Esta lista não substitui testes diferenciais nem certifica formatos proprietários, efeitos ou todos os jogos. A primeira implementação será registrada em commit separado.


## Primeira etapa de implementação

- Novos registros com execução: `split`, `isskip`, `gettextspeed`, `gettext`, `getlog`, `checkpage`, `ispage`, `tachistate`, `roff`, `repaint`.
- Handlers antes incompletos: `sin`, `cos`, `tan`, `fileexist`, `resettimer`, `gettimer`, `getbtntimer`; correção de `waittimer` absoluto.
- Testes sintéticos adicionados; CI configurado para pull requests a dev. Execução ainda não confirmada.
- Limitações: `fileexist` consulta existência lógica, não tamanho não zero; `repaint` solicita redraw via host, não flush SDL2 síncrono; consultas de texto usam representação atual do VM sem idiomas separados; `isskip` não contempla Ctrl; temporizadores usam delta de atualização; a etapa seguinte acrescenta a persistência em slots. A compatibilidade de formatos de save do upstream não foi implementada.
- Esta etapa é parcial; todos os demais itens do inventário permanecem abertos até implementação e testes.

## Segunda etapa de implementação

- Saves: campos opcionais retrocompatíveis V1 para histórico, timers, espera de botões, assets de áudio carregados, strings e arrays (incluindo dimensões e células não nulas); arquivos antigos continuam legíveis. Não é o formato binário nativo do Ponscripter.
- Arrays: validação exata de rank e limites, checagem de overflow e teto de alocação por array e total.
- Áudio: `dwaveplay`, `dwaveplayloop`, correção de `dwaveload` e `dwavestop`. O host carrega o asset sob demanda, não pré-decodifica áudio. `loopbgm` e espera de conclusão de voz ainda pendentes.
- Input: `btntime`, com resultado -2 no timeout normal e 0 no modo automático; preservação da espera após save/load. `btntime2` e modo usewheel ainda pendentes.
- Diagnóstico: comandos desconhecidos ou registrados sem implementação são registrados no log do runtime com posição da instrução, deduplicados por script.
- Regressões adicionadas para as funcionalidades acima e preservação dos campos opcionais.
- Validação: primeira etapa passou o workflow Ponscripter VM regressions (Linux/macOS, sanitizers e smoke CMake); os commits subsequentes requerem suas próprias execuções de CI. A verificação geral de inicialização apresentou falha independente em tools/web/test_web_locales.js (mock DOM sem dialog.addEventListener). Não há certificação de jogos comerciais ou todos os dispositivos.

Os 72 nomes upstream ainda ausentes da tabela local, bem como handlers parciais, permanecem no backlog de paridade. A matriz inicial deve ser interpretada como inventário estático; os nomes implementados nesta e na primeira etapa são as exceções explicitadas acima.


## Terceira etapa — controles e compositor (PR #104)

- Sprites: bancos primário e secundário independentes, IDs simultâneos, transformações relativas/absolutas, visibilidade condicionada ao modo automático, ordem dos personagens, humanz, intervalos de limpeza e visibilidade. Os campos novos são opcionais em saves V1, com migração dos slots que armazenavam o banco secundário junto do primário.
- Texto: setwindow2, humanorder, autoclick, maxkaisoupage, lookbackflush, janelas proporcionais nomeadas h_defwindow/pdefwindow e h_usewindow/pusewindow (incluindo variantes 3), separação entre ocultação da janela e ocultação do texto, mapeamento de oito fontes e tamanho por span. Geometria e ocultação da janela são persistidas. A composição ainda não equivale à tipografia original (quebra, kerning, ruby e idiomas).
- Fluxo: jumpb/jumpf, gettag, zenkakko e splitstring; intlimit efetivo e savetime com quatro destinos e extensão local de cinco.
- Input: getcursor, getpage, getpageup, getenter, gettab, getfunction, getinsert, getzxc, usewheel, useescspc, spclclk, isdown e btndown, com roteamento SDL3 e persistência da captura.
- Áudio: loopbgm/loopbgmstop usam intro e trecho repetido no player PCM; mp3save não inicia loop; mp3fadeout aplica ganho decrescente no host e espera na VM. Posição exata no áudio após save/load ainda não certificada.
- Testes sintéticos de regressão para as alterações acima. Linux/macOS, GCC/Clang, ASan/UBSan e runtime CMake foram aprovados em revisões intermediárias; cada novo commit exige validação própria.
- Limitações: ordem e alpha do compositor ainda precisam de comparação pixel a pixel; semântica de todos os handlers parciais, suporte de plataformas e jogos comerciais não certificada. Não incorporar código GPL nem executar comandos externos arbitrários.

### Inventário nominal atualizado

- Upstream: 348 nomes únicos.
- Kotonoha: 317 nomes registrados (inclui extensões locais).
- Interseção: 301 nomes.
- Ausentes: 47 (25 nomes a menos que no fim da segunda etapa).
- A interseção não é percentual de compatibilidade semântica.

`endroll`, `exec_dll`, `getcursorpos`, `getreadlang`, `getreg`, `getret`, `getversion`, `h_breakstr`, `h_centreline`, `h_indentstr`, `h_ligate`, `h_speedpercent`, `h_textextent`, `h_textheight`, `indent`, `input`, `langall`, `langen`, `langjp`, `loadgosub`, `logsp`, `logsp2`, `logsp2utf`, `lr_trap`, `movemousecursor`, `nsadir`, `ofscopy`, `ofscpy`, `rubyoff`, `rubyon`, `sar`, `savedir`, `say`, `selectbtnwait`, `shell`, `showlangen`, `showlangjp`, `soundpressplgin`, `sp_rgb_gradation`, `spi`, `spreload`, `steamsetachieve`, `tateyoko`, `textbtnwait`, `transmode`, `trap`, `watch_var`.

O inventário original acima permanece como referência histórica. Não considerar a paridade concluída até eliminar os itens restantes, verificar os handlers parciais e realizar testes diferenciais de VM, gráficos, áudio, arquivos e saves em relação ao upstream.
