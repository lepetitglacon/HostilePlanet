# CLAUDE.md — Hostile Planet (côté dev, en français)

Ce fichier est la **contrepartie interne** du [`README.md`](README.md).

| Fichier | Public | Langue | Contenu |
|---|---|---|---|
| [`README.md`](README.md) | **joueurs** | anglais | Ce que le mod fait, comment l'installer, comment le régler. |
| **`CLAUDE.md`** (ici) | **dev / assistant** | français | La vision de design, les règles de code, la structure du dépôt. |
| [`DEV.md`](DEV.md) | dev | français | Boucle de dev, scripts, environnement machine, dépannage. |
| [`ROADMAP.md`](ROADMAP.md) | dev | français | Découpage v0.1 → v1.0, objectif et critère de sortie de chaque version. |

La séparation est volontaire : le README ne doit contenir **que** ce qu'un joueur a besoin de lire,
et rien de ce qui n'est pas encore construit. Tout le reste — la vision long terme, les décisions,
les pièges — vit ici.

---

## 1. Ce qu'on développe

On développe **le mod HostilePlanet** pour Satisfactory.

Le dépôt qui l'héberge (`SatisfactoryModLoader`) est le **starter project SML** : c'est
l'environnement d'accueil (moteur, headers du jeu, SML, Alpakit). Ce n'est **pas** le sujet du
travail — c'est l'outillage.

> **Règle par défaut :** *toute* question, demande, tâche ou discussion se rapporte au mod
> HostilePlanet, même si ce n'est pas dit explicitement. Une question sur les créatures, les
> commandes de chat, le build, l'IA, les tourelles = une question sur HostilePlanet.

**Conséquence sur les fichiers créés :** tout nouveau fichier (code, doc, script, note, plan) va
dans ce dossier — jamais à la racine du starter project ni dans `Source/FactoryGame/`.

| Type de fichier | Emplacement |
|---|---|
| Code C++ du mod | `Source/HostilePlanet/Public\|Private/<Feature>/` |
| Documentation | `docs/` |
| Scripts | `*.sh` (racine du mod) |
| Assets | `Content/` |

On ne modifie **jamais** les fichiers du jeu (`Source/FactoryGame/`, `Content/FactoryGame/`) : ce
sont des headers/assets de référence, en lecture seule. On s'en sert pour comprendre et pour hériter.

> 🎯 **Suivi des tâches = issues GitHub du dépôt `lepetitglacon/HostilePlanet`, rien d'autre.**
> Une version = une issue parent (`#1`…`#8`, labels `v0.x`) dont les tâches sont des **sub-issues**.
> Le découpage est dans [`ROADMAP.md`](ROADMAP.md). « Où on en est de la 0.4 ? » = lire l'issue #4 et
> ses sub-issues — **pas** le board Trello (abandonné) ni une checklist de README.

---

## 2. LA VISION GAMEPLAY

Cette section est la source de vérité du design. Elle décrit **où on va**, pas ce qui est déjà codé
(ça, c'est le README et les issues). Ne rien proposer qui la contredise sans le dire explicitement.

### Philosophie

Ce mod s'inspire des attaques de biters de **Factorio**, mais **ne cherche pas à les copier**.
Satisfactory est plus immersif, en 3D, avec une progression plus lente : des vagues d'attaques trop
fréquentes deviendraient vite pénibles et casseraient le rythme du jeu.

L'objectif est différent :

> **Faire évoluer le monde pour qu'il réagisse à l'industrialisation du joueur.**
> La guerre est une *conséquence de la pollution industrielle*, pas une mécanique permanente.

Ce n'est pas un tower defense. C'est une **guerre écologique**.

- **Au début** : le monde est sauvage, les créatures sont neutres — comme le Satisfactory actuel.
- **Puis l'usine grandit** : plus tu consommes d'énergie, produis, construis et exploites, plus tu
  génères un **Threat Level**.
- Les créatures finissent par considérer l'usine comme une menace.

### Le Threat Level

Un niveau de menace global, calculé à partir de l'empreinte industrielle du joueur :

```
Threat = Production
       + Consommation électrique
       + Nombre de bâtiments
       + Pollution
       + Temps de jeu
```

- **Il augmente** avec l'activité industrielle.
- **Il diminue** si l'usine s'arrête ou si certains bâtiments sont détruits.

Le Threat module l'intensité, la fréquence et la spécialisation des attaques.

### Les nids (le cœur du système)

Plutôt que des **vagues périodiques** artificielles, les attaques émergent de **nids** :

- Chaque nid **accumule des ressources** au fil du temps.
- Quand il estime avoir assez de force, il lance une **attaque ciblée**.
- Plus les infrastructures du joueur sont **proches** ou **perturbent son territoire**, plus cette
  décision arrive **vite**.
- **Détruire un nid** réduit durablement la pression dans une région ; en laisser plusieurs prospérer
  crée naturellement des offensives plus importantes.

Ce modèle rend les attaques moins mécaniques et donne un **vrai choix stratégique** :

1. investir dans des défenses,
2. partir en expédition pour éliminer des nids,
3. ou accepter un niveau de menace plus élevé.

#### Pourquoi pas du spawn aléatoire ?

Le spawn aléatoire transforme les ennemis en simple **taxe** : le joueur ne comprend pas pourquoi
il est attaqué, ne peut pas agir sur la cause et ne peut pas planifier. Ça marche pour un survival,
pas pour un jeu d'automatisation où le plaisir vient de **comprendre les systèmes**. On finit par
« toutes les X minutes, une vague arrive » et le joueur construit juste plus de tourelles.

Les nids physiques inversent ça : l'industrie devient un moyen de produire des armes pour
**conquérir le monde**, pas seulement défendre son usine.

#### Les nids évoluent

```
Petit nid  →  Moyen nid  →  Grand nid  →  Ruche
```

Chaque évolution augmente le **rayon d'influence**, génère **plus de mobs**, **essaime** de nouveaux
petits nids, et débloque de **nouveaux types d'ennemis**. Un nid proche ne peut donc pas être ignoré
éternellement.

#### Les attaques ont une origine visible

Au lieu d'une « vague qui apparaît », le nid **détecte** (pollution, bâtiments proches) puis
**envoie un groupe** — que le joueur peut **voir sortir physiquement du nid** et suivre jusqu'à son
origine. L'attaque a une cause, et une adresse.

#### La menace par nid

En plus du Threat global, chaque nid a son **niveau de menace local** :

| Niveau | Ce que le nid envoie |
|---|---|
| 1 | Scouts |
| 2 | Petites vagues |
| 3 | Créatures spécialisées |
| 4 | Créatures volantes |
| 5 | Raid massif |

Cette montée est **visible dans le monde** : végétation alien, spores, matière organique,
tentacules, bâtiments infectés. Le joueur *voit* qu'il faut agir avant que ça n'arrive.

### Exploration & structures aliens

| Catégorie | Contenu | Récompense |
|---|---|---|
| **Petits nids** | Faciles, produisent les créatures de base | Sécuriser la zone |
| **Ruches** | Plusieurs entrées, défenses naturelles, mini-boss | Ressources aliens |
| **Structures alien** | Très rares, ne produisent pas forcément de mobs : laboratoire, usine biologique, tour de communication, portail — chacune avec sa mécanique propre | Technologies |
| **Forteresses** | Immenses donjons multi-salles, boss final | Loot majeur |

#### Les boss vivent dans des structures

Pas de boss posé « au milieu de la map » : ils sont au fond d'une structure à traverser — une vraie
**expédition**.

```
Entrée → Salle 1 → Salle 2 → Générateur → Boss
```

#### La boucle de progression

```
Construire l'usine → produire de meilleures armes → détruire des nids
      ↑                                                    │
      └── usine plus grande ← nouvelles technos ← ressources rares
                    (et les nouveaux nids deviennent plus dangereux)
```

#### Le spawn : approche hybride

- **~95 % des ennemis** proviennent de nids, ruches ou structures aliens ; les raids **sortent
  réellement** de ces nids et se déplacent jusqu'à la base.
- Les **boss** vivent dans des structures uniques à explorer.
- Quelques **créatures errantes** existent sans nid, pour que l'exploration reste vivante même dans
  une zone nettoyée.
- Des **événements exceptionnels** (migration, météorite alien, éruption biologique…) peuvent
  ponctuellement faire apparaître des ennemis hors nid.

#### Ce qu'on évite

- Des ennemis qui apparaissent **derrière le joueur**.
- Des vagues « magiques » **sans origine**.
- Des nids qui **réapparaissent au même endroit** juste après leur destruction.
- Une difficulté qui se résume à des **sacs à PV**.

### Les phases de la partie

| Phase | Nom | Ce qui se passe |
|---|---|---|
| **1** | Exploration | Aucune attaque. Le joueur découvre la map. Comme actuellement. |
| **2** | Harcèlement | Quelques scouts (ex. 2 chiens, 1 crabe, 1 sanglier) attaquent une petite structure extérieure. *« Il faudrait peut-être protéger mes mineurs. »* → découverte des tourelles. |
| **3** | Colonisation | Les colonies proches deviennent hostiles. Des groupes (~10 mobs, plusieurs directions) **priorisent les générateurs**. Le joueur construit murs et tours. |
| **4** | Guerre | Les créatures **se spécialisent** (voir rôles ci-dessous). Il faut mixer les défenses. |
| **5** | Cataclysme | La planète répond : énormes essaims, **boss**, attaques coordonnées. |

### Les biomes = des factions

| Biome | Faction |
|---|---|
| Grass Fields | Animaux faibles |
| Rocky Desert | Créatures rapides |
| Northern Forest | Insectes |
| Swamp | Créatures toxiques |
| Dune Desert | Monstres géants |
| Red Jungle | Très agressifs |

### Les ennemis — des rôles, pas juste plus de PV

| Rôle | Comportement |
|---|---|
| **Scout** | PV faible, très rapide |
| **Tank** | Très lent, ~10× PV |
| **Runner** | Extrêmement rapide |
| **Flying** | Ignore / contourne les murs |
| **Burrower** | Passe sous les murs, apparaît derrière les défenses |
| **Acid** | Détruit les bâtiments |
| **EMP** | Neutralise / désactive les tours |
| **Bomber (Suicide)** | Explose au contact |
| **Healer** | Soigne les autres créatures |
| **Commander** | Buffe le groupe |

Certains mobs sont **résistants à certains types d'attaque** → chaque défense a ses forces et
faiblesses.

### Économie de guerre

Une véritable **nouvelle chaîne industrielle**, avec sa propre logistique (chaque tourelle consomme
une munition différente).

```
Iron → Steel → Gun Barrel → Turret
Copper → Powder → Ammo
```

Puis montée en gamme : Explosive, Incendiary, Armor Piercing, EMP, Missiles, Laser Cells, Plasma…

#### La tourelle est un bâtiment de production, pas une déco

C'est le point de bascule du design : une tourelle n'est **pas** un mur qui tire gratuitement, c'est
une **machine d'usine** (au sens Satisfactory) — dérivée de la même base que le Constructor. Elle a
donc, nativement :

- une **entrée** : un tapis lui amène des **munitions** (son stock interne se vide à chaque tir) ;
- une **sortie** : elle recrache les **douilles vides** sur un autre tapis ;
- une **consommation d'énergie** : plus de munition ou plus de courant ⇒ plus de tir.

Défendre coûte de la production, et sous pression (Threat élevé) la conso de munitions explose.

#### La boucle des douilles : rien ne se perd

```
Douille vide + Poudre  →  Munition    (recyclage : récupère la douille, recoûte juste la charge)
```

- **Boucle quasi fermée** en régime calme : on ne rachète que la poudre.
- **Fuite sous le feu** : une partie des douilles tombe hors du tapis, donc une défense intense
  **consomme du métal net**. C'est le robinet économique de la difficulté.
- Chaque type de munition a **sa** douille et **son** recyclage.

```
                 ┌───────────────── tapis munitions ─────────────────┐
   Poudre ─▶ [ Constructor: recyclage ] ─▶ Munition ─▶ [ TOURELLE ] ─▶ tir
                 ▲                                          │
                 └────────────── tapis douilles ◀───────────┘  (avec pertes)
```

### Les bâtiments visés

- **Tourelles** : Mitrailleuse → Canon → Lance-flammes → Laser → Missiles → Artillerie → Railgun
- **Supports** : radar/détecteur, mur / mur renforcé / porte, projecteur, réparateur automatique,
  bouclier énergétique, stock de munitions, convoyeur de munitions

### Nom du mod

Le nom évoque la **réaction du monde**, pas le tower defense : **Hostile Planet**.

<details>
<summary>Autres pistes de noms envisagées</summary>

**Immersifs** : Planetary Resistance, Industrial Reckoning, Nature Strikes Back, The Awakening,
Planet Under Siege, Adaptive Wildlife, Planetfall Defense
**Style Satisfactory** : Hostile Expansion, Factory Under Siege, FICSIT Defense Initiative,
FICSIT War Protocol, Planet Defense Program
**Marquants** : Planetfall, Overrun, Extinction Protocol, War for Massage-2(A-B)b, Siege
</details>

---

## 3. Suivre la doc officielle : C++ pour la logique, Blueprint là où la doc le fait

Le dev débute en UE5 et n'est pas à l'aise avec les Blueprints — mais ça ne veut **pas** dire
« tout en C++ ». La boussole, c'est la **doc officielle SML** : là où elle fait une chose en
**Blueprint / éditeur** (coquille de buildable, mesh via `FGColoredInstancedMeshProxy`, matériau, BP
de créature héritant d'un `Char_*`…), **on la fait en Blueprint**. Ne pas se contorsionner en C++
pour éviter un Blueprint que la doc recommande (c'est ce qui a rendu la tourelle invisible).

Ordre de préférence :

1. **C++ pour la LOGIQUE** (systèmes, commandes, composants, visée, économie) — dès que possible.
2. **Config / data assets pilotés depuis le C++** (`UPROPERTY(EditAnywhere)`).
3. **Blueprint / éditeur pour les ASSETS** (mesh, matériau, placement visuel, coquille de buildable
   ou de créature) — **quand la doc le fait ainsi**, sans chercher à l'éviter.

Les trois raisons de garder la **logique** en C++ (détaillées dans [`DEV.md`](DEV.md)) : pas de Live
Coding sur Linux → un changement de logique en `.cpp` évite le cycle éditeur fermer/rebuild/rouvrir ;
le C++ est lisible sans savoir UE5 ; un Blueprint est un binaire, invisible pour un assistant.

Partage typique : une coquille **Blueprint** (meshes, matériau, placement) qui hérite d'une **classe
C++** portant tout le comportement ; le C++ retrouve les composants du BP (par nom/tag) et les pilote.

> **⚠️ Règle absolue quand une étape passe par l'éditeur : l'écrire en RECETTE pas-à-pas.**

### Quand l'éditeur est vraiment nécessaire → guider pas à pas

Si une manipulation dans l'éditeur Unreal est inévitable, il faut donner des instructions
**explicites, étape par étape**, en supposant zéro connaissance d'UE5 :

- où cliquer exactement (nom du panneau, du menu, de l'onglet — pas juste « dans le Details panel ») ;
- le chemin complet des assets (`/HostilePlanet/Char_HP_Runner`, pas « le BP du runner ») ;
- ce qu'on doit **voir** à chaque étape pour confirmer que ça a marché ;
- quoi faire si l'écran ne ressemble pas à la description ;
- et à la fin, comment vérifier en jeu.

Jamais de raccourci du type « configure le comportement de l'IA dans le Behavior Tree » : ce genre de
phrase est inexploitable. Soit c'est détaillé clic par clic, soit on trouve une façon de le faire en
C++. **Avant de proposer une solution éditeur, chercher d'abord l'équivalent en C++.**

---

## 4. Méthode de travail

- **Les cheats d'abord** : chaque système de gameplay arrive avec sa commande de chat qui le pilote
  ou l'observe (`/threat set 50`, `/nest attack`, `/wave nests 6`…). On prouve qu'un élément marche
  isolément avant de le brancher à la logique automatique.
- **Boucle de dev normale** (changement de code) : éditer le `.cpp` → **Ship** (`alpakit.sh`) →
  relancer le jeu → tester la commande. L'éditeur n'est pas nécessaire. Le jeu doit être fermé (DLL
  verrouillée).
- **Boucle asset** (Blueprint/mesh/matériau) : **Build** (`build.sh`) puis ouvrir l'éditeur Unreal.
- Les explications, commentaires et docs internes sont en **français**. Le `README.md` est la seule
  pièce en **anglais** — c'est la vitrine joueur.

---

## 5. Structure du code

Sources rangées **par feature** dans `Source/HostilePlanet/Public|Private/` :

| Dossier | Rôle | Commandes |
|---|---|---|
| `Core/` | Module racine, config du mod, déblocages dev | `/hp` |
| `Chat/` | Outil de chat dev (historique, complétion) | `/hist` |
| `Threat/` | Jauge de menace globale + grille de pression locale | `/threat` |
| `Nests/` | Promotion des spawners en nids, mémoire, soulagement, factions | `/nest` |
| `Fauna/` | Director de faune : peuplement numérique, formes, boids, **orchestrateur des vagues** | `/fauna` |
| `Waves/` | Pilotage et observation des assauts | `/wave` |
| `Siege/` | PV des bâtiments, attaque des bâtiments par les créatures | `/dmg` |
| `Integrity/` | Usure, poste de maintenance, outil et kit de réparation | `/repair` |
| `Turrets/` | Tourelle-usine, munitions, douilles, canon, établi | `/turret` |
| `Katana/` | Arme de mêlée AOE + onde de choc | `/katana` |
| `Weapons/` | Fusil de précision, visée | — |
| `Scanner/` | Radar de créatures | `/radar` |
| `Creatures/` | Composants et spawn manuel de créatures | `/spawn` |
| `Narrative/` | Voix ADO, messages narratifs | `/ado` |
| `UI/`, `Debug/` | Bannière de vagues, panneau dev, HUD de debug | `/panel`, `/hud` |

**Includes internes qualifiés obligatoires** (`bLegacyPublicIncludePaths = false`) :
`#include "Siege/HP_SiegeComponent.h"`, jamais `"HP_SiegeComponent.h"`. Les `.generated.h` et les
includes moteur/FactoryGame restent nus.

---

## 6. Comment marche le rythme des attaques (référence)

C'est le système le plus souvent mal lu, parce que **aucun réglage ne dit directement « une vague
toutes les X minutes »** : la cadence est émergente. Le cycle complet :

```
    ┌── les nids accumulent de la force en parallèle ──┐
    │   gain/s = StrengthPerSecond                     │
    │          + StrengthPerThreatPerSecond × menace   │
    │          × soulagement local × rancune de faction│
    └──────────────────────┬───────────────────────────┘
                           │  un nid est "prêt" à AttackThreshold
                           ▼
   AutoAssaultTick (1 Hz, AHP_FaunaDirector) :
     • une vague est-elle déjà en cours ? → on attend      ← « une seule vague à la fois »
     • cooldown écoulé ?                  → sinon on attend
     • verrou de phase ouvert ?           → sinon rien ne part (piège classique)
     • classe TOUS les nids prêts par opportunité (empreinte visée / distance)
     • les MaxNestsPerWave meilleurs partent ENSEMBLE, chacun vers SA cible   ← le SALVO
                           │
                           ▼
   Chaque groupe : trajet hors champ (AssaultSpeed) → instanciation à l'approche
                   → combat, ou résolution abstraite si personne ne regarde
                           │
                           ▼
   Résolution du DERNIER groupe → ScheduleAssaultCooldown() → +AssaultCooldownSeconds
```

**Conséquences à retenir :**

- **Le cooldown part de la FIN de la vague, pas de son départ.** La période réelle vaut donc
  `durée de la vague + AssaultCooldownSeconds`, où la durée est dominée par le trajet
  (`distance / AssaultSpeed`, jusqu'à ~200 s pour les 600 m d'`AttackRange`).
- **Sur une carte mûre, l'accumulation des nids n'est PAS le facteur limitant.** Vingt nids
  plafonnent en permanence ; c'est le cooldown qui fixe la cadence. `AttackThreshold` et
  `StrengthPerThreatPerSecond` ne pèsent vraiment qu'en début de partie, ou quand peu de nids sont à
  portée.
- **La taille d'une vague = `MaxNestsPerWave` × (jauge% × population résidente du nid)**. La
  population résidente vient de `AHP_NestDirector::PopulationByPhase` (2-4 en phase 1 → 12-20 en
  phase 5), **pas** de la config. C'est pour ça que `MaxNestsPerWave` est le vrai levier de masse.
- ⚠️ **`Nests.MaxCreaturesPerAssault` (config) ne fait rien dans le chemin normal.** Il n'est lu que
  par le repli utilisé quand le nid n'a **aucun** groupe résident (`/nest attack` sur une partie où
  le peuplement est éteint). À corriger ou à retirer de la config.

Les presets de difficulté livrés aux joueurs sont dans le [`README.md`](README.md#difficulty-presets).

### ⚠️ Le piège de la marge de trace au sol (a mordu deux fois)

`ProjectToGround(World, Location, bFound, UpMarginCm)` part **au-dessus** du point demandé. Avec la
marge par défaut (200 m), elle trouve « le premier sol depuis le ciel », c'est-à-dire la **surface** —
ce qui est juste pour un point de surface et **faux pour tout ce qui vient d'une grotte**.

Le symptôme est toujours le même et ne ressemble pas à sa cause : *des créatures de grotte
apparaissent sur la montagne au-dessus, et descendent la pente en ligne droite au lieu de contourner*.

| Point d'appel | Marge | Réparé le |
|---|---:|---|
| Matérialisation d'un mob (`SpawnMobActor`) | **3000** (30 m) | 2026-08-09 |
| Départ du corridor d'approche (`ComputeApproachPath`) | **3000** (30 m) | 2026-08-11 |
| Échantillons du filet terrain | 20000 (défaut) | — *(un corridor de surface : correct)* |
| Anneau de benchmark | 20000 (défaut) | — *(cheat de surface : correct)* |

**Règle : dès qu'un point vient d'un nid, d'un groupe ou d'un mob, son Z fait autorité → marge
courte.** La marge longue n'est légitime que pour un point choisi arbitrairement en surface.

### ⚠️⚠️ IL N'Y A PAS *UNE* NAVMESH DANS CE JEU, IL Y EN A SIX

`Config/DefaultEngine.ini` (`[/Script/NavigationSystem.NavigationSystemV1]`) déclare **six agents de
navigation**, chacun avec sa propre classe de données et son propre gabarit :

| Agent | NavData | Rayon | Hauteur |
|---|---|---:|---:|
| Critter | `FGCritterNavMesh` | 20 | 70 |
| Default | `FGDefaultNavMesh` | 85,5 | 144 |
| Alpha | `FGAlphaNavMesh` | 120 | 144 |
| Elite | `FGEliteNavMesh` | 125 | 256 |
| Giraffe | `FGGiraffeNavMesh` | 175 | 800 |
| Turtle | `FGTurtleNavMesh` | 300 | 300 |

**Toute API de navigation appelée sans agent tape dans la navmesh « Default ».**
`ProjectPointToNavigation(Point, Out, Extent)` et `FindPathToLocationSynchronously(World, A, B)` en
font partie. C'est le bug du 2026-08-11 : on demandait « où peut marcher un bipède de 1,44 m » pour
router des **araignées de grotte**, et dans un boyau la réponse est « nulle part ». Le log disait
`depart hors navmesh` alors que la navmesh des araignées existait à cet endroit.

**Règle : on route toujours sur la navmesh de l'ESPÈCE.** `AFGCreature::GetNavAgentName()` et
`GetAdjustedNavAgentProps()` (publics) donnent l'agent ; `GetNavDataForProps()` donne la navmesh ;
`ProjectPointToNavigation(..., NavData)` et `FindPathSync(FPathFindingQuery(nullptr, *NavData, …))`
l'utilisent. Toujours `SetAllowPartialPaths(true)` : la navmesh n'existe que par îlots.

### Les tuiles n'existent que s'il y a un invoker

`bGenerateNavigationOnlyAroundNavigationInvokers=True` : un nid dans une grotte jamais visitée n'a
**aucune tuile**, quelle que soit la navmesh interrogée. Le jeu a déjà l'outil —
`AFGCreatureSpawner::RegisterAsNavigationInvoker(bool)`, public.

Le mod l'allume sur le nid **source** d'un assaut, et seulement tant que cet assaut vit
(`SetAssaultInvoker` / `SweepAssaultInvokers`). **Ne jamais l'allumer sur tous les nids connus** :
générer des tuiles est cher, et il y en a une centaine de chargés en permanence. Les tuiles
n'arrivent pas dans la frame de la demande — c'est le recalcul du corridor à 0,5 Hz qui les récolte.

**Ne pas confondre « la navmesh » et « ses tuiles ».** La navmesh d'un agent est **globale** : une
seule `ANavigationData` pour toute la carte, grotte et surface comprises. Un seul `FindPathSync`
peut donc aller de la grotte à la base — **il n'y a rien à recoudre entre plusieurs navmesh**. Ce
qui est local, ce sont les tuiles peuplées.

**Et les créatures ne sont pas des invokers** : dans tout `Source/FactoryGame`, le seul invoker est
`AFGCreatureSpawner`. Un corridor ne s'allonge donc **pas** tout seul pendant le trajet — un ancien
commentaire du code le promettait, c'était faux. Le partage assumé :

| Portion du trajet | Qui la calcule | Pourquoi |
|---|---|---|
| Sortie du nid (îlot de l'invoker) | **navmesh de l'espèce** | c'est là qu'est le relief piégeur : grotte, boyau, corniche |
| Le reste, à ciel ouvert | filet terrain (ligne échantillonnée, posée au sol) | pas de tuiles, et une ligne collée au sol suffit |

Rendre le trajet ENTIER navmesh demanderait un invoker qui suit le groupe (génération de tuiles sur
400 m par vague) : coût non mesuré, et pas nécessaire pour le problème observé.

### 🎯 Demander au jeu où une créature peut se tenir, au lieu de le deviner

**La trace au sol ne répond pas à la bonne question.** Elle dit « il y a du solide sous ce point » ;
ce qu'on veut savoir, c'est « cette espèce peut-elle se tenir ici ? ». Les deux divergent exactement
là où ça fait mal : plafond de grotte, corniche, paroi, toit de bâtiment.

Le spawner vanilla, lui, a la bonne méthode. `FSpawnData::WaitingForSpawnLocation` /
`SpawnLocationWaitTimeStamp` ne se comprennent que d'une façon : `AFGCreatureSpawner` **demande à la
navigation un point navigable dans son `mSpawnRadius`**, et attend la réponse. Un point de navmesh
est praticable pour cet agent **par construction**.

Le mod suit désormais la même règle, aux deux endroits qui posent une position :

| Endroit | D'abord | Repli |
|---|---|---|
| Départ du corridor (`ComputeApproachPath`) | projection serrée, puis `GetRandomPointInNavigableRadius` autour du nid dans son `mSpawnRadius` | trace au sol + filet terrain |
| Naissance d'un mob (`SpawnMobActor`) | le point de formation recalé sur la navmesh de l'espèce (extent serré) | trace au sol, marge 30 m |

Deux garde-fous indissociables de cette technique, sinon elle rouvre le bug qu'elle répare :

- **chercher dans un RAYON, jamais dans une boîte haute.** `ProjectPointToNavigation` avec un extent
  Z généreux remonte à la surface ; `GetRandomPointInNavigableRadius` cherche autour.
- **garde verticale explicite** (ici 20 m contre le Z du nid) : même un rayon généreux peut attraper
  la navmesh du plateau au-dessus d'une grotte.

`mSpawnRadius` est `protected` → réflexion UPROPERTY, comme `mNumberOfCreatures`.

### ⚠️ Deux pièges de pathfinding mesurés en jeu (2026-08-11)

**`bRequireNavigableEndLocation` vaut `true` par défaut** dans `FPathFindingQueryData`, et il
court-circuite tout : si la DESTINATION ne se projette pas sur la navmesh, `FindPathSync` échoue
AVANT de chercher — `SetAllowPartialPaths(true)` n'y change rien. Or nos destinations (la base du
joueur) ne sont jamais sur la navmesh. Symptôme observé : « navmesh trouvée au départ, mais aucun
chemin rendu vers la cible ». Toute requête du mod doit poser
`SetRequireNavigableEndLocation(false)` **et** `SetAllowPartialPaths(true)`.

**`AFGCreatureSpawner::RegisterAsNavigationInvoker(true)` ne suffit pas** : mesuré deux vagues de
suite, cinq minutes d'écart, zéro tuile générée autour du nid. L'implémentation du jeu est opaque
(conditions internes inconnues). Le mod double donc l'appel avec l'API moteur, qui est un contrat :
`UNavigationSystemV1::RegisterInvoker(*Spawner, rayons, FNavAgentSelector(), Priority)` +
`UnregisterInvoker` à la fin. Le DIAG logge aussi `IsNavigationBuildingLocked()` et
`GetNumRunningBuildTasks()` — l'ini du jeu porte `bInitialBuildingLocked=True`, et si le verrou est
encore posé en cours de partie, AUCUN invoker ne produira jamais rien (c'est alors lui qu'il faut
attaquer, pas la façon de s'enregistrer).

Le même saut peut aussi passer par `ProjectPointToNavigation` : un extent vertical généreux
(200 m) laisse la projection quitter la grotte pour accrocher la navmesh de la surface. Extent Z
serré (10 m) une fois le départ posé au sol.

Enfin, `SnapGroupToPathStart` refuse tout recalage de plus de 50 m et le logge en `Warning` : c'est
le garde-fou qui empêche la classe de bug de revenir par une porte qu'on n'a pas encore vue.

---

## 7. Worktree Manager — plusieurs features en parallèle

`Mods/HostilePlanet` dans le starter project est un **symlink** vers l'un des worktrees de
`/home/esteban/SatisfactoryModding/hp-worktrees/`. Le worktree visé change au fil du travail : **ne
jamais déduire la branche depuis ce chemin** — lire d'abord `curl -s localhost:7799/api/state | jq`.

Dashboard : `/home/esteban/SatisfactoryModding/worktree-manager/` → <http://localhost:7799>
(`./launch.sh --bg`). Un seul worktree est monté à la fois (il n'y a qu'un projet Unreal).

| Badge | Veut dire |
|---|---|
| **monté** | `Mods/HostilePlanet` pointe ici |
| **éditeur à jour** / **périmé** | dernier `build.sh` ici, rien édité depuis / édité depuis |
| **dans le jeu** / **périmé** | dernier `alpakit.sh` venait d'ici / le jeu tourne du vieux code |

**Avant de conclure qu'un comportement est buggé, vérifier que ce qui tourne est bien à jour.**

---

## 8. Documents de référence

| Fichier | Contenu |
|---|---|
| [`DEV.md`](DEV.md) | Boucle de dev, scripts (`alpakit.sh`, `build.sh`…), environnement machine, dépannage GPU Linux/Proton, commandes de chat existantes. |
| [`ROADMAP.md`](ROADMAP.md) | Découpage v0.1 → v1.0 : objectif, critère de sortie, cheats et risque de chaque version. |
| [**`docs/recettes/INDEX.md`**](docs/recettes/INDEX.md) | **Le livre de recettes : « je veux créer un véhicule / un équipement / une créature… » → la marche à suivre.** Tout ce que la doc officielle SML ne couvre pas, avec le symptôme exact de chaque piège, et les huit règles de la maison. **À ouvrir AVANT d'écrire un nouveau type d'objet.** |
| [`docs/recettes/reference-hierarchie-des-creatures.md`](docs/recettes/reference-hierarchie-des-creatures.md) | Hiérarchie réelle des classes du jeu (`AFGCharacterBase` → `AFGCreature` → `AFGEnemy`), contrôleur IA, spawners, familles, loot. |
| [`docs/sml-dev-docs/INDEX.md`](docs/sml-dev-docs/INDEX.md) | Doc officielle SML « Development » en local (115 pages Markdown, hors-ligne). |
| [`docs/blender_satisfactory_mob.py`](docs/blender_satisfactory_mob.py) | Générateur Blender d'un quadrupède riggé, prêt à exporter en FBX vers UE5. |
| `docs/plan_*.md` | Plans d'implémentation, un par système. La conception ; l'avancement vit dans les issues GitHub. |
