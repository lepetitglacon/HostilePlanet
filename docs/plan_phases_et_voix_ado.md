# Plan — Progression du jeu, déblocages HostilePlanet et voix d'ADO

> **Objectif** : accrocher les systèmes et les répliques d'ADO aux **phases réelles du jeu**
> (Space Elevator / tiers), et non à une numérotation propre au mod.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-08

## Contexte

Satisfactory a déjà une progression, lisible par le joueur et exposée par le code : cinq phases de
Project Assembly, chacune ouvrant des tiers de milestones. Un mod qui invente ses propres « phases »
crée une deuxième horloge que rien n'affiche à l'écran — le joueur ne peut ni la lire ni la prévoir.

Ce document accroche donc HostilePlanet à la progression existante : pour chaque phase du jeu, ce que
le mod débloque, et ce qu'ADO dit. La montée de la menace suit des événements que le joueur
**reconnaît** (première centrale à charbon, premier baril de pétrole, premier réacteur nucléaire),
pas un compteur invisible.

Hors périmètre : le pipeline technique TTS → Wwise → `UFGMessage` (couvert par
[recette_voix_ado.md](recette_voix_ado.md)), et l'équilibrage chiffré du Threat.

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

## La frise

```mermaid
flowchart LR
    subgraph P0["Amorçage — tiers 0 à 2"]
        direction TB
        U0["<b>Le mod</b><br/>· Threat en fond, invisible<br/>· Faune neutre<br/>· Aucune attaque"]
        V0["<b>ADO</b><br/>Intro_Welcome<br/>Threat_FirstReading<br/>Fauna_FirstContact"]
        U0 --- V0
    end

    subgraph P1["Phase 1 — Smart Plating → tiers 3-4"]
        direction TB
        J1["<i>Jalon jeu</i><br/>Coal Power, acier,<br/>murs et fondations"]
        U1["<b>Le mod</b><br/>· Intégrité des bâtiments<br/>· Harcèlement de scouts<br/>· Tourelle mitrailleuse<br/>· Munition + douille<br/>· Outil de réparation"]
        V1["<b>ADO</b><br/>Threat_Rising<br/>Siege_FirstHarassment<br/>Integrity_FirstDamage<br/>Unlock_Turret<br/>Unlock_RepairTool"]
        J1 --- U1 --- V1
    end

    subgraph P2["Phase 2 — Framework, Wiring → tiers 5-6"]
        direction TB
        J2["<i>Jalon jeu</i><br/>Oil Processing,<br/>Petroleum Power"]
        U2["<b>Le mod</b><br/>· Nids visibles et actifs<br/>· Ciblage des générateurs<br/>· Poste de maintenance<br/>· Murs et portes<br/>· Recyclage des douilles"]
        V2["<b>ADO</b><br/>Nest_Detected<br/>Nest_Growing<br/>Siege_GeneratorTargeted<br/>Power_Lost<br/>Unlock_Station"]
        J2 --- U2 --- V2
    end

    subgraph P3["Phase 3 — Engine, Control Unit → tiers 7-8"]
        direction TB
        J3["<i>Jalon jeu</i><br/>Aluminium, <b>Nuclear Power</b>,<br/>déchets nucléaires"]
        U3["<b>Le mod</b><br/>· Rôles ennemis spécialisés<br/>· Tourelles T2<br/>· Munitions spécialisées<br/>· Logistique de munitions"]
        V3["<b>ADO</b><br/>Threat_High<br/>Nuclear_Waste<br/>Role_Flying / Acid / EMP<br/>Ammo_Depleted<br/>Nest_Destroyed"]
        J3 --- U3 --- V3
    end

    subgraph P4["Phase 4 — Nuclear Pasta → tier 9"]
        direction TB
        J4["<i>Jalon jeu</i><br/>Quantum Encoding,<br/>Converter"]
        U4["<b>Le mod</b><br/>· Ruches, structures alien<br/>· Raids coordonnés<br/>· Artillerie, railgun<br/>· Bouclier énergétique"]
        V4["<b>ADO</b><br/>Threat_Critical<br/>Raid_Incoming<br/>Structure_Alien<br/>Base_Overrun<br/>Hive_Cleared"]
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

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Intro_Welcome` | 1re connexion avec le mod actif | Pioneer, I am ADO. Where ada tracks your output, I track what the planet thinks of it. So far, it has no opinion. | Pioneer, I am ADO. Where ADA tracks your output, I track what the planet thinks of it. So far, it has no opinion. |
| `ADO_Threat_FirstReading` | Threat passe au-dessus de 0 | Your industrial signature is now measurable from orbit. Congratulations are, at this stage, premature. | Your industrial signature is now measurable from orbit. Congratulations are, at this stage, premature. |
| `ADO_Fauna_FirstContact` | 1re créature entre dans le rayon de la base | Local fauna detected near your facility. It is watching. fixit policy is to consider this normal. | Local fauna detected near your facility. It is watching. FICSIT policy is to consider this normal. |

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

> 💡 Le schematic de la tourelle doit dépendre de `Coal Power`, pas d'un seuil de Threat : le joueur
> doit pouvoir alimenter la tourelle au moment où il l'obtient. `UFGGamePhaseReachedDependency` ou
> une dépendance de schematic suffisent, sans code.

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_Rising` | 1re centrale à charbon en service | Continuous power generation detected. Your facility now runs while you sleep. So does the attention it attracts. | Continuous power generation detected. Your facility now runs while you sleep. So does the attention it attracts. |
| `ADO_Siege_FirstHarassment` | 1re attaque sur un bâtiment | Hostile signatures converging on your fixit facility. This is no longer a fauna study. | Hostile signatures converging on your FICSIT facility. This is no longer a fauna study. |
| `ADO_Integrity_FirstDamage` | 1er bâtiment endommagé | Structural integrity compromised. fixit reminds you that buildings are an asset, not a shield. | Structural integrity compromised. FICSIT reminds you that buildings are an asset, not a shield. |
| `ADO_Unlock_Turret` | Schematic tourelle débloqué | Defense schematics released. Note that a turret is a factory machine. It consumes, it produces, and it stops when you forget it. | Defense schematics released. Note that a turret is a factory machine. It consumes, it produces, and it stops when you forget it. |
| `ADO_Unlock_RepairTool` | Schematic outil de réparation débloqué | Repair tooling authorized. Damage is now your problem to solve, rather than mine to report. | Repair tooling authorized. Damage is now your problem to solve, rather than mine to report. |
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
| Murs / portes | ❌ à faire | — |
| Recyclage des douilles | 🚧 recette à équilibrer | boucle économique du README |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Oil_FirstExtraction` | 1re extraction de pétrole | Crude extraction online. The local biosphere has an opinion about this one, and it is not a quiet one. | Crude extraction online. The local biosphere has an opinion about this one, and it is not a quiet one. |
| `ADO_Nest_Detected` | 1er nid détecté dans le rayon de la base | Biological structure identified within your operating radius. It is accumulating. So are you. | Biological structure identified within your operating radius. It is accumulating. So are you. |
| `ADO_Nest_Growing` | Un nid change de palier | The nest has expanded. Its influence radius now overlaps your production line. Address it, or plan around it. | The nest has expanded. Its influence radius now overlaps your production line. Address it, or plan around it. |
| `ADO_Siege_GeneratorTargeted` | Une attaque vise un générateur | They are targeting your power generation. The behavior is deliberate. I find that more concerning than the damage. | They are targeting your power generation. The behavior is deliberate. I find that more concerning than the damage. |
| `ADO_Power_Lost` | Coupure de courant pendant une attaque | Power grid down. Turrets are inert. fixit wishes you a productive reflection on redundancy. | Power grid down. Turrets are inert. FICSIT wishes you a productive reflection on redundancy. |
| `ADO_Unlock_MaintenanceStation` | Schematic poste de maintenance débloqué | Maintenance station available. It repairs what you have stopped noticing. | Maintenance station available. It repairs what you have stopped noticing. |

## Phase 3 — Modular Engine, Adaptive Control Unit (tiers 7-8)

**Jalon du jeu** : le tier 8 apporte `Nuclear Power` et ses **déchets nucléaires**, la seule ressource
du jeu vanilla que le joueur ne peut pas simplement stocker et oublier. C'est le pic de menace
évident, et ça n'a rien à inventer : le jeu a déjà écrit la tension.

**Ce que le mod débloque**

| Élément | État du code | Note |
|---|---|---|
| Rôles ennemis (Flying, Acid, EMP, Burrower, Tank…) | 🚧 partiel (`HP_MobComponent`) | 3 rôles visés d'abord : Scout, Tank, Flying |
| Tourelles T2 (canon, lance-flammes, laser) | ❌ à faire | progression du README |
| Munitions spécialisées (Explosive, AP, EMP) | ❌ à faire | une douille par type |
| Stock + convoyeur de munitions | ❌ à faire | logistique de défense |
| Factions par biome | ❌ à faire | — |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_High` | 1er réacteur nucléaire en service | Fission online. The planet is no longer reacting to you. It is adapting to you. | Fission online. The planet is no longer reacting to you. It is adapting to you. |
| `ADO_Nuclear_Waste` | 1er fût de déchets nucléaires produit | Waste containment logged. Whatever grows near it will not be in my catalogue. | Waste containment logged. Whatever grows near it will not be in my catalogue. |
| `ADO_Role_Flying` | 1er ennemi volant | Airborne hostiles inbound. Your walls are, from their perspective, decorative. | Airborne hostiles inbound. Your walls are, from their perspective, decorative. |
| `ADO_Role_Acid` | 1er ennemi corrosif | Corrosive organisms detected. They do not attack you. They attack what you built. | Corrosive organisms detected. They do not attack you. They attack what you built. |
| `ADO_Role_EMP` | 1er ennemi EMP | Electromagnetic discharge from hostile biomass. Turret systems offline in the affected sector. | Electromagnetic discharge from hostile biomass. Turret systems offline in the affected sector. |
| `ADO_Ammo_Depleted` | Une tourelle tombe à court de munitions | A turret has run dry. It is now a very expensive statue. | A turret has run dry. It is now a very expensive statue. |
| `ADO_Nest_Destroyed` | Le joueur détruit un nid | Nest neutralized. Regional pressure reduced. This is the only method that has ever worked. | Nest neutralized. Regional pressure reduced. This is the only method that has ever worked. |
| `ADO_Unlock_TurretT2` | Schematic tourelle T2 débloqué | Heavier ordnance approved. Note the ammunition is not interchangeable. Plan your belts accordingly. | Heavier ordnance approved. Note the ammunition is not interchangeable. Plan your belts accordingly. |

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
| Artillerie / railgun | ❌ à faire | haut de la progression tourelles |
| Bouclier énergétique | ❌ à faire | — |

**Répliques ADO**

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
| `ADO_Threat_Critical` | Phase 4 entamée / Threat au palier maximal | Threat level critical. I have stopped forecasting. I am now simply reporting. | Threat level critical. I have stopped forecasting. I am now simply reporting. |
| `ADO_Raid_Incoming` | Raid coordonné multi-nids | Multiple nests are moving in coordination. That requires communication. Consider what else they can do. | Multiple nests are moving in coordination. That requires communication. Consider what else they can do. |
| `ADO_Structure_Alien_Detected` | 1re structure alien scannée | This structure was not grown. It was designed. By something. | This structure was not grown. It was designed. By something. |
| `ADO_Base_Overrun` | Perte de plus de X % des bâtiments d'un secteur | Perimeter has failed. Recommend withdrawal. fixit will record this as a voluntary relocation. | Perimeter has failed. Recommend withdrawal. FICSIT will record this as a voluntary relocation. |
| `ADO_Hive_Cleared` | Ruche détruite | Hive cleared. The region is quiet. Enjoy it. Your factory is still running. | Hive cleared. The region is quiet. Enjoy it. Your factory is still running. |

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

Déclenchables à n'importe quel moment. Elles portent la **désescalade** et la boucle économique, les
deux idées que la frise seule ne transmet pas.

| ID | Déclencheur | Texte parlé (TTS) | Sous-titre |
|---|---|---|---|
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

## Prochaines actions

1. Trancher les points ouverts ci-dessus.
2. Recopier les colonnes id / texte parlé / sous-titre dans [`docs/voix_ado.tsv`](voix_ado.tsv) —
   c'est l'étape 1 de [recette_voix_ado.md](recette_voix_ado.md).
3. Générer `ADO_Siege_FirstHarassment` pour trancher entre `Wavenet-D` et `Wavenet-B`
   (étape 4 de la recette).
4. Câbler d'abord les répliques dont le déclencheur **existe déjà** : celles adossées à
   `FOnGamePhaseChanged` (`ADO_Phase_1_Delivered`, `ADO_Planet_LastStand`) et celles adossées à du
   code du mod déjà écrit (`ADO_Integrity_FirstDamage`, `ADO_Nest_Detected`, `ADO_Nest_Destroyed`,
   `ADO_Ammo_Depleted`).

## Références

- [README.md](../README.md) — vision gameplay, rôles d'ennemis, économie de guerre
- [recette_voix_ado.md](recette_voix_ado.md) — pipeline TTS → Wwise → `UFGMessage`, de bout en bout
- [FGGamePhaseManager.h](../../../Source/FactoryGame/Public/FGGamePhaseManager.h) — `GetGamePhase()`, `GetGamePhaseForTechTier()`, `FOnGamePhaseChanged`
- [FGGamePhase.h](../../../Source/FactoryGame/Public/FGGamePhase.h) — `mLastTierOfPhase`, `mCosts`, `mPhaseTag`
- [FGGamePhaseReachedDependency.h](../../../Source/FactoryGame/Public/AvailabilityDependencies/FGGamePhaseReachedDependency.h) — conditionner un déblocage sans code
- `Content/FactoryGame/GamePhases/` — les huit data assets de phase
- `Content/FactoryGame/Schematics/Progression/` — les milestones, nommés `Schematic_<tier>-<n>`
- [plan_vagues_hors_champ.md](plan_vagues_hors_champ.md) — déclenchement des vagues
- [nid-buildable-spawner.md](nid-buildable-spawner.md) — brique technique des nids

## Journal

- 2026-08-08 — réécriture : la colonne vertébrale devient la progression réelle du jeu (phases de
  Project Assembly relevées dans `Content/FactoryGame/GamePhases/`, tiers de milestones), à la place
  des phases propres au mod de la première version. Répliques ré-accrochées aux jalons industriels
  du jeu (Coal Power, Oil Processing, Nuclear Power, Quantum Encoding).
- 2026-08-08 — création.
