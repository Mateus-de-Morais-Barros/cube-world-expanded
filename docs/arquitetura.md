# Arquitetura

## Princípios

1. **Nenhum arquivo do jogo no repositório.** O repositório só tem código, configuração,
   traduções e assets próprios.
2. **O jogo original nunca é alterado.** O instalador trabalha numa cópia. Mesmo nessa cópia,
   `Cube.exe` e `data*.db` ficam idênticos aos originais: tudo que muda é aplicado em
   memória ou em arquivos separados dentro de `cwe\`.
3. **Falhar com segurança.** Se um gancho não encontra o que espera, registra no `cwe\cwe.log`
   e o jogo segue do jeito original (por exemplo, se o `CreateDevice` falhar com as opções
   do CWE, ele é chamado de novo com as opções do jogo).

## Como o carregador entra no jogo

`Cube.exe` importa `DINPUT8.dll` (só a função `DirectInput8Create`). O carregador de DLLs
do Windows procura primeiro na pasta do executável, e `dinput8.dll` não está na lista de
KnownDLLs, então a nossa DLL é carregada. O `DllMain` roda antes do código do jogo:

```
DllMain
 ├─ lê cwe.ini
 ├─ instala o gerador de minidump (crash.cpp)
 ├─ CreateFileW (tabela de importação) → redirecionamento de data*.db  (files.cpp)
 ├─ tabela de relocação → textos traduzidos                            (translate.cpp)
 ├─ CreateWindowExW, GetClientRect, ScreenToClient, ClientToScreen,
 │  SetCursorPos (tabela de importação)                                (window.cpp)
 ├─ Direct3DCreate9 (tabela de importação)                             (d3d9_hooks.cpp)
 └─ thread de backup                                                    (backup.cpp)

DirectInput8Create (exportada)
 └─ chama a DLL do sistema e troca CreateDevice/GetDeviceState/GetDeviceData/
    Acquire/SetCooperativeLevel na vtable                               (dinput_hooks.cpp)
```

Nada no `DllMain` carrega outra DLL (não é seguro dentro do loader lock). A DLL real do
DirectInput, o `shcore.dll` (DPI), o XInput e o `dbghelp.dll` são carregados depois.

## Direct3D 9

| Gancho | Uso |
|---|---|
| `Direct3DCreate9` (IAT) | guarda o `IDirect3D9`, troca `CreateDevice` (vtable 16) |
| `IDirect3D9::CreateDevice` | janela sem borda (`Windowed=TRUE`), VSync, MSAA; liga os ganchos do device |
| `IDirect3DDevice9::Reset` (16) | reaplica as opções; recria recursos do menu |
| `IDirect3DDevice9::Present` (17) | atalhos (F9/F12), desenha o menu, limita e mede FPS |
| `IDirect3DDevice9::SetSamplerState` (69) | `MINFILTER LINEAR` → `ANISOTROPIC` |

Os índices foram conferidos com os cabeçalhos do Windows (`offsetof` nas vtables).
Funciona igual com o `d3d9.dll` do DXVK, porque o gancho pega o que o jogo carregar.

## Tela cheia sem borda e escala

A janela vira `WS_POPUP` do tamanho do monitor e o device é criado em modo janela. Se a
resolução do jogo for menor que a do monitor, o Direct3D estica a imagem; para o jogo não
perceber, `GetClientRect`, `ScreenToClient`, `ClientToScreen`, `WM_SIZE` e as mensagens de
mouse são convertidos para a resolução do jogo.

## Tradução da interface

Os textos da interface são literais UTF-16 em `.rdata`. Cada uso no código aparece na
tabela de relocação (o exe tem ASLR, então ela está completa). Para cada entrada que
aponta para um texto listado no `ui.txt`, o ponteiro passa a apontar para uma cópia
traduzida. Alguns lugares constroem `std::wstring` com tamanho fixo
(`push <tam>; push <texto>; call assign`): nesses, o byte do tamanho também é corrigido.

Textos que são usados como chave de busca não podem ser traduzidos assim (por exemplo
`Chest`, que é ao mesmo tempo nome de espaço de equipamento e chave do dicionário).
`tools/check_ui_translation.py` simula tudo isso sem abrir o jogo.

## Dados (data1.db .. data4.db)

| Arquivo | Conteúdo |
|---|---|
| data1.db | 2857 modelos `.cub` |
| data2.db | 93 sons `.wav` |
| data3.db | 104 ícones `.png` da interface |
| data4.db | `dict_en.xml` (usado) e `dict_de.xml` (não referenciado pelo exe) |

SQLite com `blobs(key TEXT PRIMARY KEY, value BLOB)`; cada blob tem os bytes invertidos
e embaralhados (veja `tools/cwdb.py`). O instalador monta cópias modificadas em
`cwe\db\` (assets) e `cwe\lang\<idioma>\data4.db` (textos); o carregador faz o
`CreateFileW` do jogo abrir essas cópias.

## Entrada e controle

Teclado e mouse do jogo são lidos por `GetDeviceState`. Com o menu aberto, o jogo recebe
estado zerado e o cursor fica livre (`SetCursorPos` é ignorado). O controle XInput é lido a
cada chamada e somado ao estado: analógico esquerdo = WASD, analógico direito = movimento
de mouse proporcional ao tempo (não depende do FPS), botões = teclas configuráveis.
