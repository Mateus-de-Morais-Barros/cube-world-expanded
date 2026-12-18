# Cube World Expanded

Modernização e melhorias para o **Cube World alpha** (build de 20/07/2013), feitas sem
distribuir nenhum arquivo do jogo. Você usa a sua cópia do alpha; o instalador cria uma
versão modificada numa pasta nova e a original fica intacta.

## O que já funciona

| Melhoria | Como usar |
|---|---|
| Tela cheia sem borda (Alt+Tab instantâneo, segundo monitor livre) | Ligada por padrão |
| Imagem nítida em telas com escala do Windows acima de 100% | Ligada por padrão |
| VSync, limite de FPS extra, antisserrilhado (MSAA) e filtro anisotrópico | Menu F9 → Vídeo |
| Distância de visão além dos 100% do menu do jogo (experimental) | Menu F9 → Vídeo |
| FPS máximo do jogo acima de 111 (monitores 144 Hz+) | Menu F9 → Vídeo |
| Painel do CWE abre sozinho ao lado das Opções do jogo | Opções do jogo (ou F9 em qualquer tela) |
| Botão ALEATÓRIO na criação de personagem | Criar personagem |
| Contador de FPS com gráfico de tempo de quadro | Menu F9 → Vídeo / Info |
| Capturas de tela em PNG | F12 → pasta `Screenshots` |
| Backup automático dos saves (ao abrir e a cada 10 min) | Menu F9 → Saves |
| Suporte a controle de Xbox (XInput) | Plugue e jogue; botões no `cwe.ini` |
| Jogo inteiro em português do Brasil (menus, itens, criaturas, missões) | Menu F9 → Idioma |
| DXVK opcional (Direct3D 9 sobre Vulkan) | Pergunta no instalador |
| Arquivo de diagnóstico quando o jogo trava (`cwe\crashes`) | Automático |
| Base para trocar modelos, sons e ícones do jogo | `assets/overrides` |

## Instalar (jogador)

1. Baixe o pacote `CubeWorldExpanded` (ou compile, veja abaixo).
2. Rode `cwe-install.exe` e responda: onde está o Cube World original e onde criar a versão modificada.
3. Abra `Cube World Expanded\Cube.exe` (o instalador também cria um atalho na área de trabalho).
4. No jogo, aperte **F9** para abrir o menu do Cube World Expanded.

Para desinstalar, apague a pasta `Cube World Expanded`. Para atualizar, rode o instalador
novo apontando para a mesma pasta: saves, `cwe.ini` e backups são mantidos.

Linha de comando (sem perguntas):

```
cwe-install.exe --game "C:\Jogos\Cube World" --dest "C:\Jogos\Cube World Expanded" --dxvk --yes
```

## Como funciona

```
Cube World original ──► cwe-install.exe ──► Cube World Expanded\
 (não é alterado)        confere o MD5        Cube.exe ... data*.db   (cópias intactas)
                         copia o jogo         dinput8.dll             (o carregador)
                         monta idiomas        cwe.ini                 (configuração)
                                              cwe\lang\pt-BR\         (textos traduzidos)
                                              cwe\db\                 (assets substituídos)
```

O `Cube.exe` importa `DINPUT8.dll`. O Windows procura essa DLL primeiro na pasta do jogo,
então o nosso `dinput8.dll` é carregado no lugar do original, repassa o DirectInput para a
DLL do sistema e, antes do jogo começar, instala os ganchos:

- **Janela e Direct3D 9**: troca entradas da tabela de importação e da vtable do D3D9
  (CreateWindowExW, Direct3DCreate9, CreateDevice, Reset, Present, SetSamplerState).
- **Entrada**: como somos o próprio dinput8, todo teclado e mouse do jogo passa por nós;
  o controle vira teclas e movimento de mouse.
- **Textos da interface**: ficam em UTF-16 dentro do exe. A tabela de relocação lista
  cada lugar do código que usa cada texto; apontamos esses lugares para a tradução.
- **Nomes e missões**: ficam no `dict_en.xml` dentro do `data4.db`. O instalador monta um
  `data4.db` traduzido em `cwe\lang\pt-BR\` e o carregador faz o jogo abrir esse arquivo.

Detalhes em [docs/arquitetura.md](docs/arquitetura.md) e o que já se sabe do executável em
[docs/cube-exe.md](docs/cube-exe.md).

## Compilar

O jogo é 32 bits, então tudo é compilado para x86.

**Windows (Visual Studio 2019/2022 com "Desenvolvimento para desktop com C++"):**

```
build.bat
```

**Linux ou WSL (MinGW):**

```
sudo apt install mingw-w64 cmake
./build.sh
```

Os dois geram `dist/CubeWorldExpanded/` com `cwe-install.exe`, `files\dinput8.dll`,
`files\cwe.ini` e `assets\`.

## Estrutura

```
loader/      dinput8.dll: ganchos, menu (Dear ImGui), controle, capturas, backups
installer/   cwe-install.exe: confere, copia, monta idiomas e assets
assets/      cwe.ini padrão, idiomas (lang/) e assets substituídos (overrides/)
tools/       scripts Python: extrair/empacotar .db, achar textos no exe, gerar tradução
docs/        arquitetura, engenharia reversa e planos
third_party/ Dear ImGui (MIT), stb_image_write (domínio público), SQLite (domínio público)
```

## Traduzir ou mudar textos

- Interface: edite `tools/ui_ptbr_source.py` e rode `python tools/ui_ptbr_source.py`.
  Para conferir contra o seu exe: `python tools/check_ui_translation.py Cube.exe assets/lang/pt-BR/ui.txt`.
- Nomes, itens e missões: edite `tools/dict_ptbr_names.py` / `tools/dict_ptbr_speech.py` e rode
  `python tools/build_dict_ptbr.py <dict_en.xml extraído>` (extraia com `tools/cwdb.py`).
- Outro idioma: crie `assets/lang/<código>/` com `ui.txt` e `dict.xml` e escolha no `cwe.ini`.

## Trocar modelos, sons ou ícones

Coloque o arquivo com o **mesmo nome** do original em `assets/overrides/dataN/` e rode o
instalador de novo. Veja [assets/overrides/README.md](assets/overrides/README.md).

## Avisos

- Este repositório não contém nem distribui arquivos do Cube World. Você precisa da sua
  própria cópia do alpha. Não abra issues pedindo o jogo.
- Cube World é de Picroma (Wolfram e Sarah von Funck). Este é um projeto de fã, sem
  relação com a Picroma.
- O código deste repositório usa a licença MIT (veja `LICENSE`). Bibliotecas de terceiros
  mantêm as próprias licenças em `third_party/`.
