# Plan — Progression du jeu, déblocages HostilePlanet et voix d'ADO

> **Objectif** : accrocher les systèmes et les répliques d'ADO aux **phases réelles du jeu**
> (Space Elevator / tiers), et non à une numérotation propre au mod.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-09

## Contexte

Satisfactory a déjà une progression, lisible par le joueur et exposée par le code : cinq phases de
Project Assembly, chacune ouvrant des tiers de milestones. Un mod qui invente ses propres « phases »
crée une deuxième horloge que rien n'affiche à l'écran — le joueur ne peut ni la lire ni la prévoir.

Ce document accroche donc HostilePlanet à la progression existante : pour chaque phase du jeu, ce que
le mod débloque, et ce qu'ADO dit. La montée de la menace suit des événements que le joueur
**reconnaît** (première centrale à charbon, premier baril de pétrole, premier réacteur nucléaire),
pas un compteur invisible.

Hors périmètre : le pipeline technique TTS → Wwise → `UFGMessage` (couvert par
[recettes/voix-et-messages-ado.md](recettes/voix-et-messages-ado.md)), l'équilibrage chiffré du Threat, et le **détail de
l'arsenal** (recettes, matériaux, arbre des tourelles) — couvert par
[plan_arsenal_et_defenses.md](plan_arsenal_et_defenses.md). Ce document-ci dit *quand* un bloc
arrive et *ce qu'ADO en dit* ; l'autre dit *ce que le bloc contient*.

## La progression réelle du jeu

Relevé dans les assets du starter project, pas de mémoire :

- `Content/FactoryGame/GamePhases/GP_Project_Assembly_Phase_0..7` — huit data assets `UFGGamePhase`.
  Phase 0 est l'amorçage (aucun coût), phases 1 à 5 sont les livraisons au Space Elevator,
  phases 6 et 7 n'ont pas de coût (états terminaux).
- `Content/FactoryGame/Schematics/Progression/Schematic_<tier>-<milestone>.uasset` — 9 tiers :
  3, 4, 4, 5, 8, 6, 7, 7, 6 milestones pour les tiers 1 à 9.
- Le coût de chaque phase, lu dans les assets, en `Desc_SpaceElevatorPart_N` :

| Phase | Pièces exigées (`Desc_SpaceElevatorPart_N`) | Nom courant | Ouvre |
|---|---|---|---|
| 1 | 1 | Smart Plating | tiers 3-4 |
| 2 | 1, 2, 3 | + Versatile Framework, Automated Wiring | tiers 5-6 |
| 3 | 2, 4, 5 | + Modular Engine, Adaptive Control Unit | tiers 7-8 |
| 4 | 6, 7, 8, 9 | Assembly Director System, Magnetic Field Generator, Thermal Propulsion Rocket, Nuclear Pasta | tier 9 |
| 5 | 9, 10, 11, 12 | + Biochemical Sculptor, AI Expansion Server, Ballistic Warp Drive | fin de partie |

> 💡 Les **numéros** de pièce et la structure des coûts viennent des assets. Les **noms courants** et
> la correspondance phase → tiers ouverts viennent de la connaissance du jeu : les `FText` des assets
> sont localisés dans des `.locres` absents du starter project. À revérifier en jeu au premier test.

**Côté code**, le mod dispose de tout ce qu'il faut pour se brancher là-dessus :
`UFGGamePhaseManager` (`Source/FactoryGame/Public/FGGamePhaseManager.h`) expose `GetGamePhase()`,
`GetGamePhaseForTechTier()` et le delegate `FOnGamePhaseChanged`, et
`UFGGamePhaseReachedDependency` permet de conditionner un déblocage sans une ligne de C++.

## Décisions

| Choix | Retenu | Alternative écartée |
|---|---|---|
| Colonne vertébrale | les **phases de Project Assembly** et les tiers du jeu | des « phases » propres au mod (1 Exploration → 5 Cataclysme) : invisibles pour le joueur, aucune ancre à l'écran — première version de ce doc, abandonnée |
| Montée du Threat | ancrée sur des **jalons industriels reconnaissables** (charbon, pétrole, nucléaire) | un seuil numérique pur : le joueur subit sans comprendre la cause |
| Rôle d'ADO vs ADA | ADO commente **la menace et la défense** ; ADA garde la progression FICSIT | doubler ADA sur ses propres sujets |
| Ton | corporate FICSIT, calme, litote — l'ironie naît du décalage entre le calme et la situation | ton militaire / alarmiste : sonne comme un autre jeu |
| Langue | anglais, comme tout le doublage du jeu | français : incohérent avec ADA en jeu |
| Longueur | 1 phrase, 2 max — une réplique = un segment de sous-titre | tirades : la popup ne redimensionne pas (recette, étape 14) |

## Deux natures d'événement

Toutes les répliques ne se déclenchent pas de la même façon, et confondre les deux est le plus sûr
moyen de rendre ADO insupportable.

| Nature | Comportement | Exemples |
|---|---|---|
| **Jalon** (`Once`) | Une seule fois par partie, jamais rejoué. Porte la narration : le joueur découvre un système. | `ADO_Loot_FirstHarvest`, `ADO_Wave_FirstRepelled`, tous les `ADO_Unlock_*` |
| **État** (`Cooldown`) | Rejouable, mais avec un temps mort long (≥ 10 min) et un seul message en vol à la fois. Porte l'ambiance : le joueur est informé. | `ADO_Wave_Incoming`, `ADO_Ammo_Depleted`, `ADO_Power_Lost`, `ADO_Threat_Falling` |

Règle : **un jalon a toujours priorité sur un état**, et un jalon n'est jamais mis en file d'attente
derrière un état. Concrètement, la première vague repoussée doit s'entendre même si une alerte
munitions vient de partir.

> 💡 Cette distinction est aussi ce qui décide de l'effort de production : un jalon mérite une voix
> TTS soignée, un état peut se contenter d'un sous-titre au début et recevoir sa voix plus tard.

## La frise

```mermaid
flowchart LR
    subgraph P0["Amorçage — tiers 0 à 2"]
        direction TB
        U0["<b>Le mod</b> — <i>palier mécanique</i><br/>· Threat en fond, invisible<br/>· Faune neutre<br/>· Vacuum, sarbacane, lame<br/>· Tourelle à manivelle<br/>· Branche MAM ouverte"]
        V0["<b>ADO</b><br/>Intro_Welcome<br/>Threat_FirstReading<br/>Fauna_FirstContact<br/>Loot_FirstHarvest<br/>MAM_BranchOpened<br/>Unlock_CrankTurret"]
        U0 --- V0
    end

    subgraph P1["Phase 1 — Smart Plating → tiers 3-4"]
        direction TB
        J1["<i>Jalon jeu</i><br/>Coal Power, acier,<br/>murs et fondations"]
        U1["<b>Le mod</b> — <i>palier poudre</i><br/>· Intégrité des bâtiments<br/>· Harcèlement de scouts<br/>· <b>Tourelle automatique</b><br/>· Munition + douille<br/>· Outil de réparation<br/>· Murs et portes"]
        V1["<b>ADO</b><br/>Threat_Rising<br/>Siege_FirstHarassment<br/>Integrity_FirstDamage<br/>Unlock_AutoTurret<br/>Wave_FirstRepelled"]
        J1 --- U1 --- V1
    end

    subgraph P2["Phase 2 — Framework, Wiring → tiers 5-6"]
        direction TB
        J2["<i>Jalon jeu</i><br/>Oil Processing,<br/>Petroleum Power"]
        U2["<b>Le mod</b> — <i>palier intelligent</i><br/>· Nids visibles et actifs<br/>· <b>Mode défense des nids</b><br/>· Module de ciblage, radar<br/>· Poste de maintenance<br/>· Châssis d'armure + modules"]
        V2["<b>ADO</b><br/>Nest_Detected<br/>Nest_DefenseMode<br/>Nerve_FirstHarvest<br/>Unlock_Targeting<br/>Armor_FirstModule"]
        J2 --- U2 --- V2
    end

    subgraph P3["Phase 3 — Engine, Control Unit → tiers 7-8"]
        direction TB
        J3["<i>Jalon jeu</i><br/>Aluminium, <b>Nuclear Power</b>,<br/>déchets nucléaires"]
        U3["<b>Le mod</b><br/>· 3 rôles : Scout, Tank, Flying<br/>· <b>Tourelles spécialisées</b><br/>&nbsp;&nbsp;<i>(débloquées par les boss)</i><br/>· Roombas spécialisés<br/>· Logistique de munitions"]
        V3["<b>ADO</b><br/>Threat_High<br/>Role_Tank / Role_Flying<br/>Core_FirstHarvest<br/>Unlock_Specialization<br/>Nest_Destroyed"]
        J3 --- U3 --- V3
    end

    subgraph P4["Phase 4 — Nuclear Pasta → tier 9"]
        direction TB
        J4["<i>Jalon jeu</i><br/>Quantum Encoding,<br/>Converter"]
        U4["<b>Le mod</b><br/>· Ruches, structures alien<br/>· Raids coordonnés<br/>· Bouclier énergétique<br/>· Armure entièrement fusionnée"]
        V4["<b>ADO</b><br/>Threat_Critical<br/>Raid_Incoming<br/>Structure_Alien<br/>Armor_FullyMerged<br/>Hive_Cleared"]
        J4 --- U4 --- V4
    end

    subgraph P5["Phase 5 — livraison finale"]
        direction TB
        J5["<i>Jalon jeu</i><br/>Warp Drive,<br/>fin de Project Assembly"]
        U5["<b>Le mod</b><br/>· Forteresses et boss<br/>· Assaut final de la planète"]
        V5["<b>ADO</b><br/>Boss_Detected<br/>Planet_LastStand<br/>Departure"]
        J5 --- U5 --- V5
    end

    P0 ==> P1 ==> P2 ==> P3 ==> P4 ==> P5
    P4 -.->|"nids détruits, usine à l'arrêt"| P2
```

> 💡 La flèche pointillée est ce qui distingue le mod d'un tower defense : le Threat **redescend**.
> Détruire des nids et couper la production ramène la pression à son niveau antérieur, même en fin de
> partie. ADO a donc besoin de répliques de désescalade (voir Transverse).

## Amorçage — tiers 0 à 2

**Jalon du jeu** : HUB, mineurs Mk.1, fonderies, assembleurs, convoyeurs Mk.1-2. Le Space Elevator
lui-même se débloque au tier 2. Aucune consommation électrique continue significative.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Threat global + grille locale | ✅ codé (`Threat/`) | `/threat` — tourne mais rien ne l'affiche |
| Faune neutre observable | ✅ codé (`Fauna/`, `Creatures/`) | `/fauna`, `/spawn` |
| Lecture de la menace (HUD) | 🚧 partiel (`Debug/HP_DebugHud`) | HUD de dev, pas encore un objet in-game |
| Vacuum cleaner (loot des cadavres en zone) | ❌ à faire | [arsenal](plan_arsenal_et_defenses.md) — palier mécanique |
| Sarbacane + dards (silencieuse) | ❌ à faire | arme d'exploration, n'ajoute rien à la menace locale |
| Lame en os | ❌ à faire | mêlée sans énergie |
| **Tourelle à manivelle** | ❌ à faire | posable/déplaçable, le joueur monte dessus et vise, tire ses propres Spiked Rebar |
| Armour Frame Mk.0 | ❌ à faire | le châssis nu, base de toute l'armure modulaire |
| Branche MAM « Xeno-Armament » | ❌ à faire | ouverte par la 1re analyse de *Remains* |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Intro_Welcome` | 1re connexion avec le mod actif | Pioneer, I am ADO. Where ada tracks your output, I track what the planet thinks of it. So far, it has no opinion. | Pioneer, I am ADO. Where ADA tracks your output, I track what the planet thinks of it. So far, it has no opinion. |
| `ADO_Threat_FirstReading` | Threat passe au-dessus de 0 | Your industrial signature is now measurable from orbit. Congratulations are, at this stage, premature. | Your industrial signature is now measurable from orbit. Congratulations are, at this stage, premature. |
| `ADO_Fauna_FirstContact` | 1re créature entre dans le rayon de la base | Local fauna detected near your facility. It is watching. fixit policy is to consider this normal. | Local fauna detected near your facility. It is watching. FICSIT policy is to consider this normal. |
| `ADO_Fauna_FirstKill` | 1re créature tuée par le joueur | First specimen removed. I have logged it as an accident. Both of us know otherwise. | First specimen removed. I have logged it as an accident. Both of us know otherwise. |
| `ADO_Loot_FirstHarvest` | 1er *Remains* ramassé — **le message clé de l'amorçage** | Organic remains collected. ada will tell you these make medicine. She is not wrong. She is not being imaginative either. | Organic remains collected. ADA will tell you these make medicine. She is not wrong. She is not being imaginative either. |
| `ADO_MAM_BranchOpened` | 1re analyse de *Remains* au MAM (racine « Xeno-Armament ») | Analysis complete. Everything they are made of, you can build with. I have opened a research path that fixit did not authorize. | Analysis complete. Everything they are made of, you can build with. I have opened a research path that FICSIT did not authorize. |
| `ADO_Unlock_Vacuum` | Vacuum cleaner fabriqué | Field salvage unit ready. Walk over what is left of them. I would rather you spent your evenings building than kneeling. | Field salvage unit ready. Walk over what is left of them. I would rather you spent your evenings building than kneeling. |
| `ADO_Unlock_Blowgun` | Sarbacane fabriquée | Ranged tooling assembled. It is quiet. The planet measures noise, and I would like it to keep underestimating you. | Ranged tooling assembled. It is quiet. The planet measures noise, and I would like it to keep underestimating you. |
| `ADO_Unlock_Blade` | Lame en os fabriquée | You have made a blade out of them, to use on them. fixit files this under resourcefulness. | You have made a blade out of them, to use on them. FICSIT files this under resourcefulness. |
| `ADO_Unlock_CrankTurret` | Tourelle à manivelle construite | Emplacement deployed. It does not aim, it does not reload, and it does not work while you are elsewhere. You are the automation. | Emplacement deployed. It does not aim, it does not reload, and it does not work while you are elsewhere. You are the automation. |
| `ADO_Crank_FirstDefense` | 1re créature tuée depuis la manivelle | Confirmed, from the crank. Note that you produced nothing during those two minutes. Remember the feeling. | Confirmed, from the crank. Note that you produced nothing during those two minutes. Remember the feeling. |

## Phase 1 — Smart Plating (tiers 3-4)

**Jalon du jeu** : `Coal Power` ouvre la première production électrique continue, avec extraction
d'eau et de charbon à grande échelle. C'est le premier moment où l'usine **tourne sans le joueur** —
donc le premier moment où elle devient une présence permanente pour la faune. Le tier 4 apporte
l'acier, les murs et les fondations : le joueur a de quoi bâtir un périmètre au moment exact où il en
a besoin.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Intégrité des bâtiments (dégâts subis) | ✅ codé (`Siege/`, `Integrity/`) | `/siege`, `/dmg` |
| Harcèlement de scouts (petites vagues) | 🚧 (`Waves/HP_WaveCommand`) | commande seulement, pas de déclenchement auto |
| Tourelle mitrailleuse | ✅ codé (`Turrets/`) | `/turret` — bâtiment de production, recette munition → douille |
| Munition + douille | ✅ codé | `HP_AmmoSourceDescriptor`, `HP_CasingDescriptor` |
| Outil de réparation + kit | ✅ codé (`Integrity/`) | `/repair` |
| Murs / portes | ❌ à faire | canalisent l'approche, n'arrêtent pas les Flying |
| Armes à feu du mod (« Xeno Firearms ») | ❌ à faire | ligne propre au mod, fabriquée avec du loot — complète le Rebar Gun sans le doubler |

> 💡 Le schematic de la tourelle doit dépendre de `Coal Power`, pas d'un seuil de Threat : le joueur
> doit pouvoir alimenter la tourelle au moment où il l'obtient. `UFGGamePhaseReachedDependency` ou
> une dépendance de schematic suffisent, sans code.

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_Rising` | 1re centrale à charbon en service | Continuous power generation detected. Your facility now runs while you sleep. So does the attention it attracts. | Continuous power generation detected. Your facility now runs while you sleep. So does the attention it attracts. |
| `ADO_Siege_FirstHarassment` | 1re attaque sur un bâtiment | Hostile signatures converging on your fixit facility. This is no longer a fauna study. | Hostile signatures converging on your FICSIT facility. This is no longer a fauna study. |
| `ADO_Integrity_FirstDamage` | 1er bâtiment endommagé | Structural integrity compromised. fixit reminds you that buildings are an asset, not a shield. | Structural integrity compromised. FICSIT reminds you that buildings are an asset, not a shield. |
| `ADO_Unlock_AutoTurret` | Schematic tourelle automatique débloqué | Defense schematics released. Note that a turret is a factory machine. It consumes, it produces, and it stops when you forget it. | Defense schematics released. Note that a turret is a factory machine. It consumes, it produces, and it stops when you forget it. |
| `ADO_Unlock_RepairTool` | Schematic outil de réparation débloqué | Repair tooling authorized. Damage is now your problem to solve, rather than mine to report. | Repair tooling authorized. Damage is now your problem to solve, rather than mine to report. |
| `ADO_Wave_FirstIncoming` | 1re vague détectée en approche | A group has left the tree line and is not slowing down. You have roughly forty seconds to have an opinion about it. | A group has left the tree line and is not slowing down. You have roughly forty seconds to have an opinion about it. |
| `ADO_Turret_FirstKill` | 1re créature tuée par une tourelle | Automated defense confirmed a kill. You were not required. That is the entire point of automation. | Automated defense confirmed a kill. You were not required. That is the entire point of automation. |
| `ADO_Wave_FirstRepelled` | 1re vague repoussée sans perdre de bâtiment — **jalon majeur** | Assault repelled. Nothing you built is missing. Note the corpses outside your perimeter: that is inventory, not debris. | Assault repelled. Nothing you built is missing. Note the corpses outside your perimeter: that is inventory, not debris. |
| `ADO_Building_FirstLost` | 1er bâtiment **détruit** (et non simplement endommagé) | A structure has been removed from your facility by something that did not consult the build menu. | A structure has been removed from your facility by something that did not consult the build menu. |
| `ADO_AutoTurret_FirstBuilt` | 1re tourelle automatique posée et alimentée | It fires without you. Go back to your factory. That was the entire purpose of the crank: to make you want this. | It fires without you. Go back to your factory. That was the entire purpose of the crank: to make you want this. |
| `ADO_Unlock_Armor` | Armour Frame équipé | Personal frame fitted. It will not stop everything. It will stop the first thing, which historically is what matters. | Personal frame fitted. It will not stop everything. It will stop the first thing, which historically is what matters. |
| `ADO_Phase_1_Delivered` | Phase 1 livrée au Space Elevator | Phase one complete. You have told the planet you intend to stay. It has understood. | Phase one complete. You have told the planet you intend to stay. It has understood. |

## Phase 2 — Versatile Framework, Automated Wiring (tiers 5-6)

**Jalon du jeu** : `Oil Processing` et `Petroleum Power`. Le pétrole est la première ressource que le
jeu lui-même traite comme sale — masque à gaz, combinaison anti-radiations, nuages de gaz. C'est
l'ancre naturelle du basculement : les nids cessent d'être décoratifs.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Nids (accumulation, décision d'attaque, destruction) | ✅ codé (`Nests/`) | `/nest` |
| Évolution des nids (petit → moyen → grand → ruche) | 🚧 à faire | roadmap README |
| Ciblage prioritaire des générateurs | 🚧 à faire | `HP_FaunaDirector` |
| Poste de maintenance | ✅ codé (`Integrity/`) | réparation automatique de zone |
| Recyclage des douilles | 🚧 recette à équilibrer | boucle économique du README |
| Fusil de précision + lunette | 🚧 (`Weapons/`) | arme d'expédition : tuer un nid avant qu'il envoie |
| Munitions perforantes / explosives | ❌ à faire | une douille par type ; réponse de secours au Tank |
| **Module de ciblage** (Nerve Cluster de mini-boss) | ❌ à faire | le composant qui fait passer une machine de « tire » à « choisit » |
| Radar / détecteur | ❌ à faire | déclencheur de `ADO_Wave_Incoming` ; relève la position des nids |
| Powered Frame + 1ers modules d'armure | ❌ à faire | fusion des équipements vanilla (hazmat, jetpack…) — voir [arsenal](plan_arsenal_et_defenses.md) |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Oil_FirstExtraction` | 1re extraction de pétrole | Crude extraction online. The local biosphere has an opinion about this one, and it is not a quiet one. | Crude extraction online. The local biosphere has an opinion about this one, and it is not a quiet one. |
| `ADO_Nest_Detected` | 1er nid détecté dans le rayon de la base | Biological structure identified within your operating radius. It is accumulating. So are you. | Biological structure identified within your operating radius. It is accumulating. So are you. |
| `ADO_Nest_Growing` | Un nid change de palier | The nest has expanded. Its influence radius now overlaps your production line. Address it, or plan around it. | The nest has expanded. Its influence radius now overlaps your production line. Address it, or plan around it. |
| `ADO_Siege_GeneratorTargeted` | Une attaque vise un générateur | They are targeting your power generation. The behavior is deliberate. I find that more concerning than the damage. | They are targeting your power generation. The behavior is deliberate. I find that more concerning than the damage. |
| `ADO_Power_Lost` | Coupure de courant pendant une attaque | Power grid down. Turrets are inert. fixit wishes you a productive reflection on redundancy. | Power grid down. Turrets are inert. FICSIT wishes you a productive reflection on redundancy. |
| `ADO_Unlock_MaintenanceStation` | Schematic poste de maintenance débloqué | Maintenance station available. It repairs what you have stopped noticing. | Maintenance station available. It repairs what you have stopped noticing. |
| `ADO_Unlock_Rifle` | Fusil de précision fabriqué | Long range weapon assembled. You can now end a problem before it becomes a wave. I encourage the habit. | Long range weapon assembled. You can now end a problem before it becomes a wave. I encourage the habit. |
| `ADO_Nerve_FirstHarvest` | 1er Amas nerveux récupéré sur un mini-boss | Sensory tissue recovered. It is how they choose. It is now how your turrets will choose. | Sensory tissue recovered. It is how they choose. It is now how your turrets will choose. |
| `ADO_Unlock_Targeting` | Module de ciblage débloqué au MAM | Targeting systems online. Until now your defenses shot at whatever moved. Selection is the entire difference between noise and defense. | Targeting systems online. Until now your defenses shot at whatever moved. Selection is the entire difference between noise and defense. |
| `ADO_Unlock_Radar` | 1er radar en service | Early warning active. You will now know they are coming. Whether that improves your evening is your affair. | Early warning active. You will now know they are coming. Whether that improves your evening is your affair. |
| `ADO_Wall_Bypassed` | 1er Flying franchit le périmètre | Something went over your wall. The wall performed exactly as designed, which is the problem. | Something went over your wall. The wall performed exactly as designed, which is the problem. |
| `ADO_Nest_DefenseMode` | 1re fois qu'un nid attaqué bascule en mode défense | You hit it, and it stopped producing for the future. It is producing for right now. Finish this, or leave. | You hit it, and it stopped producing for the future. It is producing for right now. Finish this, or leave. |
| `ADO_Nest_Abandoned` | Le joueur décroche et le nid retombe au calme | You disengaged. The nest has returned to its previous state, including everything you had already destroyed. | You disengaged. The nest has returned to its previous state, including everything you had already destroyed. |

## Phase 3 — Modular Engine, Adaptive Control Unit (tiers 7-8)

**Jalon du jeu** : le tier 8 apporte `Nuclear Power` et ses **déchets nucléaires**, la seule ressource
du jeu vanilla que le joueur ne peut pas simplement stocker et oublier. C'est le pic de menace
évident, et ça n'a rien à inventer : le jeu a déjà écrit la tension.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Rôles ennemis — **3 en 1.0** : Scout, Tank, Flying | 🚧 partiel (`HP_CreatureComponent`) | les 7 autres rôles du README passent post-1.0 |
| Tourelles spécialisées (Suppression / Anti-Armour / Anti-Air) | ❌ à faire | **une par rôle, chacune débloquée par son boss** |
| Munitions spécialisées (AP, Explosive) | ❌ à faire | réponses de secours, une douille par type |
| Stock + convoyeur de munitions | ❌ à faire | logistique de défense |
| Roombas spécialisés (flore / douilles / réparation) | ❌ à faire | rattachés au poste de maintenance ; exigent ordinateurs + batteries |
| Factions par biome | ❌ à faire | post-1.0 |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_High` | 1er réacteur nucléaire en service | Fission online. The planet is no longer reacting to you. It is adapting to you. | Fission online. The planet is no longer reacting to you. It is adapting to you. |
| `ADO_Nuclear_Waste` | 1er fût de déchets nucléaires produit | Waste containment logged. Whatever grows near it will not be in my catalogue. | Waste containment logged. Whatever grows near it will not be in my catalogue. |
| `ADO_Role_Flying` | 1er ennemi volant | Airborne hostiles inbound. Your walls are, from their perspective, decorative. | Airborne hostiles inbound. Your walls are, from their perspective, decorative. |
| `ADO_Role_Acid` | 1er ennemi corrosif — **post-1.0** | Corrosive organisms detected. They do not attack you. They attack what you built. | Corrosive organisms detected. They do not attack you. They attack what you built. |
| `ADO_Role_EMP` | 1er ennemi EMP — **post-1.0** | Electromagnetic discharge from hostile biomass. Turret systems offline in the affected sector. | Electromagnetic discharge from hostile biomass. Turret systems offline in the affected sector. |
| `ADO_Ammo_Depleted` | Une tourelle tombe à court de munitions | A turret has run dry. It is now a very expensive statue. | A turret has run dry. It is now a very expensive statue. |
| `ADO_Nest_Destroyed` | Le joueur détruit un nid | Nest neutralized. Regional pressure reduced. This is the only method that has ever worked. | Nest neutralized. Regional pressure reduced. This is the only method that has ever worked. |
| `ADO_Unlock_TurretT2` | Schematic tourelle T2 débloqué | Heavier ordnance approved. Note the ammunition is not interchangeable. Plan your belts accordingly. | Heavier ordnance approved. Note the ammunition is not interchangeable. Plan your belts accordingly. |
| `ADO_Unlock_PoweredFrame` | Châssis d'armure motorisé équipé | Powered frame online. You are now harder to kill than most of your buildings. Consider what that says about your priorities. | Powered frame online. You are now harder to kill than most of your buildings. Consider what that says about your priorities. |
| `ADO_Armor_FirstModule` | 1er équipement fusionné dans le châssis (hazmat, jetpack…) | Module integrated. fixit issues one suit per pioneer and expects you to choose. You have declined to choose. | Module integrated. FICSIT issues one suit per pioneer and expects you to choose. You have declined to choose. |
| `ADO_Core_FirstHarvest` | 1er Noyau alien récupéré sur un boss | Alien core recovered. Only the large ones carry these. Everything above this point in your research runs on them, which means it runs on you going out there. | Alien core recovered. Only the large ones carry these. Everything above this point in your research runs on them, which means it runs on you going out there. |
| `ADO_Unlock_Specialization` | 1re tourelle spécialisée débloquée (anti-air / anti-blindé / suppression) | Specialized ordnance approved. One turret type is no longer an answer. Match the weapon to the thing that is walking at you. | Specialized ordnance approved. One turret type is no longer an answer. Match the weapon to the thing that is walking at you. |
| `ADO_Role_Tank` | 1er Tank détecté | Heavy specimen inbound. Your rate of fire is irrelevant against it. You need weight per shot, and you do not have it yet. | Heavy specimen inbound. Your rate of fire is irrelevant against it. You need weight per shot, and you do not have it yet. |

## Phase 4 — Nuclear Pasta et compagnie (tier 9)

**Jalon du jeu** : `Quantum Encoding`, le Converter, la Particle Accelerator poussée à fond. L'usine
devient une anomalie physique à l'échelle de la planète. Côté mod, la défense passive a atteint sa
limite : il faut sortir et détruire la source.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Ruches (multi-entrées, mini-boss) | ❌ à faire | — |
| Structures alien (labo, portail, tour) | ❌ à faire | mécanique propre à chacune |
| Raids coordonnés multi-nids | ❌ à faire | `HP_NestDirector` |
| Armure entièrement fusionnée (tous modules) | ❌ à faire | récompense de fin : les équipements vanilla cumulés en un seul châssis |
| Bouclier énergétique | ❌ à faire | — |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_Critical` | Phase 4 entamée / Threat au palier maximal | Threat level critical. I have stopped forecasting. I am now simply reporting. | Threat level critical. I have stopped forecasting. I am now simply reporting. |
| `ADO_Raid_Incoming` | Raid coordonné multi-nids | Multiple nests are moving in coordination. That requires communication. Consider what else they can do. | Multiple nests are moving in coordination. That requires communication. Consider what else they can do. |
| `ADO_Structure_Alien_Detected` | 1re structure alien scannée | This structure was not grown. It was designed. By something. | This structure was not grown. It was designed. By something. |
| `ADO_Base_Overrun` | Perte de plus de X % des bâtiments d'un secteur | Perimeter has failed. Recommend withdrawal. fixit will record this as a voluntary relocation. | Perimeter has failed. Recommend withdrawal. FICSIT will record this as a voluntary relocation. |
| `ADO_Hive_Cleared` | Ruche détruite | Hive cleared. The region is quiet. Enjoy it. Your factory is still running. | Hive cleared. The region is quiet. Enjoy it. Your factory is still running. |
| `ADO_Unlock_Shield` | 1er bouclier énergétique alimenté | Shield dome active. It draws more power than your first three factories combined. | Shield dome active. It draws more power than your first three factories combined. |
| `ADO_Armor_FullyMerged` | Tous les modules d'armure fusionnés dans le châssis | Frame complete. Radiation, flight, impact — one suit. You are no longer, strictly speaking, the most fragile thing in this facility. | Frame complete. Radiation, flight, impact — one suit. You are no longer, strictly speaking, the most fragile thing in this facility. |

## Phase 5 — livraison finale

**Jalon du jeu** : Ballistic Warp Drive, dernière livraison, fin de Project Assembly. Côté mod, c'est
le seul moment où la planète peut perdre — d'où un assaut final et un adieu.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Forteresses multi-salles + boss final | ❌ à faire | `Entrée → Salle → Générateur → Boss` |
| Assaut final déclenché par la dernière livraison | ❌ à faire | hook sur `FOnGamePhaseChanged` |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Boss_Detected` | Le joueur entre dans la salle du boss | Mass reading exceeds every catalogued specimen. fixit has no procedure for this. Improvise. | Mass reading exceeds every catalogued specimen. FICSIT has no procedure for this. Improvise. |
| `ADO_Planet_LastStand` | Phase 5 livrée — assaut final | Every nest on this continent is moving at once. They have understood that you are leaving. | Every nest on this continent is moving at once. They have understood that you are leaving. |
| `ADO_Departure` | Assaut final repoussé | Project assembly complete. The planet will recover. You will not be here to see it. | Project Assembly complete. The planet will recover. You will not be here to see it. |

## Transverse — répliques hors phase

Déclenchables à n'importe quel moment. Toutes de nature **État** (cooldown ≥ 10 min, une seule en vol
à la fois). Elles portent la **désescalade** et la boucle économique, les deux idées que la frise
seule ne transmet pas.

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Wave_Incoming` | Vague détectée en approche (radar ou proximité) | Hostiles inbound on your perimeter. Estimated contact, under a minute. | Hostiles inbound on your perimeter. Estimated contact, under a minute. |
| `ADO_Wave_Repelled` | Vague repoussée (rejouable) | Assault contained. Collect what is left of them before the scavengers do. | Assault contained. Collect what is left of them before the scavengers do. |
| `ADO_Wave_Costly` | Vague repoussée mais bilan matériel négatif | Perimeter held. Repairs will cost more than the assault yielded. That is not a victory, that is a subscription. | Perimeter held. Repairs will cost more than the assault yielded. That is not a victory, that is a subscription. |
| `ADO_Armor_Saved` | L'armure absorbe un coup qui aurait été fatal | Your plating absorbed that. Without it, this message would have been a death report. | Your plating absorbed that. Without it, this message would have been a death report. |
| `ADO_Player_Death` | Le joueur meurt pendant une attaque | You have been reclassified as biomass. Temporarily. fixit has your inventory, and your dignity, on file. | You have been reclassified as biomass. Temporarily. FICSIT has your inventory, and your dignity, on file. |
| `ADO_Loot_Uncollected` | Beaucoup de loot laissé au sol après une vague | There is research lying outside your perimeter, and it will not wait for you indefinitely. | There is research lying outside your perimeter, and it will not wait for you indefinitely. |
| `ADO_Threat_Falling` | Threat redescend d'un palier | Threat level falling. The planet is losing interest in you. Do not take it personally. | Threat level falling. The planet is losing interest in you. Do not take it personally. |
| `ADO_Casing_Recycling` | 1re douille recyclée | Spent casings recovered. Eighty percent of a round is the shell you already paid for. | Spent casings recovered. Eighty percent of a round is the shell you already paid for. |
| `ADO_Casing_Overflow` | Le tapis de douilles est saturé | Casing output is backed up. Your turrets will jam long before your enemies tire. | Casing output is backed up. Your turrets will jam long before your enemies tire. |
| `ADO_Idle_Peace` | Usine à l'arrêt prolongé, Threat au minimum | No hostile activity. No production either. I assume this is a strategy. | No hostile activity. No production either. I assume this is a strategy. |

## Points ouverts

> ❓ **À confirmer** : la correspondance phase → tiers ouverts (phase 1 → tiers 3-4, etc.) et les noms
> des `Desc_SpaceElevatorPart_N`. Les `FText` sont dans des `.locres` absents du starter project.
> Hypothèse retenue : la correspondance connue du jeu 1.0, cohérente avec la structure des coûts lue
> dans les assets. À vérifier en jeu, ou via `AdaMessageExtractor` de `SMLEditor`.

> ❓ **À confirmer** : ADO parle-t-il **en plus** d'ADA ou à sa place ? Hypothèse retenue : en plus,
> ADO n'ayant aucune réplique sur la progression FICSIT vanilla. À revérifier si les popups se
> chevauchent en jeu — le champ `Can Be Queued` de la recette existe pour ça.

> ❓ **À confirmer** : un déclencheur = un `UFGMessage`, ou un pool de variantes pour éviter la
> répétition sur les alertes fréquentes (`ADO_Ammo_Depleted`, `ADO_Power_Lost`) ? Hypothèse retenue :
> un seul message par déclencheur pour la v1, cooldown côté C++.

> ❓ **À confirmer** : `ADO_Wave_Costly` suppose de savoir calculer le **bilan matériel d'une vague**
> (loot récupéré − munitions consommées − réparations). Rien ne l'agrège aujourd'hui. Hypothèse
> retenue : un compteur ouvert à la détection de la vague et fermé 60 s après le dernier mort, porté
> par `AHP_SiegeSubsystem`. Si c'est trop coûteux, la réplique se replie sur un critère plus simple
> (« au moins un bâtiment détruit »).

> ❓ **À confirmer** : `ADO_Loot_FirstHarvest` et `ADO_Unlock_*` supposent un endroit unique où le
> code déclare « ce jalon est atteint ». Hypothèse retenue : un `UHP_NarrativeSubsystem` sauvegardé
> qui porte un `TSet<FName>` de jalons franchis, interrogé et alimenté par tous les autres systèmes —
> plutôt qu'un booléen dispersé dans chaque classe. À créer à côté de `Narrative/HP_VoiceSubsystem`.

## Prochaines actions

1. Trancher les points ouverts ci-dessus.
2. Recopier les colonnes id / texte parlé / sous-titre dans [`docs/voix_ado.tsv`](voix_ado.tsv) —
   c'est l'étape 1 de [recettes/voix-et-messages-ado.md](recettes/voix-et-messages-ado.md).
3. Générer `ADO_Siege_FirstHarassment` pour trancher entre `Wavenet-D` et `Wavenet-B`
   (étape 4 de la recette).
4. Créer le `UHP_NarrativeSubsystem` (registre des jalons franchis, sauvegardé) — sans lui, aucun
   `Once` n'est fiable au rechargement.
5. Câbler d'abord les répliques dont le déclencheur **existe déjà** : celles adossées à
   `FOnGamePhaseChanged` (`ADO_Phase_1_Delivered`, `ADO_Planet_LastStand`) et celles adossées à du
   code du mod déjà écrit (`ADO_Integrity_FirstDamage`, `ADO_Nest_Detected`, `ADO_Nest_Destroyed`,
   `ADO_Ammo_Depleted`, `ADO_Turret_FirstKill`, `ADO_Wave_FirstRepelled`).
6. Les répliques de l'amorçage (`ADO_Loot_FirstHarvest`, `ADO_Unlock_Blowgun`, `ADO_Unlock_Blade`)
   attendent l'arsenal de tier 0 — voir [plan_arsenal_et_defenses.md](plan_arsenal_et_defenses.md),
   prochaines actions.

## Références

- [README.md](../README.md) — vision gameplay, rôles d'ennemis, économie de guerre
- [recettes/voix-et-messages-ado.md](recettes/voix-et-messages-ado.md) — pipeline TTS → Wwise → `UFGMessage`, de bout en bout
- [FGGamePhaseManager.h](../../../Source/FactoryGame/Public/FGGamePhaseManager.h) — `GetGamePhase()`, `GetGamePhaseForTechTier()`, `FOnGamePhaseChanged`
- [FGGamePhase.h](../../../Source/FactoryGame/Public/FGGamePhase.h) — `mLastTierOfPhase`, `mCosts`, `mPhaseTag`
- [FGGamePhaseReachedDependency.h](../../../Source/FactoryGame/Public/AvailabilityDependencies/FGGamePhaseReachedDependency.h) — conditionner un déblocage sans code
- `Content/FactoryGame/GamePhases/` — les huit data assets de phase
- `Content/FactoryGame/Schematics/Progression/` — les milestones, nommés `Schematic_<tier>-<n>`
- [plan_vagues_hors_champ.md](plan_vagues_hors_champ.md) — déclenchement des vagues
- [nid-buildable-spawner.md](nid-buildable-spawner.md) — brique technique des nids

## Journal

- 2026-08-09 — recalage sur les arbitrages d'arsenal : la chitine et l'équarrissoir disparaissent au
  profit du **loot vanilla + branche MAM**, du **vacuum cleaner**, de la **tourelle à manivelle**
  (première défense, le joueur monte dessus), de l'**armure modulaire** à fusion d'équipements et du
  **mode défense des nids**. Rôles ramenés à 3 (Scout, Tank, Flying) — Acid et EMP marqués post-1.0.
  Répliques concernées réécrites, `ADO_Unlock_Turret` renommé `ADO_Unlock_AutoTurret`.
- 2026-08-09 — ajout de la section « Deux natures d'événement » (Jalon vs État) ; 24 répliques
  nouvelles couvrant le loot (`ADO_Loot_FirstHarvest`, `ADO_Core_FirstHarvest`,
  `ADO_Loot_Automated`), les vagues (`ADO_Wave_FirstIncoming`, `ADO_Wave_FirstRepelled`,
  `ADO_Wave_Repelled`, `ADO_Wave_Costly`, `ADO_Wall_Bypassed`), les déblocages d'armes et d'armures
  (`ADO_Unlock_*`)
  et le joueur (`ADO_Armor_Saved`, `ADO_Player_Death`). Tableaux de déblocage complétés par phase.
  L'arsenal détaillé part dans [plan_arsenal_et_defenses.md](plan_arsenal_et_defenses.md).
- 2026-08-08 — réécriture : la colonne vertébrale devient la progression réelle du jeu (phases de
  Project Assembly relevées dans `Content/FactoryGame/GamePhases/`, tiers de milestones), à la place
  des phases propres au mod de la première version. Répliques ré-accrochées aux jalons industriels
  du jeu (Coal Power, Oil Processing, Nuclear Power, Quantum Encoding).
- 2026-08-08 — création.
