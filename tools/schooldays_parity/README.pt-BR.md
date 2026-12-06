# School Days HQ — utilitários offline de análise de paridade

[English (US)](README.md) | **Português (Brasil)**

Este diretório mantém **ferramentas offline e somente-leitura** para investigar
os recursos originais do jogo comercial. Ele não fornece mais um servidor MCP
específico do School Days, protocolo TCP próprio nem ponte de controle de
processo.

## O MCP pertence à engine Kotonoha

A única implementação MCP suportada é `lib/src/mcp/MCPServer.cpp`.
Ative-a explicitamente com `--mcp` (stdio) ou com a opção opt-in de socket
loopback da engine; consulte a ajuda de linha de comando. **Não** execute nem
recrie `schooldays_parity.server`, `SchoolDaysDevBridge` ou um listener na
antiga porta 47321. Eles foram removidos; configurações locais antigas devem ser
descartadas.

A engine controla o despacho de ferramentas MCP, restrições de sistema de
arquivos e transporte. School Days é apenas mais um jogo Kotonoha e não cria um
segundo servidor.

## Utilitários offline remanescentes

- `audit_retail_assets.py`: verificação offline de referências de assets ORS
  contra um diretório local de GPKs informado pelo usuário. Não executa o binário
  original.
- `compare.py`: comparação de imagens estáticas e estatísticas de quadros baseada
  em Pillow.
- `trace_original_session.py` (local/privado, se presente): script observador
  antigo para pesquisa; **não** faz parte da engine nem é um controlador MCP
  suportado.

Os antigos `server.py`, `controllers.py`, `parity.py` e `mcp-servers*.json`
foram removidos intencionalmente. O socket genérico da engine fala o mesmo
protocolo JSON-RPC/MCP do transporte stdio, e **não** o protocolo antigo
`hello`/`click`/`get_scene`.

Arquivos GPK comerciais, DLLs proprietárias e saves do usuário devem ser
fornecidos exclusivamente por seus proprietários para testes locais legítimos.
Nenhum código-fonte ou script de build deve modificar a instalação comercial
original.
