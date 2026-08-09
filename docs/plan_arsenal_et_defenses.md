# Plan — Arsenal, défenses et économie du loot alien

> **Objectif** : donner l'arborescence complète des **armes de poing, équipements portés, tourelles
> et bâtiments de défense**, phase de jeu par phase de jeu, et la **chaîne économique du loot de
> mob** qui les alimente.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-09

## Contexte

[plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) accroche le mod aux **phases réelles du
jeu** (Project Assembly) et dit *quand* chaque bloc arrive. Ce document dit **ce que le bloc
contient** : la liste des objets, leur recette, leur place dans l'arbre, et d'où viennent les
matériaux.

Le fil conducteur : **tuer des créatures doit produire de la matière première**, et cette matière
première doit être la seule voie vers une partie de l'arsenal. Sans ça, la faune reste une taxe —
on la subit, elle ne rapporte rien, et le joueur n'a aucune raison d'aller la chercher.

Hors périmètre : les recettes chiffrées définitives (équilibrage, v0.7 de la
[ROADMAP](../ROADMAP.md)), la modélisation des meshes ([skill Blender](recette_fusil_blender_ue5.md)),
et le pipeline technique d'un équipement en main
([reference_equipement_en_main.md](reference_equipement_en_main.md)).

## Ce que le jeu fournit déjà — et le trou qu'on comble

Relevé dans `Content/FactoryGame/`, pas de mémoire.

| Ce qui existe en vanilla | Où | Conséquence pour nous |
|---|---|---|
| Xeno-Zapper, Xeno-Basher, Rebar Gun, Nobelisk, Rifle, Chainsaw | `Content/FactoryGame/Equipment/` | **On ne les double pas.** Notre arsenal s'intercale *avant* (tier 0-2, où le joueur n'a que le Zapper) et *au-dessus* (tourelles, armes lourdes). |
| Alien Protein, Alien DNA Capsule, Alien Power Matrix | `Resource/Parts/` | Chaîne de loot **déjà écrite** par le jeu — on s'y branche au lieu d'en inventer une parallèle. |
| Slots d'équipement : `ES_ARMS`, `ES_BACK`, `ES_LEGS`, `ES_HEAD`, `ES_BODY` | [FGEquipment.h:38](../../../Source/FactoryGame/Public/Equipment/FGEquipment.h) | Enum **fermé** (`ES_MAX`) : impossible d'ajouter un slot « armure ». L'armure ira sur `ES_BODY`, en concurrence avec la Hazmat Suit — voir Décisions. |

Le trou qu'on comble, et c'est le grief le plus connu du jeu de base : **le loot de créature n'est
pas automatisable**. Les *Remains* se ramassent à la main sur les cadavres, un par un, ce qui rend
toute la branche Alien Protein anecdotique. HostilePlanet a exactement le bon prétexte pour la
réparer : quand cinquante créatures meurent sur votre périmètre, quelqu'un doit ramasser.

## Décisions

| Choix | Retenu | Alternative écartée |
|---|---|---|
| Colonne vertébrale de l'arbre | les **phases de Project Assembly**, comme le plan ADO | un arbre autonome : deuxième horloge invisible pour le joueur |
| Matière première du mod | **une seule** ressource alien nouvelle (Chitin Plate) + les *Remains* vanilla | quatre ou cinq ressources aliens : chaîne illisible, et le jeu en a déjà |
| Automatisation du loot | **Rendering Plant** : aspire les cadavres dans un rayon, sort *Remains* + Chitin sur tapis | ramassage manuel uniquement (statu quo vanilla) : la boucle économique ne démarre jamais |
| Slot de l'armure | `ES_BODY` — **exclusif avec la Hazmat Suit** | ajouter un slot : l'enum du moteur est fermé, impossible sans patcher `FGEquipment.h` |
| Armes de tier 0 | **sarbacane + lame de chitine**, fabricables à la main | passer directement au Rebar Gun vanilla : rien à faire du loot avant le tier 2 |
| Rentabilité d'une vague | **positive si la défense tient, négative si on encaisse** | vagues toujours rentables : le joueur cherche à se faire attaquer, la menace cesse d'être une menace |
| Nombre de tourelles | **5 lignes**, pas 7 | la liste du README (Mitrailleuse → Canon → Lance-flammes → Laser → Missiles → Artillerie → Railgun) fait 7 machines à équilibrer et à modéliser ; deux ont été fusionnées dans leurs voisines |

## L'économie du loot — la boucle qu'on veut

Le mod a **deux boucles économiques** qui se croisent, et c'est le croisement qui fait le jeu.

```
   BOUCLE MÉTAL (elle fuit)              BOUCLE ALIEN (elle entre)

   Fer/Acier ─▶ Munition ─▶ [TOURELLE] ─▶ cadavres ─▶ [ÉQUARRISSOIR] ─▶ Chitine + Remains
                    ▲            │                                             │
                    │            ▼ douilles (≈80 % récupérées)                 ▼
                    └──── [Recyclage] ◀───┘                          Armure · Lames · Dards
                                                                     Composants de tourelle
```

- **La boucle métal fuit** : recyclage des douilles < 100 %, et les réparations coûtent des pièces
  neuves. Défendre consomme donc du métal net, en permanence.
- **La boucle alien entre** : chaque vague repoussée dépose de la matière première qu'on ne peut
  obtenir *nulle part ailleurs*. Pas de nid à proximité = pas de chitine = pas d'armure.
- **Le bilan d'une vague** = (chitine + remains ramassés) − (munitions nettes + réparations). Il est
  positif quand la défense tient sans encaisser, négatif quand le périmètre cède. C'est le robinet de
  difficulté : on ne règle pas « les mobs font plus de dégâts », on règle le rendement de
  l'équarrissoir et les pertes de douilles.

> 💡 Conséquence de design à assumer : le joueur qui a rasé tous les nids autour de lui **se coupe de
> la chitine**. La désescalade a un prix. C'est ce qui empêche « je détruis tout et je joue à
> Satisfactory normal » d'être la stratégie dominante.

### Les matières premières

| Item | Source | Sert à |
|---|---|---|
| **Chitin Plate** (`Desc_HP_Chitin`) — *nouveau* | tout cadavre, via équarrissoir ou couteau | armure, lames, dards, plaques de blindage de tourelle |
| **Venom Gland** (`Desc_HP_VenomGland`) — *nouveau* | Spitters, Stingers uniquement | dards toxiques, munition incendiaire/corrosive |
| **Nerve Cluster** (`Desc_HP_NerveCluster`) — *nouveau* | rôles élite (Tank, Commander, Healer) | composant de ciblage : tourelles automatiques, radar, lunette |
| **Alien Core** (`Desc_HP_AlienCore`) — *nouveau* | **destruction d'un nid** uniquement | haut de l'arbre : laser, bouclier, railgun, exo-armure |
| Hog / Stinger / Spitter / Hatcher Remains | vanilla — désormais **automatisable** | chaîne Alien Protein vanilla, inchangée |
| Alien Protein, DNA Capsule, Power Matrix | vanilla | inhalateurs, et **Power Matrix = clé du tier 9 du mod** |

> 💡 `Alien Core` est volontairement le **seul** item qui exige de sortir de la base. Tout le reste
> arrive tout seul dès qu'on est attaqué. C'est ce qui traduit en économie la phrase du README :
> « détruire un nid est la seule méthode qui a jamais marché ».

## L'arbre complet

```mermaid
flowchart TD
    subgraph P0["Amorçage — tiers 0-2 · survivre"]
        K0["Skinning Knife<br/><i>ES_ARMS · craft main</i>"]
        B0["Blowgun<br/><i>sarbacane, silencieuse</i>"]
        D0["Iron Dart / Venom Dart"]
        S0["Chitin Blade<br/><i>lame, pas d'énergie</i>"]
        K0 --> B0 --> D0
        K0 --> S0
    end

    subgraph P1["Phase 1 — Coal Power · tenir un périmètre"]
        A1["Chitin Armor Mk.1<br/><i>ES_BODY</i>"]
        T1["Machinegun Turret ✅"]
        M1["Ammo + Casing ✅"]
        R1["Repair Tool ✅"]
        W1["Wall / Gate"]
        E1["Rendering Plant Mk.1<br/><i>équarrissoir</i>"]
        S0 --> A1
        T1 --> M1
        E1 --> A1
    end

    subgraph P2["Phase 2 — Oil · spécialiser"]
        F2["Precision Rifle 🚧 + Scope"]
        T2["Cannon Turret<br/><i>anti-Tank, cadence lente</i>"]
        T2b["Flamer Turret<br/><i>carburant, anti-nuée</i>"]
        M2["Incendiary / AP Ammo"]
        A2["Composite Armor Mk.2"]
        P2b["Maintenance Station ✅"]
        L2["Floodlight · Radar"]
        A1 --> A2
        T1 --> T2 --> T2b
        M1 --> M2
    end

    subgraph P3["Phase 3 — Nuclear · faire la guerre"]
        T3["Laser Turret<br/><i>zéro munition, grosse conso</i>"]
        T3b["Missile Turret<br/><i>anti-Flying</i>"]
        M3["EMP / Explosive Ammo"]
        A3["Powered Armor Mk.3<br/><i>régén, sprint</i>"]
        G3["Nest Charge<br/><i>arme d'expédition</i>"]
        LO3["Ammo Depot + convoyeur"]
        T2b --> T3 --> T3b
        M2 --> M3
        A2 --> A3
    end

    subgraph P4["Phase 4 — Quantum · dominer"]
        T4["Artillery<br/><i>frappe les nids hors champ</i>"]
        T4b["Railgun Turret + Railgun portatif"]
        SH4["Energy Shield"]
        A4["Exo-Frame<br/><i>Alien Power Matrix</i>"]
        T3b --> T4 --> T4b
        A3 --> A4
    end

    subgraph P5["Phase 5 — dernière livraison"]
        BW["Arme de boss<br/><i>loot unique de forteresse</i>"]
    end

    P0 ==> P1 ==> P2 ==> P3 ==> P4 ==> P5

    CH(["Chitin Plate"]) -.-> S0
    CH -.-> A1
    CH -.-> A2
    VG(["Venom Gland"]) -.-> D0
    VG -.-> M2
    NC(["Nerve Cluster"]) -.-> T1
    NC -.-> F2
    AC(["Alien Core"]) -.-> T3
    AC -.-> SH4
    AC -.-> A4
```

Légende d'état : ✅ codé · 🚧 partiel · le reste est à faire.

## Amorçage — tiers 0 à 2 : survivre sans usine

Le joueur n'a que le Xeno-Zapper et aucune électricité continue. Le mod n'attaque pas encore ; il
apprend au joueur que **les créatures sont une ressource**.

| Objet | Type | Recette (indicative) | Rôle | État |
|---|---|---|---|---|
| **Skinning Knife** | `ES_ARMS` | 10 Iron Rod + 5 Wire, craft à la main | Récupère Chitin Plate + Remains sur un cadavre. **La porte d'entrée de tout le doc.** | ❌ |
| **Blowgun** (sarbacane) | `ES_ARMS` | 15 Iron Rod + 10 Chitin Plate | Tir unique, longue portée, **silencieux : n'ajoute rien à la menace locale**. L'arme de l'exploration, pas du combat rangé. | ❌ |
| **Iron Dart** | munition | 1 Iron Rod → 5 dards | Dégâts faibles. | ❌ |
| **Venom Dart** | munition | 1 Iron Rod + 1 Venom Gland → 3 dards | Dégâts sur la durée, ralentit. Tue un Scout sans le réveiller. | ❌ |
| **Chitin Blade** | `ES_ARMS` | 20 Chitin Plate + 10 Iron Plate | Mêlée, dégâts > Xeno-Zapper, **aucune consommation d'énergie**. Se dégrade et se répare avec de la chitine. | ❌ |

> 💡 La sarbacane silencieuse n'est pas un gadget : c'est le seul moyen de récolter de la chitine
> avant d'avoir des défenses, sans réveiller le nid d'à côté. Elle traduit en gameplay le fait que le
> Threat est **local** (grille XY, v0.1 de la ROADMAP).

> ❓ **À confirmer** : le Xeno-Zapper permet-il déjà de récupérer les *Remains* sans notre couteau ?
> Si oui, le Skinning Knife doit apporter autre chose que l'accès (rendement ×3, ou la chitine
> exclusivement). Hypothèse retenue : le couteau est **le seul** à sortir de la Chitin Plate ; les
> *Remains* restent ramassables à mains nues comme en vanilla.

## Phase 1 — Coal Power (tiers 3-4) : tenir un périmètre

Premier moment où l'usine tourne sans le joueur, donc premier moment où elle est attaquée. Tout ce
bloc existe déjà en grande partie côté code.

| Objet | Type | Rôle | État |
|---|---|---|---|
| **Machinegun Turret** | buildable production | Entrée munitions / sortie douilles, conso électrique. Cadence élevée, dégâts faibles. | ✅ `Turrets/` |
| **Ammo + Casing** | items | La paire qui fait tourner la boucle métal. | ✅ |
| **Ammo Source** (établi) | buildable | Fabrique les munitions hors chaîne principale. | ✅ `HP_BuildableAmmoSource` |
| **Repair Tool + Repair Kit** | `ES_ARMS` | Rend son intégrité à un bâtiment. | ✅ `Integrity/` |
| **Chitin Armor Mk.1** | `ES_BODY` | −25 % de dégâts physiques. Se répare avec de la chitine. **Exclusif avec la Hazmat Suit.** | ❌ |
| **Wall / Gate** | buildable | Canalise l'approche. Ne bloque ni Flying ni Burrower — c'est voulu. | ❌ |
| **Rendering Plant Mk.1** | buildable production | Aspire les cadavres dans un rayon (~30 m), sort *Remains* + Chitin Plate sur tapis. Conso électrique. | ❌ |

> 💡 L'équarrissoir est **le bâtiment le plus important du mod**, plus que n'importe quelle tourelle :
> c'est lui qui transforme « je subis des vagues » en « ma défense produit ». Il doit arriver dans la
> même phase que la première tourelle, pas après.

> 💡 Rendement volontairement bas au Mk.1 (~40 % de la chitine d'un cadavre). Le Mk.2 (phase 3) monte
> à ~80 %. C'est un levier d'équilibrage propre, qui ne touche ni aux dégâts ni aux PV.

## Phase 2 — Oil Processing (tiers 5-6) : spécialiser

Le pétrole ouvre les carburants et les plastiques ; les nids deviennent actifs et ciblent les
générateurs. Une seule ligne de tourelle ne suffit plus.

| Objet | Type | Rôle | État |
|---|---|---|---|
| **Precision Rifle + Scope** | `ES_ARMS` | Arme d'expédition : tuer un nid de loin, avant qu'il envoie. | 🚧 `Weapons/` |
| **Cannon Turret** | buildable | Cadence lente, gros dégâts par tir. Anti-Tank. Douille lourde, recyclage distinct. | ❌ |
| **Flamer Turret** | buildable | Consomme du **carburant liquide par tuyau**, pas des munitions solides. Anti-nuée, dégâts sur la durée. | ❌ |
| **Incendiary / AP Ammo** | items | Une douille par type — sous-chaîne logistique propre à chacune. | ❌ |
| **Composite Armor Mk.2** | `ES_BODY` | Chitine + acier + caoutchouc. −45 % physique, −20 % corrosif. | ❌ |
| **Maintenance Station** | buildable | Réparation automatique de zone. | ✅ `Integrity/` |
| **Floodlight** | buildable | Portée de détection des tourelles la nuit. | ❌ |
| **Radar / Detector** | buildable | Annonce une vague **avant** son arrivée (déclencheur de `ADO_Wave_Incoming`). Coûte des Nerve Cluster. | ❌ |

> 💡 Le lance-flammes qui se branche sur un **tuyau** et pas sur un tapis est le meilleur argument du
> mod : il force à amener une chaîne de raffinage jusqu'au périmètre. C'est la promesse « défendre
> coûte de la production » sous sa forme la plus concrète.

## Phase 3 — Nuclear Power (tiers 7-8) : faire la guerre

Les rôles ennemis se spécialisent (Flying, Acid, EMP). Chaque rôle doit avoir **une réponse
identifiable**, sinon le joueur empile la même tourelle.

| Objet | Type | Rôle | Répond à |
|---|---|---|---|
| **Laser Turret** | buildable | **Zéro munition**, très grosse consommation électrique et pic à chaque tir. | Nuées, Scouts rapides |
| **Missile Turret** | buildable | Cadence très lente, projectile guidé. | Flying |
| **EMP Ammo** | item | Étourdit, dégâts nuls. | Tank, Commander |
| **Explosive Ammo** | item | Dégâts de zone. | Nuées, Bomber |
| **Powered Armor Mk.3** | `ES_BODY` | −60 % physique, régénération lente, sprint prolongé. Consomme des batteries. | — |
| **Nest Charge** | `ES_ARMS` | Charge de démolition : détruit un nid en une pose, au prix d'un long compte à rebours à défendre. | expédition |
| **Ammo Depot + convoyeur de munitions** | buildable | Répartit les munitions entre tourelles depuis un stock central. | logistique |
| **Rendering Plant Mk.2** | buildable | Rayon doublé, rendement ~80 %. | économie |

> 💡 La tourelle laser est la seule à ne consommer **aucune** munition. Elle déplace le coût de la
> défense du métal vers l'électricité — donc vers la centrale, qui est justement ce que les nids
> ciblent en priorité. Le piège est volontaire.

## Phase 4 — Quantum Encoding (tier 9) : dominer

La défense passive a atteint sa limite. On passe à l'offensive à distance.

| Objet | Type | Rôle |
|---|---|---|
| **Artillery** | buildable | Frappe un nid **hors du champ de vision**, à partir de coordonnées relevées par le radar. Munition très chère. Le joueur cesse d'attendre les vagues. |
| **Railgun Turret** | buildable | Traverse plusieurs cibles alignées. Coûte des Alien Core. |
| **Railgun portatif** | `ES_ARMS` | Version main du précédent, arme de forteresse. |
| **Energy Shield** | buildable | Dôme qui absorbe des dégâts tant qu'il est alimenté. Ne bloque pas les Burrowers. |
| **Exo-Frame** | `ES_BODY` | Alien Power Matrix. Dash, chute contrôlée, −75 % de dégâts. **Toujours exclusif avec la Hazmat Suit** — porter l'exo-armature en zone irradiée est un choix, pas un acquis. |

## Phase 5 — dernière livraison

| Objet | Type | Rôle |
|---|---|---|
| **Arme de boss** | `ES_ARMS` | Loot unique de forteresse, une par boss. Pas de recette : elle ne se fabrique pas, elle se prend. |

## Correspondance rôle ennemi → réponse

Table de contrôle : si une colonne est vide, un rôle n'a pas de contre et le joueur empilera la
tourelle dominante.

| Rôle (README) | Contre principal | Contre secondaire | Phase où la réponse existe |
|---|---|---|---|
| Scout | Machinegun | Laser | 1 |
| Runner | Machinegun, Floodlight | Explosive | 1-3 |
| Tank | Cannon, AP Ammo | Nest Charge | 2 |
| Flying | **Missile Turret** | Laser | 3 |
| Burrower | *(aucun mur ne l'arrête)* Tourelles internes, Maintenance Station | — | 2 |
| Acid | Portée : Cannon, Precision Rifle | Maintenance Station | 2 |
| EMP | Redondance électrique, Laser sur réseau séparé | — | 3 |
| Bomber | Explosive Ammo, Wall sacrificiel | — | 3 |
| Healer | Precision Rifle (focus), Artillery | — | 2-4 |
| Commander | EMP Ammo, Precision Rifle | — | 3 |

> ❓ **À confirmer** : le Burrower n'a **aucune** réponse dédiée, seulement de la défense en
> profondeur. C'est peut-être suffisant (il force à ne pas tout miser sur le périmètre), ou il faut un
> bâtiment « capteur sismique ». Hypothèse retenue : pas de bâtiment dédié en 1.0.

## Points ouverts

> ❓ **Le slot `ES_BODY` est-il vraiment libre en pratique ?** L'armure y entre en concurrence avec la
> Hazmat Suit, obligatoire en zone irradiée dès le tier 8. Hypothèse retenue : c'est un **trade-off
> assumé** et non un défaut. À rejuger après le premier test en phase 3 — si le joueur ne porte
> jamais l'armure passé le nucléaire, la Mk.3 devra intégrer la protection anti-radiations.

> ❓ **Le Rendering Plant peut-il « aspirer » les cadavres ?** Techniquement il faut savoir si un
> cadavre de `AFGCreature` reste un acteur interrogeable assez longtemps, ou s'il faut hooker la mort
> pour enregistrer une position. Hypothèse retenue : hooker la mort et accumuler un compteur dans le
> bâtiment — plus robuste que du balayage d'acteurs, et sans dépendance à la persistance des
> créatures (désactivée par défaut). À trancher au moment de coder.

> ❓ **Les tourelles laser et railgun consomment-elles vraiment zéro item ?** Une tourelle sans entrée
> n'est plus un `AFGBuildableManufacturer` et perd l'UI native. Hypothèse retenue : elles consomment
> une **cellule** (Laser Cell / Slug) à faible cadence, pour garder la même classe de base et l'UI
> gratuite. Voir [turret-factory-economy](recette_widget_tourelle_constructor.md).

## Prochaines actions

1. Trancher les points ouverts ci-dessus.
2. Ouvrir une sub-issue par **bloc de phase**, pas par objet — l'unité livrable est
   « la phase 1 est jouable », pas « le mur existe ».
3. Coder en premier le trio qui ferme la boucle économique et qui n'existe pas encore :
   **Skinning Knife → Chitin Plate → Chitin Armor Mk.1**. C'est le plus petit chemin complet du
   cadavre à l'équipement, et il ne dépend d'aucun bâtiment.
4. Puis le **Rendering Plant Mk.1**, qui automatise ce même chemin — et donc le valide.
5. Reporter les déclencheurs nouveaux (premier loot, première vague repoussée, déblocages d'armes)
   dans [plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) — fait le 2026-08-09.

## Références

- [README.md](../README.md) — économie de guerre, rôles d'ennemis, boucle des douilles
- [plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) — la frise des phases et les répliques d'ADO
- [ROADMAP.md](../ROADMAP.md) — découpage en versions, principes de travail
- [reference_equipement_en_main.md](reference_equipement_en_main.md) — pipeline d'un `AFGEquipment` custom
- [recette_widget_tourelle_constructor.md](recette_widget_tourelle_constructor.md) — la tourelle comme machine de production
- [Mob_Hierarchy_Guide.md](Mob_Hierarchy_Guide.md) — hiérarchie des créatures, loot vanilla
- [FGEquipment.h](../../../Source/FactoryGame/Public/Equipment/FGEquipment.h) — `EEquipmentSlot`, enum fermé
- `Content/FactoryGame/Equipment/` — les équipements vanilla à ne pas doubler
- `Content/FactoryGame/Resource/Parts/AlienProtein|AlienDNACapsule|AlienPowerMatrix` — la chaîne alien existante

## Journal

- 2026-08-09 — création : arbre complet armes / tourelles / défenses par phase, économie du loot
  (Chitin Plate, Venom Gland, Nerve Cluster, Alien Core), équarrissoir, table rôle → contre.
