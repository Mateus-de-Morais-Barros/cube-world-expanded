# O que se sabe do Cube.exe (alpha, build 20/07/2013)

Anotações de engenharia reversa. Endereços são virtuais com a base padrão `0x00400000`
(o exe tem ASLR; no jogo rodando, some a diferença entre a base real e `0x400000`).

## Identificação

| | |
|---|---|
| MD5 do Cube.exe | `490c01cde31fbe00e7385ecabf6a0e43` |
| MD5 do Server.exe | `9c69b731cf197236ce800b44b2abe497` |
| Arquitetura | PE32, x86, Visual C++ 2012 (msvcr110/msvcp110) |
| Compilado em | 2013-07-20 13:49 UTC |
| Seções | `.text` 0x2FAABF, `.rdata` 0x6801E, `.data` 0x92F8, `_RDATA`, `.rsrc`, `.reloc` 0x4AC56 |
| DllCharacteristics | DYNAMIC_BASE (ASLR) |
| RTTI | presente (`.?AVInventoryWidget@cube@@`, `.?AVOptionsWidget@cube@@`, `plasma::Widget`...) |

## Importações relevantes

- `d3d9.dll`: só `Direct3DCreate9`
- `DINPUT8.dll`: só `DirectInput8Create`
- `USER32.dll`: `CreateWindowExW`, `GetClientRect`, `ScreenToClient`, `ClientToScreen`,
  `SetCursorPos`, `GetCursorPos`, `ShowCursor`, `PeekMessageW`... (não importa `SetWindowPos`)
- `KERNEL32.dll`: `CreateFileW` (usado pelo SQLite embutido para abrir os `.db`)
- `WINMM.dll`: `timeGetTime`, `timeBeginPeriod`
- `FreeImage.dll`, `zlib1.dll`, `GLU32.dll` (tesselação de fontes)

## Textos

- Interface: UTF-16 em `.rdata`, 1202 textos referenciados pela tabela de relocação
  (`tools/find_wide_strings.py`). 264 usos seguem o padrão `push imm8 <tamanho>; push <texto>`.
- O exe só referencia `dict_en.xml`; o `dict_de.xml` existe no `data4.db` mas não é usado.
- Fonte: `arial.ttf` de `c:\windows\fonts`, rasterizada com FreeType (estático).
- Em `0x6514F6` há um conjunto padrão de 96 caracteres (`abcdef...°`) usado quando um texto
  vem vazio; não é o atlas da fonte.

## Dicionário (dict_en.xml)

- `<name key tags>` com `<singular>`, `<plural>` e, para adjetivos de raridade, `<m>/<f>/<n>/<p>`.
- `<landscape key>` com `<normal>`, `<to>`, `<in>`, `<the>`.
- `<speech key>`: `[texto $estilo]`, `@variavel`, `%` (parágrafo) e
  `{ #variavel_etiqueta texto | ... }` (escolhe pelo `tags` da entrada da variável).
- Boa parte das missões ficou em alemão no dicionário inglês original.

## Opções do jogo (options.cfg)

Texto simples, uma linha `chave valor` por opção, lido uma vez quando o jogo abre e
gravado ao clicar em Aplicar/OK. O leitor (`0x4CE6C0`) não limita os valores. O construtor
dos padrões fica em `0x4CE660`; a estrutura:

| Offset | Chave | Padrão | Observação |
|---|---|---|---|
| +0x00 | fullscreen | 0 | |
| +0x04 | resolutionX | 0 | 0 = resolução da área de trabalho |
| +0x08 | resolutionY | 0 | |
| +0x0C | antiAliasing | 0 | |
| +0x10 | renderDistance | 50 | porcentagem; o menu vai até 100 |
| +0x14 | soundVolume | 100 | |
| +0x18 | musicVolume | 100 | |
| +0x1C | cameraSpeed | 50 | |
| +0x20 | cameraSmoothness | 80 | |
| +0x24 | invertY | 0 | |
| +0x28 | language | 0 | o exe só carrega `dict_en.xml` |
| +0x2C | minTimeStep | 9 | milissegundos por quadro (9 = 111 FPS) |

O CWE reescreve `renderDistance` e `minTimeStep` antes do jogo ler o arquivo quando
`RenderDistance`/`GameMaxFPS` estão definidos no `cwe.ini` (`loader/src/gameoptions.cpp`).

## Próximos alvos

- Onde `renderDistance` vira número de zonas carregadas (limite seguro acima de 100%).
- Campo de visão (FOV) da câmera.
- Classes `cube::Creature`, `cube::Game` (as estruturas publicadas pela comunidade para o
  alpha, de matpow2/cuwo, são um bom ponto de partida).
- `build-cursor.cub` no exe: possível modo de construção não terminado.
