# Status da investigação retail de Steins;Gate

[English (US)](STEINSGATE_RETAIL_STATUS.md) | **Português (Brasil)**

Data do status: 2026-12-08. Este é um relatório delimitado da investigação,
não uma declaração de compatibilidade nem uma especificação completa do port.
Os archives retail e o executável original permanecem locais e não são
incluídos no Git.

## Escopo e descobertas

A investigação atual está focada no port N2System de Steins;Gate. O leitor de
NPA identificou a amostra local `nss.npa` como SG-NPA com 414 entradas. O
parser de scripts retail encontrou 207 entradas `.nsb`. O opcode `0xFB`
aparece duas vezes: em `nss/sg01_03.nsb` e `nss/sg01_12.nsb`, ambas sob
`chapter.main`. Os dois pontos têm a mesma sequência próxima:

```text
Wait [16]
0xFB (sem argumentos)
Variable [$SF_Phone_End]
Integer [0]
Equal
If [label...]
```

Portanto, o bytecode mostra uma verificação da flag de encerramento do
telefone logo após `0xFB`. Isso **não** estabelece o significado do opcode
nem o comportamento completo do desvio em execução. Em
`modules/vms/n2system/src/NsbVm.cpp`, `0xFB` não possui um caso dedicado;
atualmente cai no caminho genérico de opcode não suportado, que registra o
opcode e continua permissivamente. Nenhum comportamento foi adicionado para
`0xFB`, pois sua semântica retail ainda não foi confirmada.

A análise estática REA do executável retail local encontrou cinco referências
a `$SF_Phone_End`. As rotinas nativas examinadas mostram que:

- `FUN_004a6760` limpa `$SF_Phone_End` ao abrir o telefone.
- `FUN_004a6860` primeiro exige um estado do telefone diferente de `-1` e um
  byte de estado ativo; em seguida, lê `$SF_Phone_End`. Quando a flag está
  definida, só prossegue se o estado da interface do telefone for `1` e o
  estado do telefone não for `0x17` nem `0x1c`; esse caminho chama
  `FUN_004c3a00` e retorna sucesso.
- `FUN_004b71a0` e `FUN_004b7c00` definem a flag em caminhos de operação do
  telefone.
- `FUN_004c9590` reinicializa o estado do telefone e define a flag.

Em `FUN_004b71a0`, um caminho observado define `$SF_Phone_End` como `1` depois
que a contagem da fila de operações do telefone passa de `3`, junto com
atualizações de outros estados do telefone. Isso identifica um produtor nativo
e um consumidor com condições para a flag; não demonstra que algum deles seja
chamado pelo opcode `0xFB`. A evidência nativa é saída de decompilação, e a
recuperação do fluxo de controle pode estar incompleta. A tentativa delimitada
anterior de progressão retail parou antes da primeira escolha narrativa,
aguardando o estado do telefone; ela ainda não foi repetida com o contexto de
script decodificado.

A análise complementar rastreou o dispatch nativo genérico até
`FUN_004497c0`, que indexa o vetor de handlers do executor em `[ESI+0x26c]`.
O construtor do executor, `FUN_00447870`, inicializa esse vetor, e
`FUN_0044af50` registra handlers por meio de `FUN_0041eeb0`. O helper de
registro tem 271 referências em várias rotinas; esse conjunto não identifica
qual handler, se houver, está associado ao índice `0xFB`. Portanto, o handler
retail exato e seu comportamento continuam sem resolução, e a implementação
da VM não foi alterada.

## Verificações realizadas

No Windows x64 com MSVC Release, o executável de testes do archive foi
compilado e executado. As suítes sintéticas AFS/NPA e SG-NPA passaram. O teste
opcional do archive local de Steins;Gate também passou:

```text
N2System AFS/NPA archive tests passed
N2System SG-NPA archive tests passed
N2System optional archive sample: format=SG-NPA entries=414 cipher=
N2System optional archive sample passed: format=SG-NPA, 414 entries, 0 PNG headers, cipher=
```

`KotonohaN2SystemNsbVmTests.exe` foi compilado e passou:

```text
N2System NsbVm tests passed
```

A varredura de scripts decodificou o archive retail e informou:

```text
HIT script=nss/sg01_03.nsb pc=1050 line=1051 owner=chapter.main
  1048 line=1049 0x039[16]
  1049 line=1050 0x08e
  1050 line=1051 0x0fb
  1051 line=1052 0x08e
  1052 line=1053 0x0d1[$SF_Phone_End]
  1053 line=1054 0x0d0[INT][0]
  1054 line=1055 0x0c0
  1055 line=1056 0x098[label.if.1011]
HIT script=nss/sg01_12.nsb pc=1036 line=1037 owner=chapter.main
  ... mesma sequência de opcode/verificação da flag ...
TOTAL scripts=207 opcode_fb=2 entries=414 format=SG-NPA
```

Essas são verificações de archive/parser e da VM sintética, não uma partida
retail bem-sucedida nem uma comparação visual. O executável retail não foi
alterado. Nenhum asset comercial ou script retail decodificado foi adicionado
ao repositório.

## Trabalho restante e status de paridade

1. Identificar o handler retail exato registrado no índice `0xFB` e determinar
   sua semântica e o comportamento do desvio; não inferir o comportamento pelo
   número do opcode ou pelas verificações de flag próximas.
2. Relacionar a operação de bytecode confirmada às transições nativas de
   `$SF_Phone_End`.
3. Implementar somente o comportamento confirmado, adicionar uma regressão
   sintética e repetir a progressão retail delimitada até uma escolha narrativa
   real.
4. Continuar as comparações de jogabilidade, salvar/retomar, entrada,
   renderização, áudio/vídeo e caminhos até os finais contra a referência
   retail.

Ainda **não foi demonstrado que Steins;Gate seja totalmente jogável ou tenha
paridade 1:1**. Esta investigação também não demonstrou jogabilidade completa
nem paridade 1:1 para Nukitashi, outros títulos Nitroplus ou os demais jogos.
As declarações de compatibilidade devem permanecer limitadas às verificações
específicas acima.
