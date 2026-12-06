# Padrão de debug, tradução e dublagem dos ports

[English (US)](PORT_DEBUG_INTEGRATION.md) | **Português (Brasil)**

Todos os jogos devem utilizar o **mesmo inspetor de assets, editor de tradução
e applet de dublagem** do Kotonoha. O código específico dos motores deve
ficar apenas nos adaptadores `Runtime` e `AssetProvider`.

## Regras de integração

- **Assets:** implementar `listAsset`, `containsAsset` e `readAsset`
  com IDs lógicos estáveis. O Kotonoha cuida dos overlays, da exportação
  dos bytes originais/efetivos e dos previews. Provedores de arquivos
  compactados devem listar seus índices sem carregar todos os dados.
- **Nodos:** publicar cenários ou scripts em `debugNodes`, com referências
  aos assets usados. A navegação em `debugJumpToNode` deve validar destinos.
  A chave `debugNodeCatalogKey` informa quando é necessário recarregar.
- **Tradução:** publicar textos originais por rota em
  `translationSources`; nomes, falas e escolhas correntes em
  `activeTranslationKeys`. A apresentação usa
  `GetTranslation().text(rota, original)` com a mesma rota do editor.
- **Dublagem:** `debugSceneAudio` fornece ID lógico, personagem e fala
  original. Música/efeitos não devem receber um personagem inventado. O
  applet usa `AssetProvider` e notificações de alteração de overlay.
- **Interface:** F10 exibe scripts e assets, inclusive jogos sem nodos
  próprios. F7 apresenta as rotas e falas. A dublagem inclui uma busca
  opcional por arquivos de áudio do provider.

## Cobertura das 16 aplicações

| Jogo | Runtime Nativo | Observação |
| --- | --- | --- |
| Amagami | AmagamiRuntime | Disco PS2 / CPK Vita e IDs virtuais indexados de voz/música/SE |
| Artemis | ArtemisRuntime | Nodos de script PFS/AST, rotas de tradução e vozes |
| DDLC | Ddlc::GameRuntime | Labels Ren'Py, textos e canais ativos do mixer |
| Example | Fallback VNManager | Sem catálogo nativo próprio |
| Katawa Shoujo | Ddlc::GameRuntime | Compartilha o runtime Ren'Py com o DDLC |
| Kirikiri | KirikiriRuntime | Scripts KAG/SCN, cenas visuais e callbacks de voz |
| LucaSystem | LucaSystemRuntime | Cenas PAK e depurador por instrução |
| Miss Each Other (MEO) | SummerRuntime | Cenas e scripts XML do MEO |
| N2System | N2Runtime | Capítulos NsScript nativos ou delegação Ponscripter |
| Pure Mail | PmailRuntime | Índice PAK de scripts e strings originais da VM |
| Ponscripter | PonscripterRuntime | Integração nativa com a VM PONscripter |
| RealLive | RealLiveRuntime | Integração de cenários e vozes |
| School Days | SchoolDaysRuntime | Integração visual, rotas KTRF e cenas de áudio |
| Snow Radish Vacation | SnowRuntime | Rotas de objetos de script, vozes e escolhas |
| Summer Radish Vacation | SummerRuntime | Integração de scripts/cenas e tradução |
| Zero no Tsukaima | ZeroRuntime | Cenas de script em disco, IDs de voz e escolhas |

## Auditoria automatizada

```sh
python3 tools/checks/check_debug_bridge.py
python3 tools/checks/check_port_debug_contracts.py
```

O teste `check_port_debug_contracts.py` exige um mapeamento para cada
jogo registrado em `ProjectManifest.json`. O CI também compila e executa
os testes C++17 isolados do catálogo de áudio e de nodos do LucaSystem.

**Limitação:** esses testes verificam contratos de código e pequenas
funcionalidades isoladas. Não substituem a compilação integral do projeto,
a execução de cada motor, nem os testes com dados originais. Um asset pode
ser listado corretamente mesmo quando seu formato ainda não é decodificado
pelo jogo. Novos ports devem preservar essas distinções.
