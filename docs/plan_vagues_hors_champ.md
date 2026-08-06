# Plan — les vagues qui voyagent hors champ (#50 + #51)

> **Objectif** : une attaque de nid devient un OBJET qui voyage sur la carte, prévient le joueur au
> départ, se résout tout seul si personne n'est là, et se transforme en vraies créatures dès que le
> joueur arrive — de sorte qu'il puisse toujours venir défendre.
> **Statut** : brouillon — non commencé
> **Dernière mise à jour** : 2026-08-07

## Contexte

Aujourd'hui, un nid qui décide d'attaquer appelle `AHP_SiegeSubsystem::LaunchAssault()`, qui fait
apparaître les créatures **immédiatement, autour du nid**. Si le joueur est à 3 km, ces créatures
existent quand même : elles marchent vers une usine que personne ne regarde, avec leur IA, leur
navmesh et leur coût. Et si le world partition décharge la zone, elles disparaissent purement et
simplement — l'attaque n'a jamais eu lieu.

Ce plan remplace ce départ immédiat par une **vague** : un objet qui part du nid, met du temps à
arriver, et ne devient des créatures qu'au moment utile.

Il couvre les cartes [#50](https://github.com/lepetitglacon/HostilePlanet/issues/50) (résolution
abstraite hors champ) et [#51](https://github.com/lepetitglacon/HostilePlanet/issues/51)
(déclenchement par phase + alerte), qui sont **un seul système** : l'alerte n'a de sens que s'il
existe un objet qui commence, dure et se termine, et cet objet est le même que celui qui voyage.

**La contrainte qui structure tout** : la v0.4 est une partie tower defense. Le joueur doit pouvoir
participer à la défense. Une attaque qui se résout d'un coup pendant qu'il est ailleurs viderait
les tourelles de leur sens.

**Hors périmètre** : la composition des vagues par faction (v0.5), le poste de maintenance (#60),
la consommation de munitions des tourelles hors champ (#57 — ce plan pose l'endroit où elle se
branchera, il ne l'implémente pas).

## Ce que fait le jeu (recherche déjà faite, ne pas la refaire)

**Les créatures de Satisfactory ne voyagent jamais hors champ.** `AFGCreatureSpawner` les fait
apparaître quand le joueur entre dans sa `SpawnDistance`, et les **détruit** au-delà de la distance
de despawn (`AFGCreatureSubsystem::DespawnCreaturesInlevel`). Ce qui survit n'est pas la créature
mais une fiche dans `mSpawnData` : tuée ou non, combien de fois, quel jour. Le jeu n'offre donc
aucun précédent pour ce qu'on veut faire.

**Les véhicules, si — par dégradation et non par disparition.** `AFGVehicle` porte `mIsSimulated`
(répliqué **et** `SaveGame`), avec `SetSimulated()` et `UpdateVehicleSimulationState()`, appelée
« quand la significance change ». L'acteur n'est jamais déchargé : il reste et bascule de la
physique Chaos complète à une simulation numérique bon marché. C'est le modèle à copier.

**Le levier UE5** : `bIsSpatiallyLoaded = false` sur l'acteur. Le World Partition cesse alors de le
gérer par cellule et il vit toute la partie. Coût à budgéter : **un acteur permanent par VAGUE** est
négligeable ; un par créature ne le serait pas.

## Décisions

| Décision | Alternative écartée, et pourquoi |
|---|---|
| Un acteur non spatialisé par vague | « Aucun acteur », comme l'écrivait #50 : sans acteur permanent, le World Partition décharge tout et plus rien ne voyage. |
| La résolution abstraite modélise **les deux camps** | De simples jets de dégâts sur les bâtiments : un joueur qui pose dix tourelles et s'éloigne rentrerait avec sa base démolie et ses défenses inutiles. |
| La résolution abstraite **dure** (elle n'est pas instantanée) | Résolution en un coup à l'arrivée : le joueur ne pourrait jamais rentrer en courant pour défendre. |
| L'alerte part **au départ** de la vague | Alerte à l'arrivée : le temps de trajet est précisément le temps de réaction du joueur. |
| Effectif et force portés par la **vague** | Par le mode de résolution : c'est ce qui garantit que les deux chemins consomment la même donnée, et qu'un écart soit un écart de *taux* et non de *nature*. |
| Trajet en ligne droite, sans navmesh | Pathfinding réel sur toute la carte : coûteux, et invisible pour le joueur tant que la vague n'est pas matérialisée. |

## Prérequis

- [x] #43 — l'intégrité vit hors des acteurs chargés (`AHP_IntegritySubsystem`), sans quoi on ne
      peut pas abîmer une usine que personne ne regarde
- [x] #34 — `AHP_NestDirector` arbitre déjà quel nid attaque et quand
- [x] #41/#42 — l'intégrité graduelle et son effet sur la production
- [ ] Worktree monté sur `feat/v0.3-integrity` (vérifier avec `curl -s localhost:7799/api/state`)

## Étapes

### Étape 1 — Créer l'acteur de vague, immobile

Poser `AHP_Wave` (dossier `Waves/`), avec ce qu'une vague sait d'elle-même : nid d'origine, position
de départ, cellule et position visées, effectif restant, force, instant de départ.

Fichiers : `Source/HostilePlanet/Public/Waves/HP_Wave.h` et `Private/Waves/HP_Wave.cpp`.

Dans le constructeur :

```cpp
bIsSpatiallyLoaded = false; // sinon le World Partition la décharge et elle cesse de voyager
PrimaryActorTick.bCanEverTick = false; // un timer à 1 Hz suffit, voir étape 3
```

**Résultat attendu** : le projet compile, aucune vague n'existe encore en jeu.

> ❓ **À confirmer** : `bIsSpatiallyLoaded` est-il modifiable depuis le constructeur d'un acteur
> spawné au runtime, ou seulement sur un acteur placé en éditeur ? Hypothèse retenue : oui depuis le
> constructeur. Si le jeu l'ignore, se rabattre sur
> `SetIsSpatiallyLoaded(false)` avant `FinishSpawning`, et vérifier en jeu (étape 4) qu'une vague
> partie loin du joueur existe toujours quand il revient.

### Étape 2 — Créer le subsystem qui les tient

`AHP_WaveSubsystem` (`AModSubsystem` + `IFGSaveInterface`), sur le patron exact de
`AHP_IntegritySubsystem` : registre des vagues actives, sauvegarde, section HUD.

À enregistrer dans [`HP_GameWorldModule.cpp`](../Source/HostilePlanet/Private/Core/HP_GameWorldModule.cpp)
(`ModSubsystems.Add(...)`).

Il expose :

```cpp
AHP_Wave* LaunchWave(UHP_NestComponent* Nest, const FVector& TargetLocation, int32 Count);
const TArray<AHP_Wave*>& GetActiveWaves() const;
```

**Résultat attendu** : `/hud` affiche une section « waves 0 ».

### Étape 3 — Faire voyager la vague

Un timer à 1 Hz sur le subsystem (et non un tick par vague) avance chaque vague en ligne droite vers
sa cible, à `WaveSpeed` (défaut : 300 cm/s, soit ~11 km/h — une marche de créature soutenue).

Le tourniquet est déjà le patron du mod : voir `AHP_NestDirector::AccumulateTick`.

**Résultat attendu** : `/wave list` (étape 8) montre la distance restante qui décroît.

> 💡 La vitesse est **le curseur de difficulté de tout le système** : c'est elle qui décide combien
> de temps le joueur a pour rentrer. Trop rapide, l'alerte est décorative ; trop lente, il rentre
> toujours à temps et le hors-champ ne sert à rien. La rendre `EditAnywhere` et la régler en jeu.

### Étape 4 — Matérialiser la vague quand le joueur est proche

À chaque tour de timer, si un joueur est à moins de `MaterializeDistance` (défaut 15 000 cm) de la
vague **ou** de sa cible, la vague se dissout : elle appelle
`AHP_SiegeSubsystem::LaunchAssault(PositionVague, PositionCible, EffectifRestant)` et se détruit.

C'est le siège actuel, inchangé — d'où l'importance que l'effectif soit porté par la vague.

**Résultat attendu** : `/wave spawn` puis courir vers la vague fait apparaître les créatures devant
soi, en marche vers la base.

### Étape 5 — Résoudre l'assaut à distance, dans le temps

Si personne n'est à portée quand la vague atteint sa cible, elle passe en `Resolving` et, à chaque
tour de timer, échange des coups avec la cellule :

1. les **défenses** de la cellule retirent de l'effectif à la vague (à ce stade : zéro défense —
   c'est ici que #57 branchera les tourelles) ;
2. la vague retire de l'intégrité aux bâtiments de la cellule, via
   `UHP_BuildingHealthComponent::FindOrAdd(...)->ApplyDamage(...)`, en respectant la priorité de
   cible de #47 (production d'abord, jamais les convoyeurs ni le HUB).

La vague ne se consume pas d'un coup : elle reste `Resolving` tant qu'il lui reste de l'effectif et
quelque chose à casser. Le joueur qui rentre en cours de route déclenche l'étape 4 et trouve les
créatures restantes sur place.

**Résultat attendu** : `/wave spawn` en restant loin, puis retour : les bâtiments visés sont abîmés,
et l'assaut est encore en cours si on rentre assez vite.

> ⚠️ **Le vrai risque de tout le plan**, signalé par #50 : une divergence entre ce que fait une
> vague matérialisée et une vague abstraite se paierait pendant toute la vie du mod. Régler les deux
> taux ensemble et les comparer explicitement (étape 9).

### Étape 6 — Terminer une vague, dans les trois cas

Une vague se termine quand :

- **toutes ses créatures matérialisées sont mortes** — le subsystem doit donc suivre les créatures
  qu'il a fait naître (le `AHP_SiegeSubsystem` sait déjà lesquelles il a spawnées) ;
- **son effectif abstrait tombe à zéro** — repoussée par les défenses ;
- **il n'y a plus rien à casser** dans la cellule visée.

Les trois doivent être distinguables : l'alerte de l'étape 7 ne dit pas la même chose selon le cas.

**Résultat attendu** : après avoir tué la dernière créature, `/wave list` est vide.

### Étape 7 — Afficher l'alerte

Message à l'écran dès le **départ** de la vague :

> ⚠ Alerte : résistance planétaire forte détectée — <direction>, <effectif> créatures

Il reste affiché toute la durée de la vague, avec l'effectif restant, et se termine différemment
selon l'issue : « repoussée » si les défenses ont gagné, disparition simple si le joueur a tué la
dernière créature.

Commencer par la section `/hud` (le fournisseur existe déjà,
[`HP_DebugHud.h`](../Source/HostilePlanet/Public/Debug/HP_DebugHud.h)), qui ne demande aucun asset.
Le vrai widget est un passage éditeur — à traiter séparément, avec une recette pas-à-pas.

> 💡 Sans la **direction ou la région visée**, l'alerte dit « quelque part, quelque chose » : elle
> devient inexploitable et donc décorative.

### Étape 8 — Écrire les cheats

Sur le patron de `/nest` :

- `/wave spawn [n]` — lance une vague depuis le nid le plus proche vers le joueur
- `/wave list` — vagues actives : origine, cible, distance restante, effectif, état
- `/wave speed <n>` — règle la vitesse en jeu, pour trouver le bon temps de réaction
- `/wave kill` — termine toutes les vagues

Sans eux, chaque essai demande d'attendre qu'un nid décide d'attaquer.

**Résultat attendu** : `/wave spawn 6` puis `/wave list` affiche une ligne.

### Étape 9 — Comparer les deux modes et régler

Le test qui compte, et la raison d'être de l'étape 8 :

1. `/wave spawn 6` en restant sur place → compter les dégâts subis par la base ;
2. `/repair cheat all`, puis `/wave spawn 6` en s'éloignant de 3 km → revenir, comparer.

Les deux doivent produire des dégâts **du même ordre**. Un écart de taux se règle ; un écart de
nature (un mode qui casse des convoyeurs, l'autre non) est un bug de conception à corriger avant
d'aller plus loin.

### Étape 10 — Brancher sur le déclenchement automatique

Remplacer l'appel direct du `AHP_NestDirector` à `LaunchAssault` par `LaunchWave`, et n'autoriser
les vagues qu'à partir de la phase 2 du Space Elevator (la phase se lit déjà :
`AHP_NestDirector::GetGamePhaseIndex()`).

C'est ce qui ferme le critère de sortie de la v0.3 : *une heure de jeu sans taper une commande, et
on se fait harceler*.

## Vérification finale

- [ ] Une vague part d'un nid sans commande, en phase 2
- [ ] L'alerte apparaît au départ, avec une direction exploitable
- [ ] En restant loin : la base est abîmée à distance, l'alerte se termine
- [ ] En rentrant en courant : on trouve les créatures encore en train d'attaquer
- [ ] Les dégâts des deux modes sont du même ordre (étape 9)
- [ ] Une vague survit à un aller-retour hors de sa cellule (elle n'est pas déchargée)
- [ ] Une vague survit à une sauvegarde/rechargement
- [ ] Tuer la dernière créature termine l'alerte

## Pièges & précisions

- Si **la vague disparaît quand le joueur s'éloigne** → `bIsSpatiallyLoaded` n'a pas pris → le
  positionner avant `FinishSpawning`, ou utiliser `SetIsSpatiallyLoaded(false)`.
- Si **les créatures apparaissent dans le vide ou sous le sol** à la matérialisation → le spawn du
  siège projette déjà sur le navmesh ; vérifier que la position de la vague, qui n'a jamais suivi le
  terrain, est projetée avant d'être utilisée comme origine.
- Si **une vague reste bloquée en `Resolving` pour toujours** → plus rien à casser dans la cellule
  mais aucune condition de fin ne s'applique → l'étape 6 doit couvrir les trois cas, y compris
  « cellule vide ».
- ⚠️ **Ne jamais sauvegarder un pointeur d'acteur de vague dans un `UPROPERTY(SaveGame)` sans clé de
  repli** : c'est exactement le piège rencontré en #38 et #43. Sauvegarder les données de la vague
  (positions, effectif), pas l'acteur — il se recrée au chargement.

## Références

- [`HP_NestDirector.h`](../Source/HostilePlanet/Public/Nests/HP_NestDirector.h) — arbitrage des
  assauts, tourniquet, lecture de la phase, patron de la sauvegarde par table
- [`HP_SiegeSubsystem.h`](../Source/HostilePlanet/Public/Siege/HP_SiegeSubsystem.h) —
  `LaunchAssault(Origin, Target, Count)`, le point de bascule de l'étape 4
- [`HP_IntegritySubsystem.h`](../Source/HostilePlanet/Public/Integrity/HP_IntegritySubsystem.h) —
  l'état hors acteur qui rend la résolution abstraite possible
- [`HP_SiegeComponent.h`](../Source/HostilePlanet/Public/Siege/HP_SiegeComponent.h) —
  `GetTargetPriority()` (#47), à réutiliser tel quel dans la résolution abstraite
- Cartes : [#50](https://github.com/lepetitglacon/HostilePlanet/issues/50),
  [#51](https://github.com/lepetitglacon/HostilePlanet/issues/51),
  [#57](https://github.com/lepetitglacon/HostilePlanet/issues/57) (munitions hors champ, v0.4)

## Journal

- 2026-08-07 — création, après la discussion sur la participation du joueur à la défense
