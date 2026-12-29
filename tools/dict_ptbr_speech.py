# -*- coding: utf-8 -*-
# Tradução PT-BR dos textos (falas, descrições de habilidades e missões) do dict_en.xml.
#
# Sintaxe do jogo:
#   [texto $estilo]   destaque ($stress, $number, $creature, $item, $zone, $object, $name)
#   @variavel         valor inserido pelo jogo (@creature_singular, @scenery_singular, @num...)
#   %                 quebra de parágrafo
#   { #cond texto | #cond texto }   escolhe o trecho pela etiqueta da variável
#       (ex.: #creature_f = a criatura tem a etiqueta "f"). As etiquetas são definidas
#       em dict_ptbr_names.py: m, f, mp, fp.
# No original em inglês boa parte das missões ficou em alemão; aqui tudo vai para o português.

NO = "{ #scenery_m no | #scenery_f na | #scenery_mp nos | #scenery_fp nas } [@scenery_singular $zone]"
NO_CAP = "{ #scenery_m No | #scenery_f Na | #scenery_mp Nos | #scenery_fp Nas } [@scenery_singular $zone]"
O_SCN = "{ #scenery_m o | #scenery_f a | #scenery_mp os | #scenery_fp as } [@scenery_singular $zone]"
UM = "{ #creature_m um | #creature_f uma }"
UM_CAP = "{ #creature_m Um | #creature_f Uma }"
O = "{ #creature_m o | #creature_f a }"
OS = "{ #creature_m os | #creature_f as }"
ELES = "{ #creature_m eles | #creature_f elas }"
COOLDOWN = "O tempo de recarga é de [@{0} $number] segundos"

SPEECH = {
    # ---------------------------------------------------------------- especializações
    "specialization:warrior:berserker": [
        "[Berserker $stress]",
        "Berserkers se lançam no meio da briga para derrotar os inimigos com golpes furiosos.",
        "[Fúria do Berserker $stress]: sua velocidade de ataque aumenta a cada golpe.",
    ],
    "specialization:warrior:guardian": [
        "[Guardião $stress]",
        "Guardiões aguentam os ataques mais fortes e as maiores multidões de inimigos. São ótimos para proteger os aliados.",
        "[Resistência $stress]: sua vida aumenta em [25% $number].",
        "[Barricada $stress]: seu bloqueio com escudo dura o dobro do normal. Além disso, você pode aparar dano com qualquer arma.",
    ],
    "specialization:ranger:scout": [
        "[Batedor $stress]",
        "Batedores são combatentes à distância ágeis, que atacam os inimigos com golpes rápidos.",
        "[Intuição $stress]: seus ataques têm chance de deixar o próximo ataque especial com carga instantânea.",
    ],
    "specialization:ranger:sniper": [
        "[Atirador de elite $stress]",
        "Atiradores de elite se escondem para eliminar os inimigos com tiros certeiros.",
        "[Série de acertos $stress]: sua velocidade de ataque aumenta a cada golpe.",
    ],
    "specialization:mage:fire": [
        "[Mago do fogo $stress]",
        "Magos do fogo usam a força das chamas para queimar os inimigos com feitiços perigosos.",
        "[Faísca $stress]: seus ataques têm chance de tornar o próximo ataque especial instantâneo e gratuito.",
    ],
    "specialization:mage:water": [
        "[Mago da água $stress]",
        "Magos da água lançam poderosos feitiços de água para combater inimigos e curar aliados.",
        "[Torrente $stress]: sua velocidade de ataque aumenta a cada golpe.",
    ],
    "specialization:rogue:assassin": [
        "[Assassino $stress]",
        "Assassinos são especialistas em se esgueirar e atacar sem ser vistos.",
        "[Caminho das sombras $stress]: cada ataque especial aumenta sua furtividade. [Furtividade $stress] aumenta o dano, a chance de crítico e regenera MP.",
    ],
    "specialization:rogue:ninja": [
        "[Ninja $stress]",
        "Ninjas são lutadores corpo a corpo rápidos, especialistas em esquiva e contra-ataques.",
        "[Contra-ataque $stress]: você se esquiva de todos os ataques enquanto executa um ataque especial.",
        "[Evasão $stress]: sempre que se esquiva de um ataque, você ganha [25 MP $number] e seu próximo ataque especial será crítico.",
    ],

    # ---------------------------------------------------------------- habilidades
    "skill:level": "% % [NV @level $number] %",
    "skill:nextlevel": "% % [Próximo nível $stress] %",
    "description:SkillPetTaming": ["[Mestre dos mascotes $stress]", "Seus mascotes ficam mais fortes."],
    "details:SkillPetTaming": "A vida, o dano e a defesa dos seus mascotes aumentam em [@health $number].",
    "description:SkillPetRiding": ["[Montaria $stress]", "Permite montar em mascotes para viajar mais rápido."],
    "details:SkillPetRiding": "Sua velocidade de montaria é de [@ridingspeed $number].",
    "description:SkillClimbing": ["[Escalada $stress]", "Permite escalar paredes íngremes com mais eficiência."],
    "details:SkillClimbing": "Você gasta [@climbingpower $number] menos fôlego ao escalar.",
    "description:SkillHangGliding": ["[Asa-delta $stress]", "Permite usar asas-delta."],
    "details:SkillHangGliding": "Sua velocidade de voo é de [@flyingspeed $number].",
    "description:SkillSwimming": ["[Natação $stress]", "Permite nadar mais rápido."],
    "details:SkillSwimming": "Sua velocidade de nado é de [@swimmingspeed $number].",
    "description:SkillBoatDriving": ["[Navegação $stress]", "Permite usar barcos."],
    "details:SkillBoatDriving": "Sua velocidade de barco é de [@boatspeed $number].",
    "description:AbilitySmash": ["[Esmagar $stress]", "Você salta até o ponto escolhido e esmaga os inimigos próximos."],
    "details:AbilitySmash": COOLDOWN.format("smashcooldown") + ".",
    "description:AbilityCyclone": ["[Ciclone $stress]", "Você gira por [@cycloneduration $number] segundos e ataca todos os inimigos ao redor."],
    "details:AbilityCyclone": COOLDOWN.format("cyclonecooldown") + ".",
    "description:AbilityBulwark": [
        "[Baluarte $stress]",
        "Você reúne suas forças para ficar imune a atordoamentos e sofrer menos dano.",
        "Pode ser usado mesmo quando você está atordoado.",
        "Dura [@bulwarkduration $number] segundos.",
    ],
    "details:AbilityBulwark": COOLDOWN.format("bulwarkcooldown") + " e você sofre [@bulwarkamount $number] menos dano.",
    "description:AbilityWarFrenzy": [
        "[Frenesi de guerra $stress]",
        "Você entra em frenesi e carrega seus ataques especiais mais rápido.",
        "Dura [@warfrenzyduration $number] segundos.",
    ],
    "details:AbilityWarFrenzy": COOLDOWN.format("warfrenzycooldown") + " e você carrega ataques especiais [@warfrenzyamount $number] mais rápido.",
    "description:AbilityRangerKick": ["[Chute $stress]", "Você empurra todos os inimigos próximos com um chute certeiro. Os inimigos podem ficar atordoados."],
    "details:AbilityRangerKick": COOLDOWN.format("rangerkickcooldown") + " e o empurrão aumenta em [@rangerkickknockback $number].",
    "description:AbilityRetreat": ["[Recuar $stress]", "Você salta para trás para se proteger."],
    "details:AbilityRetreat": COOLDOWN.format("retreatcooldown") + " e a distância do salto aumenta em [@retreatdistance $number].",
    "description:AbilityAim": [
        "[Mirar $stress]",
        "Você se deita e se camufla em furtividade. [Furtividade $stress] aumenta o dano, a chance de crítico e regenera MP.",
        "É cancelado se você se mover.",
    ],
    "details:AbilityAim": COOLDOWN.format("aimcooldown") + " e você entra em furtividade [@aimstealth $number] mais rápido.",
    "description:AbilitySwiftness": [
        "[Agilidade do batedor $stress]",
        "Graças à sua agilidade, você se move e ataca mais rápido.",
        "Dura [@swiftnessduration $number] segundos.",
    ],
    "details:AbilitySwiftness": "Sua velocidade de movimento e de ataque aumenta em [@swiftnessamount $number]. " + COOLDOWN.format("swiftnesscooldown") + ".",
    "description:AbilityFireExplosion": ["[Explosão de fogo $stress]", "Você conjura uma explosão poderosa que queima os inimigos próximos e os arremessa para longe. Pode atordoar os inimigos."],
    "details:AbilityFireExplosion": COOLDOWN.format("fireexplosioncooldown") + " e o arremesso aumenta em [@fireexplosionknockback $number].",
    "description:AbilityManaShield": ["[Escudo de mana $stress]", "Um escudo mágico protege você e absorve dano por até [@manashieldduration $number] segundos."],
    "details:AbilityManaShield": COOLDOWN.format("manashieldcooldown") + " e você absorve [@manashieldpower $number] mais dano.",
    "description:AbilityTeleport": ["[Teletransporte $stress]", "Você se teletransporta para o local escolhido."],
    "details:AbilityTeleport": COOLDOWN.format("teleportcooldown") + ".",
    "description:AbilityHealingStream": ["[Corrente de cura $stress]", "Você lança uma corrente de água mágica que cura o aliado escolhido ou você mesmo."],
    "details:AbilityHealingStream": "O custo de mana é de [@healingstreamcost $number] MP.",
    "description:AbilityIntercept": ["[Interceptar $stress]", "Você avança rapidamente até o local escolhido e ataca os inimigos próximos com sua habilidade especial."],
    "details:AbilityIntercept": COOLDOWN.format("interceptcooldown") + ".",
    "description:AbilityShuriken": ["[Chuva de shurikens $stress]", "Você dá um mortal para trás para se proteger e lança vários shurikens nos inimigos."],
    "details:AbilityShuriken": COOLDOWN.format("shurikencooldown") + ".",
    "description:AbilityCamouflage": ["[Camuflagem $stress]", "Você se camufla dos inimigos e continua em furtividade mesmo em combate. [Furtividade $stress] aumenta o dano, a chance de crítico e a regeneração de MP."],
    "details:AbilityCamouflage": COOLDOWN.format("camouflagecooldown") + " e a duração é de [@camouflageduration $number] segundos.",
    "description:AbilitySneak": ["[Esgueirar $stress]", "Você se esconde nas sombras para se camuflar. [Furtividade $stress] aumenta o dano, a chance de crítico e a regeneração de MP."],
    "details:AbilitySneak": "Sua velocidade ao se esgueirar aumenta em [@sneakspeed $number] e sua furtividade aumenta em [@sneakstealth $number].",

    "materialitem": "@item de @material",
    "explored": ["Você já explorou " + O_SCN + "?", "Olha, marquei o local no seu [mapa $stress]!"],

    # ---------------------------------------------------------------- conversa dos moradores
    "random:1": "Como vai?",
    "random:2": "O tempo está ótimo!",
    "random:3": ["Adoro acampar.", "No [Cube World $stress]!"],
    "random:4": "Você tem cara de aventureiro!",
    "random:5": "Está procurando [@itemvendoritem_plural $item]? Visite a [Loja de Itens $stress]!",
    "random:6": "Está procurando armas? Visite a [Loja de Armas $stress]!",
    "random:7": "Encontrou [Restos $stress]? Visite o [Identificador $stress]!",
    "random:8": "Gostei do seu estilo!",
    "random:9": "Você tem uma aparência estranha!",
    "random:10": "Eu conheço você?",
    "random:11": "{ #pet_m Meu | #pet_f Minha } [@pet_singular $creature] é uma graça!",
    "random:12": "Tenho um [Mascote $stress] novo. { #pet_m É um | #pet_f É uma } [@pet_singular $creature]. Eu adoro!",
    "random:13": "Gostei do seu nome.",
    "random:14": "Nunca vi você por aqui. Você é aventureiro?",
    "random:15": "Meu esporte favorito é [Asa-delta $stress].",
    "random:16": "Minha escalada está em 285. Devo ser o melhor escalador do Cube World!",
    "random:17": "Adoro velejar!",
    "random:18": "Adoro a natureza!",
    "random:19": "Eu adoraria ter { #pet_m um | #pet_f uma } [@pet_singular $creature] de estimação.",
    "random:20": "Não gosto de caminhar. Prefiro cavalgar.",
    "random:21": "[@monster_plural $creature] são muito fortes.",
    "random:22": "Masmorras são lugares muito perigosos. Não esqueça de levar algumas poções.",
    "random:23": "Eu tenho minha própria casa!",
    "random:24": "Minha comida favorita é sopa de ginseng.",
    "random:25": "Você vai poder usar bombas melhores quando ficar mais forte.",
    "random:26": ["Algumas rochas podem ser destruídas com bombas.", "Você pode comprá-las na [Loja de Itens $stress]!"],
    "random:27": "Estou juntando dinheiro para comprar uma asa-delta.",
    "random:28": "Estou juntando dinheiro para comprar um barco.",
    "random:29": "Adoro viajar para cidades de outras terras.",
    "random:30": "Adoro viajar de cidade em cidade.",
    "petfood": "Sabe o que [@creature_plural $creature] gostam de comer? [@food_plural $item], é claro!",
    "innkeeper": "Você pode descansar na nossa pousada entre [as seis da tarde $stress] e [as seis da manhã $stress].",

    # ---------------------------------------------------------------- missões
    "description:monster": [
        UM_CAP + " [@creature_singular $creature] { #creature_m foi visto | #creature_f foi vista } " + NO + "!",
        "Você precisa derrotar essa criatura!",
    ],
    "objective:monster": "Derrote " + O + " [@creature_singular $creature] " + NO + ".",
    "description:rareboss": [
        NO_CAP + ", " + UM + " [@creature_singular $creature] { #creature_m chamado | #creature_f chamada } [@name $name] está causando confusão.",
        "Você precisa enfrentar { #creature_m esse inimigo | #creature_f essa inimiga }! Mas cuidado: { #creature_m ele | #creature_f ela } é muito mais forte que [@creature_plural $creature] comuns.",
    ],
    "objective:rareboss": "Derrote [@name $name], " + O + " [@creature_singular $creature], " + NO + ".",
    "description:villagerareboss": [
        UM_CAP + " [@creature_singular $creature] fora do comum está atacando os moradores de [@scenery_singular $zone]!",
        "Você precisa expulsar { #creature_m esse inimigo | #creature_f essa inimiga }! Parece que se chama [@name $name].",
    ],
    "objective:villagerareboss": "Derrote [@name $name], " + O + " [@creature_singular $creature], " + NO + ".",
    "description:villagemonster": [
        UM_CAP + " [@creature_singular $creature] está atacando a cidade! Os moradores precisam de você!",
        "Você precisa derrotar " + O + " [@creature_singular $creature]!",
    ],
    "objective:villagemonster": "Derrote " + O + " [@creature_singular $creature] " + NO + ".",
    "description:invasion": [
        "Bandos de [@creature_plural $creature] estão aterrorizando a região inteira! Você precisa fazer alguma coisa.",
        "Derrote o máximo de [@creature_plural $creature] que puder!",
    ],
    "objective:invasion": "Derrote " + OS + " [@creature_plural $creature] nas [Terras de @land $zone].",
    "description:caveinvasion": [
        "Ultimamente têm aparecido [@creature_plural $creature] em [cavernas $zone] por toda parte.",
        "São um perigo para qualquer aventureiro!",
        "Encontre " + OS + " [@creature_plural $creature] nas [cavernas $zone] e lute contra " + ELES + "!",
    ],
    "objective:caveinvasion": "Encontre " + OS + " [@creature_plural $creature] nas [cavernas $zone] e lute contra " + ELES + ".",
    "description:riverinvasion": [
        "Há cada vez mais relatos de ataques de [@creature_plural $creature]!",
        "Parece que " + ELES + " aparecem principalmente perto de [rios $zone].",
        "Procure nos [rios $zone] de toda a região e enfrente " + OS + " [@creature_plural $creature]!",
    ],
    "objective:riverinvasion": "Procure nos [rios $zone] de toda a região e enfrente " + OS + " [@creature_plural $creature].",
    "description:dungeon": [
        "{ #zone_m No | #zone_f Na | #zone_mp Nos | #zone_fp Nas } [@zone_singular $zone] parece ter se instalado um novo [soberano $creature].",
        "Ele é muito poderoso e muito perigoso!",
        "Você precisa invadir { #zone_m o | #zone_f a | #zone_mp os | #zone_fp as } [@zone_singular $zone] e derrotar o [soberano $creature].",
    ],
    "objective:dungeon": "Derrote o soberano " + NO + ".",
    "description:sceneryinvasion": [
        "[@creature_plural $creature] { #creature_m foram vistos | #creature_f foram vistas } " + NO + "! Precisamos expulsar " + ELES + "!",
        "Derrote o máximo de [@creature_plural $creature] que puder!",
    ],
    "objective:sceneryinvasion": "Derrote " + OS + " [@creature_plural $creature] " + NO,
    "description:villageinvasion": [
        "[@creature_plural $creature] invadiram a cidade! Estão atacando tudo e todos!",
        "Precisamos expulsar os invasores! Derrote o máximo de [@creature_plural $creature] que puder!",
    ],
    "objective:villageinvasion": "Derrote " + OS + " [@creature_plural $creature] " + NO + ".",
    "description:gang": [
        "Um [bando de @creature_plural $creature] está causando problemas " + NO + ".",
        "Eles já atacaram e roubaram vários moradores!",
        "Vá lá e mostre quem manda!",
    ],
    "objective:gang": "Derrote o [bando de @creature_plural $creature] " + NO + ".",
    "description:gangboss": [
        "Um grupo de [@creature_plural bandidos $creature] está aterrorizando a região!",
        "Parece que eles andam " + NO + ".",
        "Você precisa derrotar o líder do grupo, [@name $name]!",
    ],
    "objective:gangboss": "Derrote [@name $name], líder dos [@creature_plural bandidos $creature], " + NO + ".",
    "objective:kill:creatures": "Derrote " + OS + " @creature_plural.",
    "objective:killsome": "Derrote " + OS + " @creature_plural (@num/@amount)",
    "experience": [
        "Você cumpriu todas as tarefas muito bem! Mas ainda precisa de mais prática.",
        "Vamos conversar de novo quando você tiver [mais experiência $stress]!",
    ],
    "mission:giveup": "Quer desistir da sua missão atual?",
    "level": ["Não tenho mais nada para te ensinar.", "Viaje para uma [região de NV @level $zone] e procure um mestre por lá!"],

    # ---------------------------------------------------------------- treinamento de classe
    "title:mage:1.1": "Audiência com o mestre",
    "objective:mage:master": "Fale com o [Mestre Mago $creature] no [Bairro dos Aventureiros $zone].",
    "title:mage:1.2": "Uma arma mágica",
    "objective:gather": "Colete [@item_plural $item] (@num/@amount)",
    "objective:craft": "Fabrique [@item_singular $item] (@num/@amount)",
    "speech:mage:1.2.1": [
        "Então você quer se tornar mago? Bem, você parece ter talento!",
        "Mas antes de começarmos o treinamento, você precisa de um [Cajado $item]!",
        "Todo aprendiz de magia precisa fabricar o próprio [Cajado $item].",
        "Seu primeiro [Cajado $item] será feito de [Madeira $item]! Há [Arbustos $creature] crescendo por toda a região.",
        "Corte alguns deles e traga um pouco de [Madeira $item]!",
    ],
    "speech:mage:1.2.2": [
        "Ah, muito bem! Agora só falta fabricar seu [Cajado $item].",
        "Procure a [Bancada $object] no [Bairro dos Artesãos $zone] e faça um [Cajado $item]!",
    ],
    "title:mage:1.3": "A prática leva à perfeição",
    "speech:mage:1.3": [
        "Vejo que você terminou seu [Cajado $item]!",
        "Agora vou te ensinar o [Choque de Fogo $stress].",
        "Equipe seu cajado e teste o [Choque de Fogo $stress] em um [Boneco de treino $creature]!",
    ],
    "objective:mage:1.3": "Pratique [Choque de Fogo $stress] (@num/@amount)",
    "title:mage:1.4": "Um assunto gosmento",
    "objective:mage:1.4": "[Gosmas $creature] derrotadas (@num/@amount)",
    "speech:mage:1.4": [
        "Parece que você tem mesmo talento! Chegou a hora de enfrentar [monstros $creature] de verdade.",
        "Derrote algumas [Gosmas $creature] para treinar suas habilidades de combate.",
        "Normalmente você encontra [Gosmas $creature] em [cavernas $zone]!",
    ],
    "title:warrior:1.1": "Audiência com o mestre",
    "objective:warrior:master": "Fale com o [Mestre Guerreiro $creature] no [Bairro dos Aventureiros $zone].",
    "title:warrior:1.2": "A arma de um guerreiro",
    "speech:warrior:1.2.1": [
        "Então você quer se tornar [Guerreiro $stress]? Tudo bem, eu vou te treinar.",
        "Mas antes de começarmos o treinamento, você precisa de uma arma!",
        "Sua primeira arma será uma [Maça de guerra $item]! E você mesmo precisa fabricá-la.",
        "Sua [Maça de guerra $item] será feita de [Madeira $item]! Há [Arbustos $creature] crescendo por toda a região.",
        "Corte alguns deles e traga um pouco de [Madeira $item]!",
    ],
    "speech:warrior:1.2.2": [
        "Bom trabalho! Agora só falta fabricar sua [Maça de guerra $item].",
        "Procure a [Bancada $object] no [Bairro dos Artesãos $zone] e faça uma [Maça de guerra $item]!",
    ],
    "title:warrior:1.3": "A prática leva à perfeição",
    "speech:warrior:1.3": [
        "Vejo que você terminou sua [Maça de guerra $item]!",
        "Agora vou te ensinar o [Golpe Esmagador $stress].",
        "Equipe sua [Maça de guerra $item] e teste o [Golpe Esmagador $stress] em um [Boneco de treino $creature]!",
    ],
    "objective:warrior:1.3": "Pratique [Golpe Esmagador $stress] (@num/@amount)",
    "title:warrior:1.4": "Um assunto gosmento",
    "objective:warrior:1.4": "[Gosmas $creature] derrotadas (@num/@amount)",
    "speech:warrior:1.4": [
        "Sim, você tem mesmo talento para [Guerreiro $stress]. Chegou a hora de enfrentar [monstros $creature] de verdade.",
        "Derrote algumas [Gosmas $creature] para treinar suas habilidades de combate.",
        "Normalmente você encontra [Gosmas $creature] em [cavernas $zone]!",
    ],
    "speech:warrior:2.1": "O treinamento continua!",
    "title:defeatfirstcreature": "Derrote " + UM + " [@creature_singular $creature] !",
    "objective:defeatfirst": "[@creature_singular $creature] { #creature_m derrotado | #creature_f derrotada } (@num/@amount)",
    "title:defeatcreatures": "Derrote @num [@creature_plural $creature] !",
    "objective:defeatcreatures": "[@creature_plural $creature] { #creature_m derrotados | #creature_f derrotadas } (@num/@amount)",
}
