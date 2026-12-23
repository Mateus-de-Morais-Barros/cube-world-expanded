# -*- coding: utf-8 -*-
# Fonte da tradução da interface (textos UTF-16 dentro do Cube.exe).
# Gera assets/lang/pt-BR/ui.txt:  python tools/ui_ptbr_source.py
# Os textos em inglês precisam bater exatamente com o exe, inclusive espaços e \n.
UI = [
    # Criação de personagem
    ("New character", "Novo personagem"),
    ("LVL ", "NV "),
    ("Specialization: ", "Especialização: "),
    ("Human", "Humano"), ("Elf", "Elfo"), ("Dwarf", "Anão"), ("Orc", "Orc"), ("Goblin", "Goblin"),
    ("Lizard", "Lagarto"), ("Undead", "Morto-vivo"), ("Frogman", "Homem-sapo"),
    ("Race", "Raça"), ("Gender", "Gênero"),
    ("Warrior", "Guerreiro"), ("Ranger", "Patrulheiro"), ("Mage", "Mago"), ("Rogue", "Ladino"),
    ("Warrior ", "Guerreiro "), ("Ranger ", "Patrulheiro "), ("Mage ", "Mago "), ("Rogue ", "Ladino "),
    ("Class", "Classe"), ("Face ", "Rosto "), ("Face", "Rosto"), ("Haircut ", "Cabelo "), ("Haircut", "Cabelo"),
    ("Hair color", "Cor do cabelo"),
    ("Unknown", "Desconhecido"),
    # Criação de itens
    ("Requires water", "Requer água"),
    ("Requires Spinning Wheel", "Requer roda de fiar"),
    ("Requires Loom", "Requer tear"),
    ("Requires Furnace", "Requer fornalha"),
    ("Requires Anvil", "Requer bigorna"),
    ("Requires Saw", "Requer serra"),
    ("Requires Workbench", "Requer bancada"),
    ("Requires Campfire", "Requer fogueira"),
    # Atributos
    ("Power", "Poder"), ("HP", "VIDA"), ("ARMOR", "ARMADURA"), ("RESI", "RESIST. MÁGICA"),
    ("CRIT", "CHANCE CRÍTICA"), ("TEMPO", "VEL. DE ATAQUE"), ("REG", "REGENERAÇÃO"),
    ("Weapon Rating", "Poder da arma"), ("Armor Rating", "Poder da armadura"),
    ("Identification", "Identificação"),
    ("Block Power", "Poder de bloqueio"), ("Stealth", "Furtividade"),
    # Menus
    ("Please wait...", "Aguarde..."),
    ("Create Character", "Criar personagem"), ("Create World", "Criar mundo"), ("Back", "Voltar"),
    ("Multiplayer Worlds...", "Mundos multijogador..."), ("Connect to server", "Conectar ao servidor"),
    ("Connect", "Conectar"), ("Name", "Nome"), ("Seed (must be a number)", "Semente (só números)"),
    ("Server address", "Endereço do servidor"),
    ("Select", "Selecionar"), ("Delete Character", "Excluir personagem"), ("Delete World", "Excluir mundo"),
    ("Create", "Criar"),
    ("Singleplayer worlds...", "Mundos de um jogador..."), ("Multiplayer worlds...", "Mundos multijogador..."),
    ("New world", "Novo mundo"), ("Explored: ", "Explorado: "), ("Seed: ", "Semente: "),
    ("Start Game", "Iniciar jogo"), ("Options", "Opções"), ("Exit", "Sair"), ("Start Menu", "Menu inicial"),
    ("Exit Game", "Sair do jogo"),
    # Opções
    ("Apply", "Aplicar"), ("Cancel", "Cancelar"), ("Windowed", "Janela"), ("Fullscreen", "Tela cheia"),
    ("Mode", "Modo"), ("Resolution", "Resolução"), ("Disabled", "Desligado"), ("Anti-aliasing", "Antisserrilhado"),
    ("Render Distance", "Distância de visão"), ("Sound FX Volume", "Volume dos efeitos"),
    ("Music Volume", "Volume da música"), ("Camera Speed", "Velocidade da câmera"),
    ("Camera Smoothness", "Suavidade da câmera"), ("Invert Y Axis", "Inverter eixo Y"),
    ("FPS Limit", "Limite de FPS"), ("Language", "Idioma"),
    # Equipamento e inventário
    ("Left\nWeapon", "Arma\nesquerda"), ("Right\nWeapon", "Arma\ndireita"),
    ("Left Ring", "Anel esquerdo"), ("Right Ring", "Anel direito"), ("Neck", "Pescoço"),
    ("Shoulder", "Ombros"), ("Hands", "Mãos"), ("Feet", "Pés"), ("Light", "Luz"),
    ("Special", "Especial"), ("Pet", "Mascote"),
    ("Currently equipped", "Equipado agora"), ("Skills", "Habilidades"),
    ("Equipment", "Equipamento"), ("Items", "Itens"), ("Ingredients", "Ingredientes"),
    ("Weapons", "Armas"), ("Armor", "Armaduras"), ("Amulets", "Amuletos"), ("Cooking", "Culinária"),
    ("Alchemy", "Alquimia"), ("Formulas", "Fórmulas"), ("Vendor", "Vendedor"),
    ("Formula: ", "Fórmula: "), ("Pet: ", "Mascote: "),
    (" (adapted)", " (adaptado)"), ("Already known", "Já conhecido"), ("Ridable", "Montável"),
    ("Upgrades ", "Melhorias "), ("Weapon Customization", "Personalização de arma"),
    # Rede
    ("Disconnected.\n", "Desconectado.\n"), ("Connected.\n", "Conectado.\n"),
    ("Error: could not connect to server.", "Erro: não foi possível conectar ao servidor."),
    ("Connection error.", "Erro de conexão."), ("Connection error", "Erro de conexão"),
    ("Error: Server has different version (", "Erro: o servidor tem outra versão ("),
    (") than client (", ") que o cliente ("),
    ("Error: Server is full.", "Erro: o servidor está cheio."),
    # Mensagens
    ("Pet name too long", "Nome do mascote muito longo"),
    ("You can't carry more of these items.\n", "Você não consegue carregar mais destes itens.\n"),
    ("You receive ", "Você recebeu "), (" receives ", " recebeu "),
    ("There is already a character with that name.", "Já existe um personagem com esse nome."),
    ("There is already a world with that name.", "Já existe um mundo com esse nome."),
    ("You receive a mana cube.\n", "Você recebeu um cubo de mana.\n"),
    ("You gain one skill point.\n", "Você ganhou um ponto de habilidade.\n"),
    ("LEVEL UP!", "SUBIU DE NÍVEL!"), ("You gain ", "Você ganhou "),
    (" HIT", " GOLPE"), (" HITS", " GOLPES"),
    ("There is nothing special.", "Não há nada de especial."),
    # Magias e habilidades
    ("Fire Explosion", "Explosão de fogo"), ("Fire Swirl", "Redemoinho de fogo"), ("Fire Vortex", "Vórtice de fogo"),
    ("Water Swirl", "Redemoinho de água"), ("Water Vortex", "Vórtice de água"), ("Firebolt", "Dardo de fogo"),
    ("Fireball", "Bola de fogo"), ("Fire Salvo", "Rajada de fogo"), ("Water Salvo", "Rajada de água"),
    ("Fireray", "Raio de fogo"), ("Firebeam", "Feixe de fogo"), ("Healing Stream", "Corrente de cura"),
    ("Water drop", "Gota d'água"), ("Water splash", "Jato d'água"), ("Explosion", "Explosão"),
    ("Summon", "Invocação"), ("Teleport to City", "Voltar à cidade"), ("Teleport", "Teletransporte"),
    # HUD
    (" °C  HUM ", " °C  UMID "), ("TIME ", "HORA "),
    ("[R] Revive", "[R] Reviver"), ("[R] Talk", "[R] Conversar"), ("[R] Ride", "[R] Montar"),
    ("[R] Open", "[R] Abrir"), ("[R] Close", "[R] Fechar"), ("[R] Sit Down", "[R] Sentar"),
    ("[R] Sleep", "[R] Dormir"), ("[R] Teleport", "[R] Teletransportar"),
    ("[R] Use Furnace", "[R] Usar fornalha"), ("[R] Use Anvil", "[R] Usar bigorna"),
    ("[R] Use Spinning Wheel", "[R] Usar roda de fiar"), ("[R] Use Loom", "[R] Usar tear"),
    ("[R] Use Saw", "[R] Usar serra"), ("[R] Use Workbench", "[R] Usar bancada"),
    ("[R] Use Customization Bench", "[R] Usar bancada de personalização"), ("[R] Examine", "[R] Examinar"),
]

# Textos de 8 bits (não UTF-16) do exe: só letras sem acento ou Latin-1.
ANSI = [
    ("Male", "Masculino"),
    ("Female", "Feminino"),
    # Atributos na descrição dos itens (0x702918)
    ("DMG ", "DANO "), ("HP ", "VIDA "), ("ARMOR ", "ARMADURA "), ("RESI ", "RESIST. MÁGICA "),
    ("TEMPO ", "VEL. DE ATAQUE "), ("CRIT ", "CHANCE CRÍTICA "), ("REG ", "REGENERAÇÃO "),
]


def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")

if __name__ == "__main__":
    import os, sys, json
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "assets", "lang", "pt-BR", "ui.txt")
    # Opcional: valida contra a lista extraída do exe (tools/find_wide_strings.py)
    if len(sys.argv) > 1:
        known = {x["text"] for x in json.load(open(sys.argv[1], encoding="utf-8"))}
        missing = [e for e, _ in UI if e not in known]
        if missing:
            print("Não existem no exe:", missing); sys.exit(1)
    seen = set()
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Cube World Expanded - tradução da interface (pt-BR)\n")
        f.write("# Gerado por tools/ui_ptbr_source.py. Formato: \"inglês\" = \"português\"\n")
        f.write("# Escapes: \\n (nova linha), \\\" (aspas), \\\\ (barra)\n\n")
        for en, pt in UI:
            assert en not in seen, en
            seen.add(en)
            f.write('"%s" = "%s"\n' % (esc(en), esc(pt)))
        f.write("\n# Textos de 8 bits\n")
        for en, pt in ANSI:
            f.write('ansi "%s" = "%s"\n' % (esc(en), esc(pt)))
    print("ok:", len(UI) + len(ANSI), "textos ->", os.path.normpath(out))
