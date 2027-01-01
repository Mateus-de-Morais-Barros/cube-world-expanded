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

O CWE reescreve `minTimeStep` antes do jogo ler o arquivo quando `GameMaxFPS` está definido no `cwe.ini` (`loader/src/gameoptions.cpp`).

## Telas da interface (plasma::Widget)

Vtables achadas pelo RTTI. O slot 1 é a função que desenha a tela a cada quadro; o slot 0 é
o destrutor; o slot 10 reposiciona os filhos (layout).

| Classe | Vtable | Uso no CWE |
|---|---|---|
| plasma::Widget | `0x71E724` | base (43 slots) |
| cube::OptionsWidget | `0x70330C` | painel do CWE ao lado das opções |
| cube::CharacterStyleWidget | `0x6FD0E4` | botão Aleatório |
| cube::StartMenuWidget | `0x71A124` | — |
| cube::CharacterPreviewWidget | `0x6FCEDC` | — |
| cube::GameController | `0x6FFDC8` | — |

`cube::CharacterStyleWidget` (painel esquerdo da criação de personagem):

| Offset | Campo | Valores |
|---|---|---|
| +0x160 | objeto do jogo (áudio em +0x140) | |
| +0x18C | raça | 0..7 (humano, elfo, anão, orc, goblin, lagarto, morto-vivo, homem-sapo) |
| +0x190 | classe | 0..3 |
| +0x194 | gênero | 0/1 |
| +0x198 | rosto | o limite depende da raça e do gênero |
| +0x19C | cabelo | idem |
| +0x1A0..0x1A2 | cor do cabelo (RGB) | +0x1A3..0x1A5 = cor sob o seletor |

Funções: `0x42C080` (thiscall, 1 arg 0) aplica os valores e refaz o boneco, voltando rosto e
cabelo um passo quando passam do limite; setas: raça `0x42BA60/0x42BAB0`, classe
`0x42B810/0x42B860`, gênero `0x42B990`, rosto `0x42B910/0x42B950`, cabelo `0x42B9E0/0x42BA20`,
cor `0x42B8B0`. "Male"/"Female" são textos de 8 bits em `0x6FD248/0x6FD240`.

## Geração de mundo e spawn de recursos

Em `Cube.exe` (e com o mesmo padrão interno em `Server.exe` para servidores dedicados),
cada zona nova (`256×256` blocos) é populada por `World::PopulateZone(zoneX, zoneY)`
em `0x5E4850` (chamada única em `0x46ACD1`, `add ecx, 0x2E4; call 0x5E4850`), que retorna
`cube::Zone*` (`0xC8` bytes, vtable `0x71E280`, construtor `0x6240F0`).

Arbustos, plantas, ervas, cactos e depósitos de minério **não** são gerados como voxels nem
em grupos: cada um é um `SpawnData` (`0x10F0` bytes, construtor `0x5ADB20`) empurrado em
`zone->spawns` (`std::vector<SpawnData*>` em `zone + 0x18`, via `0x66ADD0`) com:

| Offset | Tipo | Valor em recursos |
|---|---|---|
| `+0x10` | `int64` | `x` em ponto fixo `(blockX << 16) + 0x8000` |
| `+0x18` | `int64` | `y` em ponto fixo `(blockY << 16) + 0x8000` |
| `+0x20` | `int64` | `z` em ponto fixo `(blockZ << 16)` |
| `+0x28` | `int32` | hostilidade/categoria (`6` = recurso coletável) |
| `+0x2C` | `int32` | tipo da entidade (tabela abaixo) |
| `+0x34` | `int32` | nível (`1`) |
| `+0x54` | `float` | rotação/yaw em graus (`0..360`) |
| `+0xF58` | `float` | HP (`25.0f`, `0x41C80000`) |

Tipos (`+0x2C`) e modelos associados (switch em `0x43F7C0`, tabela `0x443CA0`):

- **Arbustos / plantas / ervas / cactos** (terreno, `0x5EB33A..0x5EB6EC`):
  - `0x78` `bush.cub` (modelo `0x827`), `0x79` `snow-bush.cub` (`0x828`),
    `0x7A` `berry-bush.cub` (`0x82A`), `0x7B` `cotton-plant.cub` (`0x86F`),
    `0x7C` `scrub.cub` / `scrub-green.cub` (`0x82D`/`0x82E`),
    `0x7D` `cobwebscrub.cub` (`0x829`), `0x7E` `fire-scrub.cub` (`0x82F`),
    `0x7F` `ginseng.cub` (`0x830`), `0x80` `cactus1.cub` (`0x906`).
- **Depósitos de minério e gemas** (`0x5E65F7..0x5E6792`, sorteio em `rand() % 10`):
  - `0x84` `IronDeposit` (70%), `0x83` `GoldDeposit` (10%), `0x85` `SilverDeposit` (10%),
    e no ramo de 10% (`rand() % 100`): `0x8A` `DiamondDeposit` (1%), `0x89` `RubyDeposit` (3%),
    `0x88` `SapphireDeposit` (5%), `0x87` `EmeraldDeposit` (91%).
  - Também existem no enum/switch: `0x86` `SandstoneDeposit` e `0x8B` `IceCrystalDeposit`.

Funções auxiliares de terreno e memória usadas pelo `loader/src/worldgen.cpp`:

| Endereço | Assinatura |
|---|---|
| `0x4347A0` | `Field* __thiscall World::GetField(int bx, int by, int flag)` (`+0x14` = Z inicial) |
| `0x42F7E0` | `Block* __thiscall World::GetBlock(int bx, int by, int bz, int flag)` (`block[3] & 0x1F`: `0` ar, `2` água) |
| `0x68D668` | `void* __cdecl operator new(size_t)` |
| `0x5ADB20` | `void* __thiscall SpawnData::SpawnData()` |
| `0x66ADD0` | `void __thiscall vector<SpawnData*>::push_back(SpawnData**)` |

A última etapa de `PopulateZone` (`0x5ED2C6`) percorre `zone->spawns` e dá a cada um o identificador
(`+0x48`, `int64`), a aparência (`0x43F7C0`) e os atributos (`0x5C7730`). Quem entra na lista depois disso
fica com identificador 0, que no jogo significa "nenhuma criatura": o servidor interno (`0x60FBB1`) cria uma
criatura 0 e todas as outras passam a segui-la (bug visto em 21/12). O gancho dos clusters fica antes, em
`0x5EC653` (`[ebp-0x12E0]` = World, `edi` = Zone).

Identificador = `(zonaY << 24) + (zonaX << 8) + índice` (`0x5C0120`): no máximo **256 spawns por zona**.
A zona só fica visível para as outras threads em `0x5EE05A`. O último parâmetro de `GetField`/`GetBlock`
é a própria zona (`zone+0x60/+0x64` = x/y).

## Craft, itens e nome dos monstros (`loader/src/gameplay.cpp`)

| Endereço | O que é |
|---|---|
| `GameController+0x1000E78` | progresso do craft (float; negativo = parado) |
| `GameController+0x1000E7C` | item que está sendo feito |
| `GameController+0x1000F98/F9C` | ingredientes (vetor de `0x11C` bytes; quantidade em `+0x118`) |
| `0x48F224` → `0x4709C0` | barra completa: consome ingredientes e entrega o item (não confere se há ingredientes) |
| `0x484350` | toca som: thiscall(id, posição, volume, tom). `0x59` craft, `0x5A` poção bônus, `0x31` inventário cheio |
| `0x598A50` | `Database::ItemName(saída, item)`; comida de pet = tipo `0x14`, subtipo = id da criatura |
| `0x59AA60` | `Database::SpeciesName(saída, id)` |
| `0x49AE3E` | escreve o nome acima do monstro (`Creature+0x190` = nível) |

O código precisa compilar no Visual Studio e no MinGW: nada de `__attribute__` ou `__asm__`.
Ganchos de métodos são `__fastcall` com um `edx` sem uso.

## Câmera, janelas e relógio (`loader/src/movement.cpp`)

| Endereço | O que é |
|---|---|
| `0x76B1C8` | ponteiro global para o `GameController` |
| `GameController+0x0B..0x0E` | teclas W, S, A, D (lidas do DirectInput em `0x4C91EF`) |
| `GameController+0x1C0` / `+0x1BC` | distância desejada / atual (suavizada) da câmera; limite 14 |
| `0x47EF40` (vtable, posição 9) | roda do mouse |
| `0x4A6B50` | movimento; no fim (`0x4A8E21`) fecha todas as janelas quando o jogador anda |
| `0x8008BC`, `C0`, `C4`, `F8`, `0x800900` | inventário, craft, loja, adaptação, identificação (visível = `[[w+3C]+94][[..+68]]`) |
| `0x60C510` | tick do mundo: thiscall(world, ms, a, b). Soma `ms*10` à hora (`*100` se alguém dorme) |
| `World+0x80015C` / `+0x800160` | hora em ms desde a meia-noite / dia |

Atributos: TEMPO divide a duração dos golpes (`0x43CAE3`…), RESI reduz dano mágico e ARMOR o físico
(`0x597511`). Os rótulos na descrição dos itens são textos de 8 bits em `0x702918`.

## Próximos alvos

- Campo de visão (FOV) da câmera.
- Classes `cube::Creature`, `cube::Game` (as estruturas publicadas pela comunidade para o
  alpha, de matpow2/cuwo, são um bom ponto de partida).
- `build-cursor.cub` no exe: possível modo de construção não terminado.

## Mapa, estações, listas e comparação de itens

| Endereço | O que é |
|---|---|
| `0x5FC1B0` | Desenha o mapa (thiscall, 10 argumentos). Mapa grande chama de `0x4AE004`, minimapa de `0x4BABAF` |
| `0x4482A0` | `(world, view, proj)` por pedaço do mapa. Longe: `0x5FD602`; perto: `0x5FE27F` e `0x5FE9B5`. 1 unidade = 8 blocos |
| gc`+0x8006E4` | Mapa grande aberto |
| gc`+0x1AC` / `+0x1B8` | Direção da câmera em graus (atual / alvo). Frente = (sen, -cos) |
| gc`+0x800A50` | Semente do mundo |
| `0x4A14C0` | Monta a lista de receitas. Estação: `0x4975B6`; tecla: `jmp` em `0x488BF9` |
| `0x59CFF0` | `(item, receita*)` -> bool; `receita+0x118` = estação exigida |
| `0x46EB80` | Troca a aba de uma InventoryWidget |
| `0x4C5A00` / `0x4C60F0` | Rola uma InventoryWidget para baixo / cima |
| `0x4D50A0` | Desenho da PreviewWidget: item em `+0x160`, equipados em lista `+0x174` |
| `0x4A28C0` | Painel de um item; cada atributo chama um getter e depois `0x639B30` (texto) 2 vezes |
| criatura `+0x68` / `+0x6C` | Ação (0x50 beber, 0x51 comer) e tempo em ms; `0x4C6B80(item)` = duração |

A arma guarda só os cubos adicionados (32 espaços: x, y, z, material, nível). Os cubos do modelo
base vêm de um `.cub` compartilhado, por isso não dá para movê-los por item.

## Dificuldade, montaria, viagem rápida e venda

| Endereço | O que é |
|---|---|
| `0x444DB0` | `Creature::MaxHP` (thiscall -> float). Usada ao criar o monstro, na barra de vida e na cura |
| `0x595A60` | `(mundo, golpe, eventos, float)` aplica um golpe. Golpe: `+0` id de quem bate, `+8` id do alvo, `+0x10` valor |
| mundo `+0xB8` | jogador local (nulo no mundo do servidor interno, que repassa os golpes nos jogadores) |
| `0x59B180` | `(mundo, criatura, float)` sorteia e solta os itens; chamada única em `0x59622E` |
| criatura `+0x60` | 0 jogador, 1 hostil, 5 pet |
| criatura `+0x140` / `+0x141` | classe (1 a 4) / especialização |
| criatura `+0x1198` | energia da montaria (0 a 1); só a água recarrega (`0x61D34F`) |
| criatura `+0x1304` | moedas, em cobre (100 = prata, 10000 = ouro) |
| `0x47DF5A` | viagem entre pedras de teleporte: trava `0x601CB0`, posição com z = 0, destrava `0x601E90` |
| `0x4C76E0` | preço de venda de um item; venda na loja em `0x47CDF5` |
| criatura `+0x418` | 9 itens equipados de `0x118` bytes |

## Recorte da câmera (`loader/src/cutaway.cpp`)

| Endereço | O que é |
|---|---|
| `0x6FEB50` | pixel shader (ps_3_0) do cenário, criaturas e objetos; criado em `0x447F1F` |
| `0x6FD928` | vertex shader; TEXCOORD3 = câmera - ponto, em blocos |
| `0x4B1D40` / `0x4B1E10` | matrizes de cada pedaço do terreno na cena / primeira chamada depois dos pedaços |
| gc`+0x140` | posição da câmera (int64 x, y, z); gc`+0x1D8`/`+0x1E0` = MENOS x / y da câmera (somados a toda posição da cena) |
| `0x5A35D0` | `(mundo, origem, direção, máximo, a, b)` -> distância. `a` = 0: até bater num bloco sólido; `a` = 1: quanto anda por dentro da pedra. `0x49C997` aproxima a câmera da parede, `0x49CB74` a tira de dentro dela |

O shader alterado foi testado fora do jogo (Wine + D3D9): recorta só o que está na frente do jogador, dentro
do círculo e acima dos pés.

## Pets (`loader/src/pets.cpp`)

| Endereço | O que é |
|---|---|
| jogador `+0x1020` / `+0x11C8` | item no espaço de pet (tipo `0x13`) / id do pet ativo |
| pet `+0x198` | id do dono; `+0x13E4` = IA |
| `0x60E470` | cria o pet do item equipado, dentro do ciclo do mundo |
| `0x5EE7A0` | `(mundo, dono, pet)` liga a IA de seguir e defender e marca como pet ativo |
| `0x60EAB1` | elimina qualquer outro pet do mesmo dono (consulta do dono em `0x60EABE`) |
| `0x60DE55` | consulta do dono que torna um pet o ativo |
| `0x61F97B`, `0x620F02` | com o dono montado (ação `0x6A`), prendem todo pet dele sob o jogador |
| `0x42CB20` | IA das criaturas (edi = criatura); em `0x42CD68` o pet para se o dono está montado |
| `0x4BB509` / `0x4BB610` | procura o pet ativo / desenha a cabeça dele no canto: `0x476660(gc, x, y, rotação, escala, modelo, 0)` |
| `0x47B450` | `(gc, saída {página, índice})` = item sob o mouse no inventário aberto |
| `0x444D60` | experiência para o próximo nível |

## Aparência

`resource1.dat` é a fonte da interface (TrueType comum). O mod a lê da instalação do jogador; ela não vai
para o repositório. `0x484320(gc, 0x55)` = som de clique dos botões.
| `0x48FB25`, `0x5968E8` | chamadas de `0x5A0BF0` (morte de um monstro: experiência do jogador e do pet ativo) |
| `0x447B00` | sobe o nível de uma criatura |
| jogador `+0x11DC` | páginas do inventário (vetores de 12 bytes; pilha de `0x11C` = quantidade + item) |
| jogador `+0x11E8` / `+0x11EC` | quantidade / item preso ao cursor |
| `0x46EBE0` | adiciona um item ao inventário |
| `0x4C6350`, `0x4C64C0` | atualizam a janela do inventário |

### Pets extras no save

Espaços liberados nos níveis 5, 10 e 20 (`kSlotLevel`). Eles ficam no fim do blob do personagem, depois de
tudo que o jogo grava, com a marca `CWEPETS1`. O leitor do jogo ignora bytes a mais, então o save abre sem o
mod; mas o jogo original regrava sem essa parte, e os pets dos espaços extras se perdem.

| Endereço | O que é |
|---|---|
| `0x487520` | salva `(gc, índice, criatura)`; também roda numa thread a cada 60 s |
| `0x4876C3` / `0x4876FA` | destrava o mundo depois da cópia / serializa (`0x44D790`) |
| `0x4806C0` / `0x480863` | carrega / lê o blob (`0x44BE40`) |
| `0x482364` | personagem novo |

## Craft: receita na tela

| Endereço | O que é |
|---|---|
| BlueprintPreviewWidget (vtable `0x6FD364`) `+0x16C` | receita escolhida: item (`0x118` bytes), estação em `+0x284`, ingredientes em `+0x288` (vetor, `0x11C` cada) |
| widget `+0x294` | GameController |
| gc`+0x1000E7C` / `+0x1000F98` | cópia da receita / ingredientes. Só é preenchida quando a barra começa: não serve para contar antes do primeiro craft |

## Medidas da interface do jogo (`loader/src/gameui.h`)

Tamanho fixo em pixels, igual em qualquer resolução. Linha branca de 3 px com 3 px pretos por fora; canto cortado
em 5 px (painel) ou 3 px (aba, espaço de item); botão sem corte; fundo preto a 67%; opções a cada 30 px com setas;
botão sob o mouse em degradê cinza; aba ativa com moldura verde; fonte `resource1.dat` a 18 px. A caixa de opções
tem 448 px de largura, no centro da tela.

## Cidades e lugares do mundo (`loader/src/worldmap.cpp`)

| Endereço | O que é |
|---|---|
| gc`+0x800D44` | mapa explorado (salvo em `map_<mundo>.db`, uma entrada por região de 64x64 zonas) |
| `0x602440` | `(mapa, zonaX, zonaY)` -> zona (`0x34` bytes); `+0x30` bit 0 = jogador esteve perto, bit 1 = vista de longe |
| `0x6023B0` | `(mapa, zonaX / 8, zonaY / 8)` -> lugar (`0x68` bytes), ou nulo se a região não foi carregada |
| lugar `+0` / `+8` / `+0x10` | centro x, y (int64) e raio em blocos |
| lugar `+0x18` / `+0x1C` / `+0x20` / `+0x24` | tipo (1 cidade, 3 floresta, 5 ruínas, 10 portal, 14 castelo/masmorra) / subtipo / semente do nome / nível |
| `0x4E5590` | `(mundo + 0x30, saída, mundo, lugar)` escreve o nome (`std::wstring` do MSVC 2012, liberar com `0x68D66E`) |

O jogo já desenha o ícone e o nome dos lugares visitados no mapa grande (`0x4C9680`).

## Queda, montaria e alvo dos pets (`loader/src/difficulty.cpp`)

| Endereço | O que é |
|---|---|
| `0x61C27F` | dano de queda, só no jogador local: tira parte da vida máxima e grava o golpe com `0x486290(lista, golpe)` em `0x61C418` |
| `0x444FF0` | tempo de atordoamento em ms, chamado em `0x61C331` / `0x61C340`; vai para `+0x12C`. Atordoado, o jogador larga a ação atual e por isso desmontava |
| jogador `+0x13AC` | `map<id, float>` das criaturas que ele acertou; o pet ataca a de maior valor (`0x42CD76`). `0x468AD0(map, &id)` = `operator[]` |
| receita `+0x118` | estação exigida; 0 = nenhuma (poções) |

## Classes e proficiência (`loader/src/proficiency.cpp`)

| Endereço | O que é |
|---|---|
| `0x4C6F20` | `(item, classe)` -> bool: arma pelo subtipo (`+1`), armadura pelo material (`+0x0D`). Usada ao equipar (`0x43E487`) e no painel do item (`0x4A31D5`) |
| criatura `+0x140` / `+0x141` | classe (1 guerreiro, 2 ranger, 3 mago, 4 ladino) / especialização |
| criatura `+0x990` / `+0xAA8` | arma da esquerda (arco e besta ficam aqui) / da direita |
| `0x4452A0` / `0x445020` | escolhem o golpe pela arma; `0x444520` / `0x444610` dizem se é magia. As quatro começam com "classe == 3?" |
| `0x444D60` | experiência do próximo nível = `(1 - 1 / (1 + 0,05 * (nível - 1))) * 1000 + 50` |

Subtipos de arma: 0 espada, 1 machado, 2 maça, 3 adaga, 4 punhos, 5 espada longa, 6 arco, 7 besta, 8 bumerangue,
9 flecha, 10 cajado, 11 varinha, 12 bracelete, 13 escudo, 14 aljava, 15 espadão, 16 machadão, 17 marreta.

A proficiência fica no save do personagem, com a marca `CWEPROF1`, logo antes da parte dos pets (`CWEPETS1`).

## Objetos do mundo (fogueiras)

| Endereço | O que é |
|---|---|
| zona `+0x0C/+0x10` | vetor de objetos, `0x188` bytes: tipo, `+8` posição, `+0x20` giro, `+0x24` tamanho |
| tipos | `0x41` fogueira, `0x47` fornalha, `0x48` bigorna, `0x49` roca, `0x4A` tear, `0x4B` serra, `0x4C` bancada |
| zona `+0xAC` | grade 32x32 (células de 8 blocos), cada uma uma lista {cabeça, tamanho}; nó: próximo, anterior, objeto, zonaX, zonaY, índice |
| zona `+0x60/+0x64` | coordenadas da zona |
| `0x58EAA0` / `0x5A0E00` / `0x5F4B50` | construtor do objeto / inclui no vetor / inclui na célula |
| `0x5EDF83` | laço da geração que preenche a grade |

A grade guarda ponteiros para dentro do vetor: sempre que ele cresce ou perde um item, todos os nós precisam ser corrigidos (`Regrid`). A mira (`0x498F59`), a colisão (`0x5AA7B1`) e a conferência de bancada perto do craft (`0x42F910`) usam a grade.

## Eventos, aliados e modo estratégia

| Endereço | O que é |
|---|---|
| criatura `+0x10..+0x1178` | dados simples da criatura (os mesmos do protocolo de rede): dá para copiar inteiro |
| `+0x80` / `+0x178` / `+0x180` / `+0x184` | tamanho (3 floats) / multiplicador de vida / de dano / de armadura |
| `+0x1168` | nome (16 letras) |
| `+0x13A4` | `map<id, float>` de quem participou da luta contra a criatura; `0x5967F1` dá a morte a cada jogador que está nele |
| `+0x13E4` | IA: `+4` lista de comportamentos. Um pet tem atacar (`0x42CB20`) e seguir (`0x43ACE0`, id do dono em `+8`; thiscall com 4 argumentos) |
| `0x42CD68` | IA de ataque com a criatura em `edi` e o dono em `eax`: alvos no mapa `+0x13AC` do dono |
| `0x43AD19` | a de seguir procura o dono pelo id |
| gc `+0x1A4` / `+0x1AC` | inclinação (90 = nivelada, 180 = para baixo) e direção da câmera; `+0x1B0` / `+0x1B8` são as desejadas |

Ordens: as duas partes da IA recebem uma cópia do jogador com outra posição e um mapa de alvos nosso (`allies.cpp`).
Chefe e noite de caça não criam monstros: reforçam os que o jogo já colocou perto do jogador.

## Habilidades nas teclas (`loader/src/abilities.cpp`)

| Endereço | O que é |
|---|---|
| gc `+0x800814` | lista de ids das habilidades, refeita a cada quadro em `0x48B8BB`: botões do mouse (pela arma) e teclas 1 a 3 (pela classe). `0x48BD9E`: lista pronta |
| gc `+4 + índice` | tecla apertada |
| `0x49B640` | começa a habilidade pelo id, sem olhar a classe; `0x43E5A0(jogador, id)` diz se pode (mana, espera) |
| jogador `+0x1150/+0x1154/+0x1158` | pontos na 1ª, 2ª e 3ª habilidade, os mesmos para todas as classes |
| `0x594BF0` | `(mundo, texto, id)` chave do nome |
| ids | `36 15 22 58 30` / `56 32 67 4F` / `66 65 64 63 31 60 61` (hexadecimal): guerreiro, arqueiro, mago, ladino em cada degrau |

## Herói conduzido, câmera solta, teclas e luz (23/12)

| Endereço | O que é |
|---|---|
| `0x76B040` | 1 = o jogador ignora as teclas e segue o caminho calculado (`0x498085`). Nada no jogo original liga isso |
| `0x609480` | `(criatura, de, até, raio)` dá para ir em linha reta? |
| `0x5A9F90` / `0x5AAAB0` / `0x5A7C90` / `0x5A7EB0` | busca de caminho (A*): começa / expande / monta o caminho / segue. Limite de 50 nós abertos |
| `0x42EF10` | esquece o caminho da criatura |
| criatura `+0x140C`, `+0x1428`, `+0x1440`, `+0x1460` | caminho, início, destino, nós abertos |
| `0x6FD310` / `0x6FD868` | vtables dos comportamentos atacar / seguir |
| gc `+0x158` | ponto para onde a câmera olha, antes do recuo (`0x49C782`) |
| `0x499ED7` | começo do laço que escreve os nomes acima das criaturas |
| `0x6FFDD0` | entrada da vtable com o tratador de teclas `0x47E1B0(tecla)`; ESC troca gc `+0x8008F2`, O chama `0x488D00` |
| `0x4AF872` | alcance da lanterna = qualidade * 8 + 10 |
| `0x4B5DB2` | desenha uma criatura; 6º argumento = cor da luz nela |

O herói usa os mesmos dois comportamentos dos pets (`HeroTick` em `allies.cpp`): só no modo estratégia. A caminhada pelo mapa anda em linha reta com W e espaço: com a IA ficava lenta e cheia de voltas.
O comportamento de seguir para uns 4 blocos antes e fica indo e voltando na velocidade do herói; por isso ele segue um ponto um pouco além e para ao chegar.
A IA de ataque bebe poções da mochila quando a vida está baixa; para o herói a mochila fica escondida durante a chamada.

Teclas lidas em `0x4C91EF`: gc `+0x14` e `+0x15` = Shift (andar devagar), gc `+0x0A` = botão do meio (rolar). O mod apaga o Shift e o entrega como botão do meio (`ShiftToRoll` em `dinput_hooks.cpp`).

## Fundo do menu (`loader/src/background.cpp`)

`0x4BB07B` chama `0x650980` (this = gc `+0x800710`), que desenha a interface inteira, depois do mundo. O mod desenha `cwe\\background.jpg` logo antes, nos menus.
`0x47FA10(widget)` diz se uma tela está aberta: gc `+0x800874` título, `+0x800888` personagens, `+0x80088C` mundos, `+0x800880` opções, `+0x800884` interface da partida. No menu existe um mundo de demonstração com jogador próprio, então `Player()` não serve para saber se há partida.

## Mestres, poções andando e cubos da arma (23/12)

| Endereço | O que é |
|---|---|
| gc `+0x800A70` | id da criatura na mira; hostilidade 3 mostra "[R] Conversar" |
| `0x4889E0` | conversar; em `0x488A61` `esi` = com quem. Criatura `+0x140`: 1 a 4 = mestre da classe, `0x80` a `0x82` lojas, `0x83` identificador, `0x89` adaptação |
| `0x488C70` | abre ou fecha o painel de habilidades (sinal em gc `+0x8008F1`); ao abrir copia pontos e especialização do jogador |
| gc `+0x800A40` / `+0x800A44` | seletor de poções aberto (Tab) / qual delas. `0x497977` fechava com W ou S; `0x497EA2` pula o código de andar |
| `0x471B60` | desenha os cubos adicionados a um item (`ebx` = item); cor em `0x471CC7`, de `0x4C7250(saída, material, luz, alfa)` |
| `0x58B470` | cor dos cubos adicionados, na bancada. gc `+0x8008F4` `+0x160` = item editado; gc `+0x8008DC` = janela |
| `0x4EC400` | (this = gc `+0x300`, item) -> modelo; `+0x34` vértices de 8 bytes (posição, D3DCOLOR), `+0x3C` quantos |

## Construções e poder (24/12)

Todo objeto do mundo pode ser incluído como a fogueira; usar, dormir e o "Requer ..." das receitas ficam por conta do jogo. Tipo e tamanho (`+0x24`, medidos nas cidades):
`0x13` cama 2x3x1, `0x41` fogueira 2.4x2.4x0.5, `0x47` fornalha 3x3x6, `0x48` bigorna 1x1x1, `0x49` roca 1.5x1.5x1, `0x4A` tear 1.5x1.5x3, `0x4B` serra 1.5x1.5x1, `0x4C` bancada 1.8x1.8x1.2, `0x4D` bancada de armas 1.8x1.8x1.2.
Outros: `0x01` porta, `0x0D` a `0x0F` mesas, `0x10` a `0x12` bancos, `0x14` criado-mudo, `0x18` barril, `0x19` caixote, `0x1D` armário, `0x20` a `0x22` estantes, `0x2E` a `0x30` floreiras, `0x31` poste, `0x32` poste de fogo, `0x34` a `0x37` cercas, `0x38` a `0x3F` vasos, `0x42` barraca, `0x45` saco de dormir.

| Endereço | O que é |
|---|---|
| `0x445F10` | (criatura) -> poder, o número da ficha |
| `0x4C76A0` | (item) -> poder do item |
| `0x49D4AC` / `0x49D47C` | tabela tipo do objeto (menos 1) -> aviso "[R] ..." |

## Raridade e valor do item (24/12)

- Item: `+0x0C` raridade (0 branco, 1 verde, 2 azul, 3 roxo, 4 amarelo; cor em `0x4C7D20`), `+0x10` nível, `+0x114` quantidade de cubos.
- O poder (`0x4C76A0`) só olha o nível. A raridade entra nos atributos (`0x445F60`), então um item de poder menor pode ser melhor.
- Atributos (`float __thiscall(item)`): `0x4C7F60` dano, `0x4C70B0` vida, `0x4C6A90` armadura, `0x4C7AF0` resistência, `0x4C7C00`, `0x4C6BA0`, `0x4C78C0` (crítico, velocidade, regeneração).
- Loja: `SaleList` em `gameplay.cpp` compara com o equipado; os itens guardados à mão ficam em `cwe\kept.txt`.

## Asa delta (`loader/src/glider.cpp`, 24/12)

| Endereço | O que é |
|---|---|
| criatura `+0x28` / `+0x2C` / `+0x30` | inclinação, rolagem e direção do corpo em graus (direção = câmera - 180) |
| criatura `+0x34` / `+0x40` | velocidade / aceleração (3 floats, blocos por segundo) |
| criatura `+0x5C` | contato: 1 chão, 2 água, 4 parede |
| criatura `+0x124` | estado (word): 1 escalando, 0x10 asa delta aberta, 0x40 ESPAÇO segurado no voo |
| criatura `+0x1194` | estamina (0 a 1); no voo com 0x40 gasta 0,0002 por ms, 5 s ao todo |
| criatura `+0x1138` a `+0x114C` | níveis: domar, montar, escalar, asa delta, nadar, barco |
| gc `+0x12` | ESPAÇO segurado |
| `0x43F770(nível)` | velocidade da asa delta / 6: `1,5 + 3 x (1 - 1/(1 + 0,1 n))`. Nível 1 = 10,6, nível 10 = 18 |
| `0x446AA0(nível)` | multiplicador da montaria sobre os 11,8 da corrida: `2 - 1/(1 + 0,1 n)`. Nível 10 = 17,7 |
| `0x61947F` | chamada que limita a velocidade horizontal no voo (gancho) |
| `0x61AC80` | bater de frente numa parede a mais de 8 blocos/s fecha a asa delta e atordoa |

## Quais cubos a bancada aceita (24/12)

- `0x588500` monta a lista: cubos comuns (tipo 11.10) só do material da arma (`+0x0D`); espíritos (tipo 11.14, materiais `0x80` a `0x83`) com poder de `arma - 10` até `arma`.
- `0x5887CC` (`lea esi, [eax-0Ah]`) era o limite de baixo; o CWE troca por zero. O de cima continua, e `BenchDraw` (`cubes.cpp`) lista os fortes demais.
- `0x4C69B0` coloca o cubo: no máximo 32 nas armas de duas mãos e 16 nas outras. Cada cubo soma 0,1 nível nos atributos, qualquer que seja.

## Distância de visão e neblina (`loader/src/view.cpp`, 26/12)

- Em jogo, as opções ficam em gc `+0x170` (`renderDistance` em `+0x180`), lidas ao vivo.
- `renderDistance` não é distância: é um orçamento de dados de terreno (25 MB x a porcentagem). A thread `0x4690A0` ordena os pedaços por distância, mantém os que cabem e descarta o resto a cada volta.
- gc `+0x2DC` = 40: a grade tem 40 x 40 pedaços de 32 blocos, criada na abertura. É o teto do alcance, uns 640 blocos.
- gc `+0x1D4` = distância até o pedaço que falta mais perto, menos 22,4. A neblina usa esse valor.
- `0x448100(shader, distância)` grava `fogScale = 1 / distância`. Chamadas do mundo: `0x4ADA12`, `0x4B14BD` (nuvens, 1,5x) e `0x4B1AB5`. O próprio jogo passa 1e9 para desenhar sem neblina.
- O jogo media tudo a partir da câmera (gc `+0x140`); o CWE usa o ponto para onde ela olha (gc `+0x158`, o personagem). Centro da grade: `0x49CF10`, `0x49CF4C`, `0x49CF82`, `0x49CF92`. Alcance: `0x489146` a `0x489177`. Testes do que é desenhado: `0x47F3C0` (terreno) e `0x47F760` (objetos).
- A neblina sai do vertex shader `0x6FD928`: névoa pela distância 3D e transição para o céu pela horizontal, as duas com `cameraPosition - ponto`. A cópia do CWE soma `c43` (personagem - câmera).
- `0x4B1564` chama `0x5C4800(mundo, x, y)` = quanto há de nuvens; 0 pula o desenho delas. O CWE devolve 0 com a câmera 60 blocos acima do personagem e olhando para baixo.

## Nível dos pets e Mestre dos mascotes (26/12)

- O pet nasce do item (`+0x10` nível, `+4` experiência). O CWE escreve ali, na cópia em jogador `+0x1D48` e na criatura o nível e a experiência do dono. Sem mexer na cópia, o jogo recriaria o pet.
- Habilidade (jogador `+0x1138`): `0x5EE7A0` só multiplicava a vida (`+0x178`, padrão 100) por `1 + 0,5 x 0x43C980(n)`, com `0x43C980(n) = 1 - 1/(1 + 0,1 n)`. Nível 5 = +17%, 10 = +25%, teto de 50%.
- O CWE usa o mesmo bônus nos golpes que os pets dão e recebem (`PetSkill`, em `CweApplyHit`), em todos os espaços. Armadura (`0x43CFF0`) não serve para isso: o multiplicador `+0x184` só vale para parte dela.

## Limite por item e clique preso (27/12)

- `0x43E4A0(criatura, item)` diz se cabe mais um: soma todas as pilhas iguais e o item preso ao cursor. Tipos 1 (poções e comida) e 11 (materiais): até 50. Tipo `0x14` (comida de pet): só 1. Os outros não têm limite. O número está em `0x43E53C` (`cmp ebx, 32h`); o CWE grava 99.
- Quem consulta: craft (`0x470A15`), pegar do chão (`0x47DAAA`, `0x47DC59`) e `0x497605` / `0x49973E`. `0x46EBE0`, que guarda o item, não confere limite nenhum.
- Clicar com o direito fora das janelas fecha a tela do jogo no aperto, e o ImGui podia não receber a soltura: ficava com o botão preso e ignorava os cliques seguintes. `ReleaseLostButtons` (overlay.cpp) compara com o estado real do mouse e solta.

## Geração do mundo mais rápida (`loader/src/fastgen.cpp`, 29/12)

Medido voando a 18 blocos/s com visão em 100% (Wine, 2 núcleos): cada zona de 256x256 levava uns 2 s e passou a 1,25 s; o terreno à vista no fim do voo foi de 230 para 420 blocos. O resultado foi comparado com o original, byte a byte, em 300 milhões de chamadas: nenhuma diferença.

| Endereço | O que é |
|---|---|
| `0x4C0EF0` | ruído suave `float (double x, double y)`, função pura: o CWE guarda os últimos resultados, uma tabela por thread |
| `0x5CADE0` | célula do mapa de regiões mais próxima de uma coluna; as contas precisam arredondar como `float` |
| `0x450C50` | muda o tamanho de uma coluna de blocos: alocava e copiava a cada bloco |
| `0x59A0E0` | luz `(x0, y0, x1, y1, margem, zona)`: 16 passadas por todos os blocos. O CWE só refaz as colunas ao lado das que mudaram |
| coluna | 32 bytes: `+0x10` z da base, `+0x18` blocos (4 bytes cada), `+0x1C` quantos |

- O arquivo é compilado com SSE2: no x87 os resultados mudariam, porque o Direct3D 9 deixa a thread principal em precisão simples.
- A thread do terreno (`0x4690A0`) faz um pedaço por volta (uns 10 ms). A espera da thread principal por travas é menor que 0,1%.
- Travadas que sobram: atualização do mundo, em boa parte a busca de caminho dos seguidores (`0x5A7EB0`).

## 4 GB de memória (29/12)

O `Cube.exe` não tem a marca `LARGE_ADDRESS_AWARE` e para em 2 GB; com visão em 100% ele já usava 1,36 GB. O instalador liga a marca (byte `PE + 22`, bit `0x20`) só na cópia. Testado com todo o espaço abaixo de 2 GB ocupado de propósito.

## O que vive em cada zona (`loader/src/spawns.h`, 29/12)

- `0x60FBAB` cria as criaturas de `zona + 0x18` que estão perto do jogador e ainda não existem. `SpawnData`: `+0x38` ms até poder voltar (a morte põe 20 minutos), `+0x3C` dia da morte, `+0x40`/`+0x44` horário em que aparece, `+0x48` id. No dia seguinte volta de qualquer jeito.
- Id = `(zonaY << 24) + (zonaX << 8) + índice`.
- Viajantes: hostilidade 3 com classe 1 a 4, fora das cidades. Dentro delas são os mestres de classe.
- Lugares (`0x6023B0` / `0x487DA0`), tipo em `+0x18`: 1 cidade, 2 montanhas, 3 floresta, 4 lago, 5 ruínas (região), 6 cânion, 7 vale, 10 portal, 11 rocha, 12 árvore, 14 ruínas, catacumbas ou palácio. Nível em `+0x24`: todos os monstros do lugar têm esse nível.
- Missão do próprio jogo no lugar: `+0x30` número, `+0x34` tipo, `+0x38` espécie, `+0x3C` nível, `+0x4C`/`+0x50` zona do alvo.
- Chefes de masmorra já vêm com `+0x178` entre 400 e 1500 e tamanho perto de 2.
- Objeto `0x15`: banca de feira, usada como banca de missões. O calçamento das cidades é o bloco de tipo 11.

## Raças e aparência (`loader/src/races.cpp`, 29/12)

- Jogador `+0x1D28` aponta para as escolhas, salvas no personagem: raça 0 a 7, `+4` gênero (byte), `+8` rosto, `+0xC` cabelo, `+0x10` cor (RGB).
- `0x43F7C0(espécie*, aparência*, escolhas*)` monta a aparência (criatura `+0x78`), ao carregar e na criação. Raça acima de 7 não muda a espécie: o CWE usa 100 + espécie.
- `0x428750(aparência)` cria uma vazia e `0x459800(destino, origem)` copia. Sem começar de uma vazia, só a cabeça aparece.
- Tela de criação (widget): raça `+0x18C`, classe `+0x190`, gênero `+0x194`, rosto `+0x198`, cabelo `+0x19C`, cores `+0x1A0`. Setas da raça: `0x42BA60` e `0x42BAB0`; aplica em `0x42C080`. Nome da raça: `0x428F2B`, escrito por `0x40E6F0` em `0x428F74`.

## Luz e sombras (`loader/src/shadows.cpp`, 29/12)

| Endereço | O que é |
|---|---|
| `0x448170(sol, contraluz, direção, ambiente)` | luzes da cena, chamada em `0x4B1A9C`; vão para `c34`, `c35`, `c33` e `c38` do vertex shader |
| `0x4AC6C9` | testa se cada coluna de terreno (32 x 32 blocos) carregada aparece na câmera; ela está travada nessa hora |
| coluna | `+0x18`/`+0x1C` posição em colunas, `+8` lista de malhas; malha: `+4` vértices, `+8` índices, `+0x10`/`+0x14` quantos vértices e triângulos, `+0x1C` altura |
| `0x4B1D9A`, `0x4E6E4D` | desenho do terreno e o dos modelos |

- Vértice: `xyz` e, em `w`, o número da face (0 a 5); cor em `COLOR` com a oclusão no `w`. O pixel shader do jogo só declara `v0.xyz`.
- A direção aponta para o sol e fica sempre no plano norte-sul (`x = 0`). O CWE a inclina 0,35 para leste, para haver sombra ao meio-dia.
- O mundo é desenhado de novo visto do sol em uma textura `R32F` com dois quadrados: um nítido perto do herói e um largo. As criaturas e plantas vêm do quadro anterior.
- O Direct3D deixa a thread principal em precisão simples: contas com a posição no mundo (8 milhões de blocos) erram uma fração de bloco. Subtraia em inteiros antes de converter.
- `c36` é a posição da câmera que o shader usa, e difere da matriz por uma fração de bloco pelo mesmo motivo.
- O Direct3D do Windows confere os shaders e o Wine não: no máximo uma constante diferente por instrução, e `lrp` não pode escrever em um registrador que lê. Para conferir antes: `D3DDisassemble` e `D3DAssemble` da `d3dcompiler_47.dll` da Microsoft.

## Som (`loader/src/sound.cpp`, 30/12)

- Todo som passa por `0x484350`: 101 números (0 a 100), cada um com seu `.wav` de `data2.db` (tabela em `0x485E90`). O volume final é multiplicado por `GameController+0x184` (`soundVolume`). `0x484320(gc, id)` toca na posição da câmera.
- Motor de som em `GameController+0x800714` (`XAudio2Engine`): `+0x04` toca música (`0x623980`), `+0x14` volume das duas músicas (`0x623A00`), `+0x18` toca um som, `+0x1C` carrega.
- Gemidos de quem leva dano: 60 a 80, um par (masculino, feminino) por raça. São gravados tão altos quanto os golpes, por isso têm volume próprio.
- **Não há música nesta versão:** nada chama `0x623980` e os `.db` não têm arquivo de música. `musicVolume` (`+0x188`) não tem efeito.

## Golpes, itens que caem e aliados (`bossfight.cpp`, `difficulty.cpp`, `allies.cpp`, 30/12)

- Golpe (`0x48` bytes): `+0x00` quem bate, `+0x08` quem apanha, `+0x10` dano, `+0x18` ms de atordoamento, `+0x20` posição, `+0x38` empurrão, `+0x45` tipo. Para bater de fora do jogo: `0x486290(eventos, golpe)` mostra na tela e `0x595A60(mundo, golpe, eventos, zonas)` aplica. As duas listas só existem dentro da atualização do mundo (`0x60C510`): `eventos` é o segundo parâmetro e `zonas` nasce em `0x60CD0B`.
- Criatura `+0x12C` = ms atordoada; `+0x40` = aceleração pedida pela IA.
- `0x59B180(mundo, criatura, zonas)` solta os itens de quem morre: 1 em 4 deixa um dos itens que veste (sempre, com a marca `0x200` em `+0x7E`), 1 em 10 um item extra, 1 em 50 uma fórmula. Quem tem a marca `0x18` larga restos (1 em 20) em vez de moedas. Vale para qualquer lado: contratados e erguidos também soltavam.
- Restos: item tipo `14`, `+4` semente, `+0x0C` raridade 1 a 3, `+0x10` nível. `0x59AEB0(mundo, item, posição, ângulo, escala, zonas)` põe um item no chão.
- A subida de nível soma quantos níveis a experiência pagar de uma vez.
- A IA de seguir (`0x43ACE0`) para a 4 blocos do alvo. Os aliados recebem um alvo falso, um pouco além do lugar de cada um.
- A vida das espécies varia até dez vezes no mesmo nível (a de número 70 tinha 27 mil no nível 10). Por isso os chefes têm piso e teto em relação à vida do jogador.

## Mochila, adaptação de itens e cama (`bag.cpp`, `movement.cpp`, 30/12)

- Criatura `+0x11DC`: abas da mochila, cada uma um vetor de `0x11C` bytes `{quantidade, item}`; espaço vazio tem quantidade 0. Aba aberta: janela `gc+0x800954`, `+0x1B4`. Platina: criatura `+0x1308`.
- Adaptar: janela `gc+0x800904`; `0x40F570` = item escolhido (recusa os já adaptados, marca `1` em item `+0x0E`), `0x40F4F0` = preço em platina, recalculado em `0x410B9B` para mostrar; pago em `0x47C748`. Preço original: `2 * 2^((nível + raridade - 1) / 4)` por nível, dobra a cada 4 níveis. Um chefe ou missão do jogo dá no máximo 51 moedas (`0x5968FA`).
- Dormindo: criatura `+0x68` = `0x54` (sentado = `0x53`). Escrever 0 ali não levanta: o objeto em uso repete a ação a cada ciclo (`0x60D5DA`).

## Modelos próprios e avisos na mira (`mirror.cpp`, `modsui.cpp`, 30/12)

- gc `+0x800724`: vetor com o modelo de cada tipo de objeto do mundo (`0x4E` entradas, montado em `0x462C14`). O desenho (`0x4B2D02`) confere o tamanho, então basta aumentar o vetor (`0x4871E0(vetor, quantos, &valor)`) para criar um tipo novo. O espelho é o tipo `0x50`.
- Modelo: `0x60` bytes de `0x68D668`; construtor `0x4E6A20(dispositivo, 0)`, com o dispositivo em gc `+0x310`; `0x4E7650(largura, profundidade, altura, rgb, 1)` recebe os voxels (preto = vazio). `0x4E7290(nome, banco, marca)` lê um `.cub`: do banco, ou do disco com banco 0.
- O tamanho do objeto (`+0x24`) estica o modelo para caber.
- Estalagens: os quartos têm camas (`0x13`) e criados-mudos (`0x14`) feitos em `0x5F21A1`. Um criado-mudo a cada 45 blocos vira espelho.
- gc `+0x800A84`: objeto na mira (zona x, zona y, índice). O aviso sai da tabela de `0x49D4AC`; tipos sem uso mostram "[R] Examine" em `0x496EF7`, trocado pelo nosso texto.
- Mascote principal: item em criatura `+0x1020`; zerar o item faz o jogo tirar a criatura.
