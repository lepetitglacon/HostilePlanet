# Plan — Arsenal, défenses et branche MAM du loot alien

> **Objectif** : donner l'arborescence des **armes, armures, tourelles et défenses**, rangée par
> palier technologique, et la **branche MAM** qui la débloque à partir du loot de créature.
> **Statut** : brouillon — arbitrages du 2026-08-09 intégrés
> **Dernière mise à jour** : 2026-08-09

## Contexte

[plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) accroche le mod aux **phases réelles du
jeu** (Project Assembly) et dit *quand* chaque bloc arrive. Ce document dit **ce que le bloc
contient**, et surtout **par quelle recherche on y accède**.

Deux idées portent tout le reste :

1. **Le loot vanilla ne sert à rien aujourd'hui.** Hog Remains, Alien Protein, DNA Capsule : la
   chaîne existe, elle est jolie, et elle ne débouche que sur des soins. HostilePlanet en fait
   **l'entrée d'une branche MAM entière** — armes, armures, tourelles.
2. **Trois paliers technologiques, pas un continuum.** Avant la poudre, tout est *mécanique*
   (tension, lames, manivelle). La poudre ouvre le tir automatique. Le Caterium et les ordinateurs
   ouvrent l'*intelligent* (ciblage, drones, spécialisation).

Hors périmètre : les recettes chiffrées (équilibrage, v0.7 de la [ROADMAP](../ROADMAP.md)), les
meshes, et le pipeline technique d'un équipement en main
([recettes/equipement-tenu-en-main.md](recettes/equipement-tenu-en-main.md)).

## Ce que le jeu fournit déjà

Relevé dans `Content/FactoryGame/`, pas de mémoire.

| Ce qui existe en vanilla | Où | Conséquence |
|---|---|---|
| Xeno-Zapper, Xeno-Basher, Rebar Gun, Nobelisk, Rifle, Chainsaw | `Equipment/` | On **complète** plutôt qu'on ne remplace. Le Rebar Gun et ses munitions sont notre matière de base pour tout le palier mécanique ; la tronçonneuse gère déjà la flore, on ne la double pas. |
| Spiked Rebar | `Resource/Parts/SpikedRebar` | **La munition du palier mécanique.** Elle existe, elle est bon marché, elle est déjà dans les mains du joueur. |
| Alien Protein, DNA Capsule, Alien Power Matrix, *Remains* | `Resource/Parts/` | Chaîne déjà écrite, sous-exploitée. **C'est l'entrée de notre branche MAM.** |
| Slots : `ES_ARMS`, `ES_BACK`, `ES_LEGS`, `ES_HEAD`, `ES_BODY` | [FGEquipment.h:38](../../../Source/FactoryGame/Public/Equipment/FGEquipment.h) | Enum **fermé** : pas de slot « armure » à créer. D'où l'armure modulaire (voir plus bas). |

## Décisions

Toutes arbitrées le 2026-08-09.

| Choix | Retenu | Alternative écartée |
|---|---|---|
| Colonne vertébrale | **trois paliers** : mécanique → poudre → intelligent | un arbre calqué uniquement sur les phases : ne dit pas *pourquoi* une techno arrive |
| Matière première | **le loot vanilla**, plus deux ajouts rares (Amas nerveux, Noyau alien) | quatre ressources aliens neuves (chitine, venin…) : le jeu en a déjà, autant s'en servir |
| Automatisation du loot | **Vacuum cleaner** (main) tôt, **roombas spécialisés** tard (ordinateurs + batteries) | un bâtiment équarrissoir qui aspire les cadavres : trop puissant trop tôt, et écrase l'idée de recherche |
| Progression | **branche MAM dédiée HostilePlanet** | greffer dans la branche vanilla *Alien Organisms* : on dépend de leur arbre, on est illisible |
| Première tourelle | **tourelle à manivelle**, posable/déplaçable, **le joueur monte dessus et vise**, munitions = ses rebars | une tourelle automatique dès le début : supprime la tension, et contredit le palier mécanique |
| Tourelle automatique (déjà codée) | **dès la poudre**, phase 1 | plus tard : le gameplay manuel finirait par lasser |
| Rôles d'ennemis en 1.0 | **3 : Scout, Tank, Flying** | les 10 du README : 10 IA à coder avant que la boucle soit prouvée |
| Tourelles spécialisées | **débloquées par les mini-boss et boss** | disponibles par simple milestone : l'offensive perdrait sa raison d'être |
| Armes de poing | **ligne complète propre au mod**, du tier 0 à la fin | se limiter au tier 0 : l'économie du loot n'aurait plus de débouché en fin de partie |
| Destruction d'un nid | **à l'arme**, et le nid **passe en mode défense** (spawn accéléré non plafonné, timeout si le joueur décroche) | charge de démolition à poser : un objet de plus, et un compte à rebours moins intéressant qu'un combat qui monte |
| Armure | **un seul châssis améliorable au MAM**, dans lequel on **fusionne** les équipements voulus (jetpack, hoverpack, hazmat…) | trois ou quatre armures successives : des items quasi identiques, et le conflit de slot jamais résolu |

## Les trois paliers technologiques

C'est la grille de lecture de tout le document. Une techno qui ne respecte pas son palier est un bug
de design, pas une variante.

| Palier | Jalon d'entrée | Ce qui est permis | Ce qui est interdit |
|---|---|---|---|
| **Mécanique** | rien — dès l'atterrissage | tension, ressorts, lames, manivelle, pieux, aspiration | tout tir automatique, toute détection |
| **Poudre** | Coal Power → charbon + soufre | tir automatique, munition/douille, explosifs | ciblage sélectif, drones, priorisation |
| **Intelligent** | **Caterium** (Quickwire) puis **ordinateurs** | ciblage, radar, roombas, tourelles spécialisées, armure motorisée | — |

> 💡 La frontière la plus importante n'est pas mécanique/poudre, c'est **poudre/intelligent** : une
> tourelle à poudre tire sur ce qui bouge, une tourelle intelligente **choisit sa cible**. C'est
> exactement ce dont on a besoin quand les rôles d'ennemis apparaissent — et c'est ce que les boss
> débloquent.

## L'économie du loot

### Ce qui tombe, et d'où

| Item | Source | Statut |
|---|---|---|
| Hog / Stinger / Spitter / Hatcher **Remains** | tout cadavre de la faune | **vanilla** — désormais la matière première n°1 |
| **Alien Protein**, **DNA Capsule**, **Power Matrix** | chaîne vanilla à partir des Remains | **vanilla** — on branche nos recettes dessus |
| **Nerve Cluster** (`Desc_HP_NerveCluster`) | **mini-boss** et élites | *nouveau* — composants de ciblage, tout ce qui « choisit » |
| **Alien Core** (`Desc_HP_AlienCore`) | **boss** et nids majeurs | *nouveau* — spécialisations de tourelle, haut de l'arbre |

Deux items neufs, pas plus. De nouvelles ressources pourront accompagner de **nouveaux mobs** plus
tard — hors périmètre 1.0.

> 💡 Le partage est net : le loot **commun** (vanilla) alimente le volume — armes, munitions,
> plaques. Le loot **de boss** alimente la capacité — viser, trier, spécialiser. On ne peut donc pas
> automatiser sa défense en restant chez soi, et c'est ce qui relie les deux moitiés du mod.

### Le ramassage

| Outil | Palier | Ce qu'il ramasse |
|---|---|---|
| À la main | — | comme en vanilla : un cadavre, un clic |
| **Vacuum cleaner** (`ES_ARMS`) | mécanique | **le loot des cadavres dans un rayon**. On passe une fois après une vague, c'est ramassé. Ne touche pas à la flore : la tronçonneuse existe déjà. |
| **Roombas** (drones du poste de maintenance) | intelligent — ordinateurs + batteries | autonomes et **spécialisés** : un modèle flore, un modèle douilles perdues, un modèle réparation. Portée = zone du poste. |

Les **douilles**, elles, ne se ramassent pas : elles sortent de la tourelle **sur un tapis**. Les
munitions sont une filière d'industrialisation, pas une corvée de terrain. Le roomba « douilles »
n'existe que pour les tourelles isolées qu'on n'a pas branchées.

## La branche MAM — « Xeno-Armament »

Une branche à nous, avec un point d'entrée unique : la première analyse de *Remains*.

```mermaid
flowchart TD
    R(["Hog Remains<br/><i>loot vanilla</i>"]) --> X["<b>Xeno-Armament</b><br/>racine de la branche"]

    X --> M1["Mechanical Weaponry<br/><i>sarbacane, lame</i>"]
    X --> M2["Field Salvage<br/><i>vacuum cleaner</i>"]
    M1 --> M3["Crank Emplacement<br/><i>tourelle à manivelle</i>"]

    P(["Black Powder<br/><i>vanilla</i>"]) --> G1["Automated Ordnance<br/><i>tourelle auto, munition, douille</i>"]
    M3 --> G1
    G1 --> G2["Casing Recovery<br/><i>recyclage des douilles</i>"]
    G1 --> G3["Xeno Firearms<br/><i>armes à feu du mod</i>"]

    C(["Caterium + Computer<br/><i>vanilla</i>"]) --> I1["Targeting Systems"]
    NC(["Nerve Cluster<br/><i>mini-boss</i>"]) --> I1
    I1 --> I2["Autonomous Units<br/><i>roombas spécialisés</i>"]
    I1 --> I3["Powered Frame<br/><i>châssis d'armure + modules</i>"]

    AC(["Alien Core<br/><i>boss</i>"]) --> S1["Turret Specialization"]
    I1 --> S1
    S1 --> S2["Anti-Armour<br/><i>vs Tank</i>"]
    S1 --> S3["Anti-Air<br/><i>vs Flying</i>"]
    S1 --> S4["Suppression<br/><i>vs Scout</i>"]
```

> ❓ **À confirmer** : SML permet-il d'ajouter une **branche** MAM (un `Schematic` de type
> `EST_MAM` avec sa catégorie), ou seulement des recherches dans les branches existantes ?
> Hypothèse retenue : branche complète possible. Si ce n'est pas le cas, repli sur une entrée dans
> *Alien Organisms* qui ouvre le reste — la structure de l'arbre ci-dessus ne change pas, seul son
> point d'accrochage bouge.

## Palier mécanique — tiers 0 à 2

Le joueur n'a ni électricité continue ni poudre. Le mod lui donne de quoi **chasser, ramasser et
tenir une position à la main**.

| Objet | Type | Recette (indicative) | Rôle |
|---|---|---|---|
| **Blowgun** (sarbacane) | `ES_ARMS` | Iron Rod + Wire, craft main | Tir unique, longue portée, **silencieux : n'ajoute pas de menace locale**. L'arme de l'approche discrète. |
| **Iron Dart / Toxic Dart** | munitions | Iron Rod → 5 · + Alien Protein → 3 | Le dard toxique ralentit et achève dans la durée. |
| **Bone Blade** | `ES_ARMS` | Remains + Iron Plate | Mêlée, dégâts > Xeno-Zapper, **aucune consommation d'énergie**. |
| **Vacuum Cleaner** | `ES_ARMS` | Iron Plate + Rotor + Wire | Aspire le **loot des cadavres** dans un rayon. Le confort qui rend le farm supportable. |
| **Crank Emplacement** | buildable | Iron Plate + Rotor + Concrete | **La première tourelle.** Posable et déplaçable, non alimentée. Le joueur **monte dessus, vise, et tourne la manivelle** ; elle tire les **Spiked Rebar de son propre inventaire**. |
| **Armour Frame Mk.0** | `ES_BODY` | Iron Plate + Remains | Le châssis nu. Réduction de dégâts modeste. C'est la base que tout le reste améliorera. |

> 💡 La tourelle à manivelle est le meilleur objet du palier : elle **immobilise** le joueur pendant
> l'attaque. Il ne peut pas défendre et produire en même temps, il n'a aucune défense pendant son
> absence, et il sent physiquement pourquoi l'automatisation vaut le détour. C'est la meilleure
> introduction possible à la tourelle automatique.

> 💡 Elle consomme les **rebars du joueur**, pas un stock interne : plus de munitions dans les poches
> = plus de tir. Aucune logistique à coder, et la tension est immédiate.

## Palier poudre — phase 1 (Coal Power, tiers 3-4)

Le charbon apporte l'électricité continue et le soufre. L'usine tourne sans le joueur : la défense
doit en faire autant.

| Objet | Type | Rôle | État |
|---|---|---|---|
| **Machinegun Turret** | buildable production | Entrée munitions / sortie douilles / conso électrique. Tire sur ce qui bouge — **sans trier**. | ✅ `Turrets/` |
| **Ammo + Casing** | items | La paire qui fait tourner la filière. | ✅ |
| **Ammo Source** (établi) | buildable | Fabrique les munitions hors chaîne principale. | ✅ `HP_BuildableAmmoSource` |
| **Casing Recovery** | recette | Douille + poudre → munition. Rendement < 100 % : défendre consomme du métal net. | 🚧 à équilibrer |
| **Repair Tool + Kit** | `ES_ARMS` | Rend son intégrité à un bâtiment. | ✅ `Integrity/` |
| **Wall / Gate** | buildable | Canalise l'approche. N'arrête pas les Flying — c'est voulu. | ❌ |
| **Xeno Firearms** | `ES_ARMS` | Ligne d'armes à feu propre au mod, fabriquées avec du loot. Complète le Rebar Gun sans le doubler. | ❌ |

## Palier intelligent — Caterium et ordinateurs (phase 2 et au-delà)

Le moment où la défense cesse de tirer et commence à **choisir**. C'est aussi le moment où les rôles
d'ennemis deviennent lisibles, donc où la spécialisation devient nécessaire.

| Objet | Type | Rôle | Débloqué par |
|---|---|---|---|
| **Targeting Module** | composant | Le composant qui rend une machine capable de trier ses cibles. | Nerve Cluster (mini-boss) |
| **Radar** | buildable | Annonce une vague avant l'arrivée, relève la position des nids. | Targeting |
| **Roombas** (flore / douilles / réparation) | drones du poste de maintenance | Autonomes, spécialisés, rattachés à la zone du poste. | ordinateurs + batteries |
| **Powered Frame** | `ES_BODY` | Le châssis d'armure motorisé et ses emplacements de modules — voir ci-dessous. | Targeting + Power Matrix |
| **Precision Rifle + Scope** | `ES_ARMS` | Tuer une cible précise dans un groupe : Commander, Healer, ou le nid avant qu'il envoie. | Targeting | 🚧 `Weapons/` |
| **Tourelles spécialisées** | buildables | Une par rôle — voir la table suivante. | **Alien Core (boss)** |

## Les trois rôles de 1.0 et leur réponse

Trois rôles seulement, mais chacun doit avoir une **réponse identifiable**, sinon le joueur empile la
tourelle dominante et la spécialisation ne sert à rien.

| Rôle | Signature | Réponse dédiée | Débloquée par | Réponse de secours |
|---|---|---|---|---|
| **Scout** | rapide, fragile, en nombre | **Suppression Turret** — cadence élevée, dégâts de zone faibles | boss « essaim » | Machinegun (suffit longtemps) |
| **Tank** | très lent, ~10× PV, casse les murs | **Anti-Armour Turret** — cadence lente, gros dégâts par tir | boss « blindé » | munitions perforantes, tourelle à manivelle en tir direct |
| **Flying** | ignore murs et sol | **Anti-Air Turret** — projectile guidé | boss « volant » | aucune : sans elle, le périmètre est inutile |

> 💡 Chaque tourelle spécialisée est derrière **son** boss. Le joueur qui subit des volants sait quoi
> aller tuer, et pourquoi. C'est la traduction la plus directe de « l'industrie sert à conquérir le
> monde, pas seulement à se défendre ».

> ❓ **À confirmer** : que se passe-t-il si le joueur rencontre les Flying **avant** d'avoir trouvé
> leur boss ? Hypothèse retenue : les rôles n'apparaissent qu'à partir d'un palier de menace locale
> que le joueur atteint après avoir eu l'occasion de croiser le boss correspondant. À vérifier en
> jeu — si le cas se produit, il faut une réponse de secours coûteuse mais accessible.

## L'armure — un châssis, des modules

Le slot `ES_BODY` est unique et l'enum du moteur est fermé. Plutôt que de subir cette contrainte, le
mod en fait sa mécanique : **une seule armure, qu'on améliore et dans laquelle on fusionne les
équipements qu'on veut garder.**

```
Armour Frame Mk.0  →  [recherches MAM]  →  Powered Frame
   (mécanique)                              + emplacements de modules
                                                 │
                    ┌────────────────────────────┼────────────────────┐
              Module Hazmat              Module Jetpack        Module Hoverpack
           (protection radiations)      (mobilité verticale)     (déplacement)
```

- Le châssis **monte en protection** par recherche (plaques, alliages, Power Matrix).
- Chaque **module** est fabriqué à partir de l'équipement vanilla correspondant + du loot alien : on
  « sacrifie » son jetpack pour l'intégrer.
- Conséquence voulue : le mod **rend cumulables** des équipements que le jeu oppose, mais au prix
  d'une longue recherche et de ressources qui ne tombent que sur des boss. C'est une vraie
  récompense de fin de partie, et ça résout le conflit armure/Hazmat sans tricher.

> ❓ **À confirmer** : peut-on embarquer le **comportement** d'un `AFGEquipment` vanilla (Jetpack,
> Hazmat) dans un équipement custom ? Hypothèse retenue : **non** — on ré-implémente l'effet
> (résistance aux radiations, poussée verticale) dans notre châssis plutôt que d'instancier leur
> classe. Plus de code, mais aucune dépendance à des membres protégés. À trancher au premier module.

## Attaquer un nid — le mode défense

Détruire un nid se fait **à l'arme**, en le vidant. Il n'y a pas d'objet dédié, mais il y a une
mécanique :

1. Le nid encaisse un premier coup → il bascule en **mode défense**.
2. Il **produit des défenseurs beaucoup plus vite, sans plafond**, tant que le joueur reste dans son
   rayon. L'assaut devient une course : détruire avant d'être submergé.
3. Si le joueur **décroche**, un **timeout** ramène le nid à son état normal.

Trois conséquences de design, toutes voulues :

- **On n'entame pas un nid, on l'assaut.** Grignoter puis fuir ne sert à rien : le timeout annule le
  progrès de pression, et revenir signifie recommencer.
- **Le sniping à l'infini est mort.** Tirer depuis une crête déclenche le mode défense comme le reste ;
  le fusil de précision sert à *ouvrir* l'assaut, pas à le remplacer.
- **La difficulté est auto-ajustée sans chiffre.** Un joueur bien équipé finit avant la montée ; un
  joueur pressé se fait déborder par sa propre lenteur.

> ❓ **À confirmer** : la valeur du timeout et le rayon d'engagement. Hypothèse retenue : ~90 s hors
> rayon pour retomber, rayon aligné sur celui du nid. À sentir en jeu, pas à calculer.

> ❓ **À confirmer** : le spawn « non plafonné » a un coût CPU réel — le budget mesuré est de
> ~0,0035 ms par créature sans controller, mais bien plus avec. Hypothèse retenue : pas de plafond
> *logique*, mais un plafond **technique** de sécurité (nombre de créatures vivantes simultanées),
> réglé haut et invisible pour le joueur.

## Points ouverts

Récapitulatif des `❓` ci-dessus, par ordre de blocage :

1. **Branche MAM complète ou greffe** — décide de la structure de tous les schematics.
2. **Modules d'armure : ré-implémenter ou embarquer** les équipements vanilla.
3. **Rôle rencontré avant son boss** — trou possible dans la progression.
4. **Timeout et rayon du mode défense** — se règle en jeu.
5. **Plafond technique de spawn** en mode défense.

## Prochaines actions

1. Trancher le point 1 (branche MAM) — c'est le seul qui bloque l'écriture du code.
2. Coder le **palier mécanique** dans l'ordre : `Vacuum Cleaner` → `Bone Blade` → `Blowgun` →
   `Crank Emplacement`. C'est le plus petit chemin complet « je tue, je ramasse, je fabrique, je
   tiens une position », et il ne dépend d'aucun bâtiment ni d'aucune électricité.
3. Puis la **racine de la branche MAM** (`Xeno-Armament` à partir des Remains), qui donne enfin une
   raison d'exister au loot vanilla.
4. Le **mode défense des nids** peut se coder indépendamment, sur `Nests/` qui existe déjà.
5. Reporter les nouveaux déclencheurs narratifs dans
   [plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) — fait le 2026-08-09.

## Références

- [README.md](../README.md) — vision gameplay, rôles d'ennemis, économie de guerre
- [plan_phases_et_voix_ado.md](plan_phases_et_voix_ado.md) — la frise des phases et les répliques d'ADO
- [ROADMAP.md](../ROADMAP.md) — découpage en versions, principes de travail
- [recettes/equipement-tenu-en-main.md](recettes/equipement-tenu-en-main.md) — pipeline d'un `AFGEquipment` custom
- [recettes/widget-de-machine-constructor.md](recettes/widget-de-machine-constructor.md) — la tourelle comme machine de production
- [nid-buildable-spawner.md](nid-buildable-spawner.md) — brique technique des nids
- [recettes/reference-hierarchie-des-creatures.md](recettes/reference-hierarchie-des-creatures.md) — hiérarchie des créatures, loot vanilla
- [FGEquipment.h](../../../Source/FactoryGame/Public/Equipment/FGEquipment.h) — `EEquipmentSlot`, enum fermé
- `Content/FactoryGame/Resource/Parts/SpikedRebar` — la munition du palier mécanique

## Journal

- 2026-08-09 — réécriture complète après arbitrage. Les trois paliers technologiques deviennent la
  colonne vertébrale. L'équarrissoir et les quatre ressources aliens de la première version sont
  abandonnés au profit du **loot vanilla + Nerve Cluster + Alien Core**, d'une **branche MAM dédiée**,
  du **vacuum cleaner** puis des roombas, de la **tourelle à manivelle** comme première défense, de
  l'**armure modulaire** à fusion d'équipements, et du **mode défense** des nids. Rôles ramenés à 3.
- 2026-08-09 — création (version abandonnée : chitine, équarrissoir, 4 ressources, 3 armures).
