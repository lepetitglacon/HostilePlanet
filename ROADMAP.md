# ROADMAP — Hostile Planet

Découpage du développement en versions jouables.
Vision gameplay → [README.md](README.md) · Environnement et boucle de dev → [DEV.md](DEV.md)

> **Le suivi vit dans les issues GitHub**, pas dans ce fichier. Chaque version est une **issue
> parent** dont les tâches sont des **sub-issues** : GitHub affiche la progression réelle
> (« 5 of 16 ») sur le parent. Ce document donne le *pourquoi* ; les issues donnent l'*état*.
>
> [v0.1 #1](../../issues/1) · [v0.2 #2](../../issues/2) · [v0.3 #3](../../issues/3) ·
> [v0.4 #4](../../issues/4) · [v0.5 #5](../../issues/5) · [v0.6 #6](../../issues/6) ·
> [v0.7 #7](../../issues/7) · [v1.0 #8](../../issues/8)

---

## Comment lire ce fichier

Chaque version a :

- un **objectif** formulé comme une phrase que le joueur pourrait dire ;
- un **critère de sortie** binaire — c'est fait ou ça ne l'est pas ;
- les **cheats** qui accompagnent la version (cf. « les cheats d'abord », DEV.md) ;
- le **risque principal**, celui qui peut faire déraper la version.

Une version n'est pas terminée tant qu'elle n'est pas *jouable*. Pas « le système de menace
compile », mais « je lance une partie et il se passe quelque chose de nouveau ».

---

## Principes de travail

1. **Code-first.** Règle d'or existante (DEV.md). Rien ne la remet en cause.
2. **Les cheats d'abord.** Chaque système est pilotable à la main avant d'être automatique.
3. **L'état avant le déclencheur.** Une machine doit pouvoir casser et être réparée via commande
   console *avant* qu'une créature ne s'en charge.
4. **Créatures vanilla jusqu'à la v0.5.** Un rôle d'ennemi = des stats et un comportement, pas un
   mesh. Blender est un chantier parallèle, jamais bloquant.
5. **Tout tunable en `UPROPERTY(EditAnywhere)` ou DataAsset.** On ne recompile pas pour changer un
   chiffre. La courbe de difficulté sera retouchée cinquante fois.
6. **Une version = une branche = une release GitHub.** Même sans public, ça force à finir.

---

## Décisions

| Sujet | Décision | Note |
| --- | --- | --- |
| Pente exploration | **Les nids la portent.** Pas de zones de pression environnementale en 1.0. | Partir détruire un nid *est* l'expédition. Un système entier économisé. |
| Menace | **Locale (grille XY) + globale (agrégat).** | La grille est la source, le global en est la somme. Pas deux systèmes. |
| Granularité grille | Cellules de 100 m, colonnes XY avec `minZ`/`maxZ` en attributs. | Pas de grille 3D. |
| Intégrité bâtiments | **Composant sur tous les buildables.** | Ciblage exploration/loot ⇒ bases modestes. L'attachement paresseux n'est utile qu'au-delà de ~20 000 buildables. |
| Sauvegarde | Pool d'intégrité par cellule + liste des IDs **cassés** uniquement. | On stocke l'exception, pas la norme. |
| Meshes custom | **Post-1.0.** | Chantier Blender séparé, jamais sur le chemin critique. |

À trancher plus tard : multijoueur dédié (v0.7), boss (post-1.0), zones de pression (post-1.0).

---

## Où en est le code — et pourquoi ce plan a été révisé

Le développement a **divergé du plan initial**, et le plan a été recalé dessus plutôt que
l'inverse.

Le plan prévoyait : *grille de menace → nids → siège → intégrité*. Le code a fait le **siège
d'abord**, en sautant la grille et les nids. C'est défendable — le siège est la partie la plus
risquée techniquement (IA, pathfinding, réutilisation des actions natives du jeu), et la valider
tôt était le bon réflexe. Mais ça déplace les frontières entre versions.

Ce qui tourne aujourd'hui sur `main` :

| Zone | Ce qui existe |
| --- | --- |
| `Core/` | `UHP_GameWorldModule` (root module SML), `AHP_PingCommand` (`/hp`) |
| `Chat/` | `UHP_ChatDevSubsystem`, `AHP_HistoryCommand` (`/hist`) — outillage dev |
| `Creatures/` | `UHP_CreatureComponent` (rôles `Runner` / `Flyer`), `AHP_SpawnCommand` (`/spawn`) |
| `Threat/` | `AHP_ThreatSubsystem` — menace **globale** persistée, inertie, `ComputeBreakdown()`, `AHP_ThreatCommand` (`/threat`) |
| `Siege/` | `AHP_SiegeSubsystem` (vagues), `UHP_SiegeComponent` (approche → cercle → charge), `UHP_BuildingHealthComponent` (HP + dismantle), `/siege`, `/dmg` |

Les deux manques structurels, dans l'ordre où ils bloquent la suite :

1. **La grille de menace n'existe pas.** `GetThreatAtLocation()` renvoie la valeur globale. Sans
   dimension spatiale, un nid n'a aucun moyen de choisir *où* attaquer → **v0.1**.
2. **Il n'y a pas de nids.** Le siège part de la position du joueur, sur commande. Le moteur est
   écrit ; il lui manque son déclencheur → **v0.2**.

La numérotation des versions est conservée. Seuls les périmètres de la v0.1 et de la v0.2 ont
bougé.

---

## v0.1.0-alpha — « Threat » · [#1](../../issues/1)

> **Objectif** — « Je vois un chiffre monter quand je construis, il dépend de *où* je construis,
> et il est toujours là après un save/load. »

**Critère de sortie** — je construis 20 machines, le HUD de debug affiche la menace globale *et*
celle de ma cellule courante, je sauvegarde, je quitte, je recharge, les deux chiffres sont
identiques.

Le socle global est fait. Cette version ajoute la **dimension spatiale** : `FHP_ThreatCell`,
`UHP_ThreatGrid` (quantification à 100 m), hooks `AddBuildable`/`RemoveBuildable` en remplacement
du re-scan complet, rafraîchissement roulant, menace locale avec flou 3×3, et l'agrégat qui fait
du global la *somme* de la grille plutôt qu'un calcul parallèle.

**Cheats** — `/threat get|set|auto|breakdown` (existants), `/threat grid` (à faire)

**Risque** — se perdre dans l'équilibrage de la formule. Ce n'est pas le moment : n'importe quelle
formule monotone suffit, le tuning arrive en v0.7.

---

## v0.2.0-alpha — « Siège & nids » · [#2](../../issues/2)

> **Objectif** — « Il y a des nids sur la map, ils grossissent, et c'est *eux* qui décident de
> m'attaquer — plus une commande. »

**Critère de sortie** — je trouve un nid, je vois sa jauge de force monter, il envoie tout seul un
groupe de hogs sur ma base, je détruis le nid et la pression locale retombe. Je recharge la
partie : le nid détruit l'est toujours.

Le moteur de siège est écrit. Cette version lui donne son déclencheur : `AHP_Nest` (jauge de
force, faction, territoire), accumulation nourrie par la menace locale, décision d'attaque sur
seuil, `AHP_NestDirector` pour plafonner les attaques concurrentes, et le recâblage de
`AHP_SiegeSubsystem` — origine = le nid, cible = la cellule choisie, effectif = la force dépensée.

**Cheats** — `/nest spawn`, `/nest attack`, `/nest kill`, `/nest list`

**Risque** — le placement procédural. Si ça traîne, place trois nids en dur en DataAsset et
avance ; le procédural est un problème de v0.7.

---

## v0.3.0-alpha — « Harcèlement » · [#3](../../issues/3)

> **Objectif** — « Des créatures ont attaqué mon mineur pendant que j'étais ailleurs, et il est
> cassé — pas rasé. »

**Critère de sortie** — je joue une heure normalement sans taper une seule commande, et je me fais
harceler.

`UHP_BuildingHealthComponent` est aujourd'hui **binaire** : HP pleins → 0 → `Dismantle`. On le
transforme en **intégrité graduelle** (100→50 % = production ralentie, 0 % = arrêt, via un hook sur
`CanProduce` et non `SetIsProductionPaused`, qui écraserait la pause manuelle du joueur). S'y
ajoutent la réparation (outil + kit de maintenance), la priorité de ciblage
générateurs > production > convoyeurs, l'anti-pilotis, et la résolution abstraite hors champ.

C'est la version qui ferme la boucle : menace → nids → attaque → dégâts → réparation.

**Cheats** — `/damage <n>` sur la cellule courante, `/repair all`, `/phase <1-5>`

**Risque** — le passage champ/hors-champ. Teste tôt : attaque déclenchée pendant que tu es à 3 km,
retour, vérification des dégâts.

---

## v0.4.0-alpha — « Défense » · [#4](../../issues/4)

> **Objectif** — « J'ai monté une tourelle, elle consomme des munitions que je produis, et elle
> tue des choses. »

**Critère de sortie** — une chaîne `Iron → Steel → Gun Barrel → Turret` et `Copper → Powder → Ammo`
complète, une tourelle alimentée par convoyeur qui tient une vague seule.

Point d'architecture : **une seule requête spatiale par tick** (`UHP_TargetingSubsystem`) dans
laquelle les tourelles piochent. Vingt tourelles ne doivent pas faire vingt overlaps.

> Une branche `turret` existe en local. Recouper les cartes de la [#4](../../issues/4) avec son
> contenu avant d'attaquer.

**Cheats** — `/give ammo <n>`, `/give turret`

**Risque** — partir dans le mesh et les VFX de tourelle. Interdit-toi Blender jusqu'à ce que le
ciblage soit bon.

---

## v0.5.0-beta — « Guerre » · [#5](../../issues/5)

> **Objectif** — « Les créatures ont changé de tactique et mes tourelles ne suffisent plus. »

Première beta : le mod est complet en boucle, on ajoute de la profondeur. Trois rôles (Scout, Tank,
Flying) paramétrés par DataAsset, factions par biome, résistances par type de dégâts, phases 3-4.

`UHP_CreatureComponent` porte déjà un enum `Runner`/`Flyer` — il faut le faire passer de
« enum + `if` » à « DataAsset » pour ne plus recompiler à chaque équilibrage.

**Cheats** — `/spawn <role> [n]`, `/faction <biome>`

**Risque** — le scope. Dix rôles sont listés au README, trois suffisent pour la 1.0. Les sept
autres sont du contenu post-1.0, pas de la fondation.

---

## v0.6.0-beta — « Polish » · [#6](../../issues/6)

> **Objectif** — « Je comprends ce qui m'arrive sans lire le code. »

UI de menace, alerte d'attaque directionnelle (« secteur nord » → défendre ici ou partir là-bas),
sons, icônes, textes relus, onboarding sans wiki.

---

## v0.7.0-beta — « Équilibrage & robustesse » · [#7](../../issues/7)

> **Objectif** — « Une partie de 40 h ne dérape ni en difficulté ni en performance. »

Profilage (budget cible < 2-3 ms de game thread), plafonds de créatures, passe d'équilibrage
complète, placement procédural des nids s'il a été repoussé, migration de sauvegarde, serveur
dédié Linux, multijoueur 2 joueurs, options exposées, playtest externe.

**Risque** — c'est la version qu'on saute quand on est pressé, et celle qui décide si le mod est
recommandé ou désinstallé.

---

## v1.0.0 — Release · [#8](../../issues/8)

`alpakit-release.sh` produit un `.smod` propre, publication ficsit.app, licence, README à jour,
changelog agrégé depuis les issues fermées.

---

## Post-1.0

Par ordre de valeur décroissante, à reprioriser en fonction des retours :

- Boss et phase Cataclysme
- Rôles restants : Burrower, Acid, EMP, Bomber, Healer, Commander
- Zones de pression environnementale (la pente exploration « pure »)
- Meshes et animations custom via Blender
- Paliers de tourelles supérieurs (laser, missiles, artillerie, railgun)
- Murs, portes, boucliers, radar
- Drones de réparation

---

## Conventions

**Versions** — `MAJEUR.MINEUR.PATCH` + suffixe `-alpha` / `-beta`. Le mineur incrémente à chaque
version de cette roadmap. Le `.uplugin` et le tag git bougent ensemble.
⚠️ `HostilePlanet.uplugin` annonce encore `1.0.0` — à corriger ([#63](../../issues/63)).

**Branches** — `main` toujours packageable. Une branche `feat/v0.2-nests` par version, mergée à la
sortie. Les correctifs vont directement sur `main`.

**Commits** — préfixe par système : `threat:`, `nest:`, `siege:`, `integrity:`, `turret:`,
`build:`, `docs:`. Termine par `Fixes #<n>` pour fermer la carte et faire avancer la barre de
progression de la version.

**Definition of done d'une carte** — le code compile via `alpakit.sh`, le comportement est vérifié
en jeu, le cheat associé existe, et le save/load a été testé si la carte touche à de l'état
persistant.

---

## Board

Les colonnes vivent dans le GitHub Project ; les issues et leurs étiquettes vivent dans le repo.

| Colonne | Contenu |
| --- | --- |
| **Backlog** | Toutes les tâches des versions futures |
| **Version courante** | Uniquement les cartes de la version en cours — rien d'autre |
| **En cours** | **Une seule carte à la fois.** Non négociable en solo. |
| **À tester en jeu** | Compilé, pas encore vérifié manette en main |
| **Fait** | Vérifié en jeu |
| **Bloqué / à creuser** | Questions ouvertes, bugs moteur, trucs à demander sur le Discord modding |

**Étiquettes** — une par système (`threat`, `nest`, `siege`, `integrity`, `turret`, `creature`,
`ui`, `perf`, `build`) plus une par version (`v0.1` … `v1.0`). L'étiquette `blender` marque tout ce
qui nécessite l'éditeur ou un asset : ces cartes se regroupent en sessions dédiées, pour ne pas
payer le coût d'ouverture de l'éditeur dix fois par semaine.

---

## Estimation

En temps libre, en solo, en apprenant UE5 au passage :

| Jalon | Ordre de grandeur |
| --- | --- |
| v0.1 → v0.3 | 3 à 5 mois — la partie lente, tout est nouveau |
| v0.4 → v0.5 | 2 à 3 mois — la vitesse augmente nettement |
| v0.6 → v1.0 | 2 à 3 mois — surtout du polish et du test |

Ces chiffres n'ont de valeur que comme repère de dérive. Si la v0.1 prend six semaines, c'est
normal. Si elle en prend six mois, c'est un signal de scope, pas de compétence.
