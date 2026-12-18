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

## Opções do jogo

O próprio jogo tem: Janela/Tela cheia, Resolução, Antisserrilhado, Distância de visão,
Volume de efeitos e música, Velocidade e suavidade da câmera, Inverter Y, Limite de FPS e
Idioma. Salva em `options.cfg` (formato ainda não estudado).

## Próximos alvos

- Formato do `options.cfg` e limites da distância de visão.
- Campo de visão (FOV) da câmera.
- Classes `cube::Creature`, `cube::Game` (as estruturas publicadas pela comunidade para o
  alpha, de matpow2/cuwo, são um bom ponto de partida).
- `build-cursor.cub` no exe: possível modo de construção não terminado.
