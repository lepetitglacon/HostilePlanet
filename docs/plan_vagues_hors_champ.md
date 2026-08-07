# Plan — les vagues qui voyagent hors champ (#50 + #51)

> **Objectif** : une attaque de nid devient un OBJET qui voyage sur la carte, prévient le joueur au
> départ, se résout tout seul si personne n'est là, et se transforme en vraies créatures dès que le
> joueur arrive — de sorte qu'il puisse toujours venir défendre.
> **Statut** : code écrit et compilé en Ship (étapes 1-8 et 10) — reste à valider en jeu (étape 9
> et vérification finale)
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
(répliqué **et** `SaveGame`), avec `SetSimulated()`, `UpdateVehicleSimulationState()` et un hook
`OnIsSimulatedChanged()` fait pour être surchargé. L'acteur n'est jamais déchargé : il bascule de la
physique Chaos complète à une simulation numérique bon marché.

**Mais ce modèle N'EST PAS transposable aux créatures, seulement sa forme.** Vérifié dans les
headers : il n'existe **aucun** équivalent créature — pas de `mIsSimulated`, pas de mode allégé, et
`AFGCharacterBase` n'implémente même pas `IFGSignificanceInterface`. Reconstruire un mode simulé par
créature ferait d'ailleurs deux fois le même travail : c'est la VAGUE qui joue déjà ce rôle, un cran
au-dessus, en remplaçant six créatures par quelques nombres quand personne ne regarde.

**Ce qui existe côté créature, c'est la persistance — et il faut la demander.** `AFGCreature` traite
une créature sans `AFGCreatureSpawner` comme un ORPHELIN et arme un timer pour la tuer
(`mKillOrphanHandle`, commenté « used for killing orphan creatures ( orphan = missing a reference to
a spawner ) »). Toutes les créatures d'assaut du mod sont dans ce cas. Deux leviers publics :
`SetIsPersistent(true)` (le `AFGCreatureSubsystem` tient une liste séparée
`mAllPersistentCreatures`, plus une `mPersistentCreaturesPendingReactivation` commentée « waiting
for level streaming ») et `ClearKillOrphanTimer()`. Voir
[`Creatures/HP_Creature.h`](../Source/HostilePlanet/Public/Creatures/HP_Creature.h).

> ⚠️ Les stubs SML de ces fonctions ont des corps **vides** : tout ceci est déduit de signatures et
> de commentaires de headers, jamais de comportement observé. On ne sait notamment pas *quand* le
> timer d'orphelin s'arme — d'où une ré-assertion périodique plutôt qu'un unique appel au spawn.

**Le levier UE5 : il n'y en a pas besoin — un acteur spawné au runtime survit déjà.** C'est le
point le plus important du plan, et il est contre-intuitif. `bIsSpatiallyLoaded` est une propriété
**éditeur/cook uniquement** : elle est déclarée sous `#if WITH_EDITORONLY_DATA`
(`UnrealEngine/Engine/Source/Runtime/Engine/Classes/GameFramework/Actor.h`, bloc 1239-1316,
déclaration l.1307), et ses accesseurs `GetIsSpatiallyLoaded()` / `SetIsSpatiallyLoaded()` sous
`#if WITH_EDITOR`. **Elle n'existe pas en Shipping** — la référencer ne compilerait même pas dans le
build qu'on livre. Le jeu lui-même le confirme : `AFGResourceNodeBase` la met à `false`, mais entre
`#if WITH_EDITOR` (`SatisfactoryModLoader/Source/FactoryGame/Private/Resources/FGResourceNodeBase.cpp:37-39`).

Ce que ce drapeau décide, c'est l'affectation d'un acteur **placé dans le niveau** à une cellule de
streaming, au moment du cook. Il ne dit rien des acteurs créés en cours de partie. Or, en build
cooké, `UWorld::SpawnActor` sans `OverrideLevel` ni `Owner` place l'acteur dans le **PersistentLevel**
(`LevelActor.cpp:460-465`), et le World Partition ne décharge **que** via un `ULevelStreaming`, dont
le PersistentLevel n'a jamais (`WorldPartitionRuntimeLevelStreamingCell.cpp:710-729`, et
`LevelStreaming.cpp:1350` qui exclut explicitement le persistent level).

Une vague spawnée normalement vit donc toute la partie, sans rien demander. Coût à budgéter : **un
acteur permanent par VAGUE** est négligeable ; un par créature ne le serait pas.

> ⚠️ **Le vrai piège est ailleurs** : ce qui décide du niveau d'accueil, c'est `OverrideLevel` **et
> `Owner`** (`LevelActor.cpp:534-537` — un `Owner` transmet son niveau). Donner le nid comme `Owner`
> de la vague — le réflexe naturel, « la vague appartient au nid » — la ferait naître dans le package
> de la cellule du nid, et elle serait détruite avec elle. **La vague ne doit avoir ni `Owner` ni
> `OverrideLevel`** ; le lien vers le nid se porte en donnée, pas en propriété d'acteur.

## Décisions

| Décision | Alternative écartée, et pourquoi |
|---|---|
| Un acteur par vague, spawné sans `Owner` ni `OverrideLevel` | « Aucun acteur », comme l'écrivait #50 : sans acteur permanent, il ne reste rien pour porter le trajet, l'effectif et l'alerte. Écarté aussi : `bIsSpatiallyLoaded = false`, qui n'existe pas en Shipping (voir plus haut) — l'acteur survit déjà par le PersistentLevel. |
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
- [x] Worktree monté sur `feat/v0.3-integrity` (vérifié le 2026-08-07 : `integrity-v03` est `mounted`)

## Étapes

### Étape 1 — Créer l'acteur de vague, immobile

Poser `AHP_Wave` (dossier `Waves/`), avec ce qu'une vague sait d'elle-même : nid d'origine, position
de départ, cellule et position visées, effectif restant, force, instant de départ.

Fichiers : `Source/HostilePlanet/Public/Waves/HP_Wave.h` et `Private/Waves/HP_Wave.cpp`.

Dans le constructeur, il n'y a **rien à faire pour la survie** (voir « Ce que fait le jeu »), mais il
y a une chose sans laquelle la vague n'a pas de position du tout :

```cpp
RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("WaveRoot"));
PrimaryActorTick.bCanEverTick = false; // un timer à 1 Hz sur le subsystem suffit, voir étape 3
SetActorEnableCollision(false);        // ni visible, ni touchable, ni un obstacle
SetHidden(true);
```

> ⚠️ **Le composant racine n'est pas optionnel, même pour un acteur invisible.** C'est le piège le
> plus coûteux rencontré sur ce plan, parce qu'il est totalement muet. `SetActorLocation()` délègue
> au `RootComponent` : sans lui elle ne fait **rien** et renvoie `false` (qu'on ne lit pas), et
> `GetActorLocation()` renvoie `FVector::ZeroVector`. Une vague sans racine reste donc à l'origine
> du monde pour toujours — elle n'avance jamais, sa « distance restante » est en fait sa distance à
> (0,0,0), et elle se matérialise là-bas, à l'autre bout de la carte.
>
> On croit pouvoir s'en passer justement parce qu'on ne veut ni mesh ni collision. Mais la position
> est portée par un composant, pas par l'acteur. `LaunchWaveFrom` vérifie donc après le spawn que la
> vague a bien pris la position demandée, et hurle dans le log sinon.

Autorité uniquement, comme les nids et le siège : pas de réplication. Une vague n'est qu'une
position et des nombres, et tout ce qui la lit (HUD, cheats) tourne côté serveur.

Le nid d'origine se garde en **donnée** (`TWeakObjectPtr<UHP_NestComponent>` + la position de départ,
qui reste valable même si le nid est déchargé) — surtout pas comme `Owner`.

Le spawn, à l'étape 2, doit rester nu — pas de `SpawnParams.Owner`, pas de `OverrideLevel` :

```cpp
FActorSpawnParameters SpawnParams;
SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
AHP_Wave* Wave = World->SpawnActor<AHP_Wave>(AHP_Wave::StaticClass(), StartLocation, FRotator::ZeroRotator, SpawnParams);
```

C'est déjà exactement ce que fait le siège pour ses créatures
([`HP_SiegeSubsystem.cpp:283`](../Source/HostilePlanet/Private/Siege/HP_SiegeSubsystem.cpp)) : rien
de nouveau à inventer.

**Résultat attendu** : le projet compile **en Ship** (c'est le build qui compte : une propriété
éditeur-seulement passerait le build éditeur et casserait ici). Aucune vague n'existe encore en jeu.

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

**Trois seuils distincts, et surtout pas un seul.** Les confondre est l'erreur qui a coûté le plus de
temps sur ce plan.

| Seuil | Valeur | Mesuré depuis | Rôle |
|---|---|---|---|
| **`MaterializeStandoff`** — approche finale | 8 000 cm (80 m) | **la cible** | chemin **normal** : les créatures naissent ici et finissent **à pied** |
| `ArrivalRadius` — la vague est au centre du chunk | 2 000 cm (20 m) | la cible | bascule en résolution abstraite, si personne n'est là |
| `MaterializeDistance` — interception | 15 000 cm (150 m) | **la vague** | cas secondaire, conditionné (voir plus bas) |

> ⚠️ **Ne pas faire naître les créatures au centre du chunk.** C'est la différence entre une attaque
> et une apparition : au centre, elles se matérialisent au milieu de l'usine, sans approche, sans
> direction, sans rien à voir venir — le joueur subit une téléportation. À 80 m, la marche
> d'approche se voit, se contre, et raconte d'où vient l'attaque, ce que le trajet hors champ a mis
> des minutes à établir. `MaterializeStandoff` se mesure depuis **la cible** et jamais depuis le
> joueur : l'apparition doit se produire au même endroit quel que soit l'endroit d'où on regarde,
> sinon elle est irrégulière et impossible à équilibrer.

À l'arrivée, la vague appelle
`AHP_SiegeSubsystem::LaunchAssault(PositionVagueAuSol, PositionCible, EffectifRestant)` et passe en
`Materialized` — si quelqu'un est là pour la voir. Sinon elle passe en `Resolving` (étape 5).

C'est le siège actuel, inchangé — d'où l'importance que l'effectif soit porté par la vague.

> ⚠️ **L'interception ne se déclenche QUE si le joueur est plus près de la vague que ne l'est sa
> cible.** Sans cette seconde moitié de condition, le système ne fonctionne pas du tout : la cible
> d'une vague est le chunk le plus chargé en menace, c'est-à-dire la BASE du joueur, c'est-à-dire là
> où il se tient la plupart du temps. Il est donc en permanence « à moins de 150 m de la vague qui
> approche », et **toute vague se matérialise 150 m avant d'arriver** — jamais sur le chunk visé, qui
> est pourtant le seul endroit où elle a une raison d'être.
>
> Comparer les deux distances sépare proprement les deux situations : à destination elles sont
> égales, donc rien ne se déclenche ; en allant au-devant de la vague on devient strictement plus
> proche.

> ⚠️ **Correction antérieure, conservée ici parce qu'elle se reproduit facilement : PAS « près de la
> vague OU de sa cible ».** Cette formulation, celle de la première rédaction, était vraie dès le
> premier tour de timer et matérialisait la vague **à son point de départ**, à des kilomètres. Les
> créatures naissaient hors de vue et le jeu les effaçait. Symptôme vécu : « arrivée dans ~2000 s »
> annoncé, mais vague déjà résolue et aucune créature visible.

> ⚠️ **Recaler la position au sol avant de spawner.** `AdvanceBy` ne touche qu'à X et Y : la vague
> vole à l'altitude de son départ et n'a jamais suivi le terrain. Après quelques centaines de mètres
> de relief elle peut être 100 m en l'air ou enfouie dans la roche, et les créatures avec elle.
> `ProjectToGround()` fait un trace vertical (±200 m) avant de passer l'origine au siège — même
> patron que `/nest spawn`.

**Résultat attendu** : `/wave spawn` puis courir vers la vague fait apparaître les créatures devant
soi, en marche vers la base.

### Étape 5 — Résoudre l'assaut à distance, dans le temps

Si personne n'est à portée quand la vague atteint sa cible, elle passe en `Resolving` et, à chaque
tour de timer, échange des coups avec la cellule :

1. les **défenses** de la cellule retirent de l'effectif à la vague (à ce stade : zéro défense —
   c'est ici que #57 branchera les tourelles) ;
2. la vague retire de l'intégrité aux bâtiments de la cellule, via
   `UHP_BuildingHealthComponent::FindOrAdd(...)->ApplyDamage(...)`, en respectant la priorité de
   cible de #47 (production d'abord, jamais les convoyeurs ni le HUB). `GetTargetPriority` passe
   `private` → `public` pour ça : réutiliser la fonction et non réécrire un tri « équivalent » est
   ce qui empêche la divergence de NATURE entre les deux modes.

> ⚠️ **Ce que la cellule visée sait d'elle-même, et ce qu'elle oublie.** `FHP_ThreatCell::Buildables`
> est le seul index bâtiment par cellule, et il est en `TWeakObjectPtr`. Le tourniquet de
> `AHP_ThreatSubsystem` remet les agrégats à zéro à chaque passage et ne les réincrémente que depuis
> les pointeurs encore valides, puis `PruneEmptyCells()` supprime la cellule devenue vide. Autrement
> dit : **si les buildables sont déchargés, la cellule disparaît et il n'existe aucun moyen de savoir
> ce qu'elle contenait** — ni dans le mod, ni dans le jeu (`AFGBuildableSubsystem::mBuildables` n'est
> pas `SaveGame` et ne liste que le chargé).
>
> Or rien dans le dépôt ne tranche s'ils sont réellement déchargés. Le mod l'affirme en commentaire
> (`HP_IntegritySubsystem.h`), mais les buildables sont des acteurs **spawnés au runtime** — donc
> dans le PersistentLevel, par le même raisonnement qu'à l'étape 1, donc *jamais* déchargés. Les deux
> lectures s'excluent et seule la partie réelle peut décider.
>
> D'où le compteur `cibles` dans `/wave list` (étape 8), qui rend la question observable au lieu de
> la trancher à l'aveugle : **s'il tombe à 0 dès qu'on s'éloigne**, les buildables sont déchargés et
> la résolution abstraite doit changer de mécanisme (il faudra alors persister l'inventaire des
> cellules, ce qui est un chantier à part). **S'il reste stable**, l'implémentation actuelle est la
> bonne et c'est l'argumentaire de #43 qui est à corriger.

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

> ⚠️ **« Toutes mortes » demande un SURSIS** (`MaterializeGraceSeconds`, 5 s). Le siège fait naître
> ses créatures étalées sur plusieurs frames et rend la main avant d'avoir fini : au tour de timer
> qui suit la matérialisation, il est normal qu'il n'y en ait qu'une poignée — voire zéro si la
> première est morte ou a été effacée entre-temps. Sans sursis, la vague se déclarait **anéantie
> alors que l'assaut n'avait jamais eu lieu**, et disparaissait sans rien signaler.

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

- `/wave spawn [n] [nest|<mètres>]` — lance une vague vers le joueur
- `/wave list` — vagues actives : état, effectif, direction, distance restante, **cibles**
- `/wave speed [n]` — lit ou règle la vitesse en jeu, pour trouver le bon temps de réaction
- `/wave standoff [m]` — distance avant la cible à laquelle les créatures apparaissent (défaut 80 m)
- `/wave kill` — termine toutes les vagues (les créatures déjà nées continuent, voir `/siege`)
- `/wave diag` — **teste toute la chaîne dont dépend la matérialisation**, dans l'ordre où elle peut
  casser : autorité, joueurs localisés, siège présent, classe de créature, puis pour chaque vague sa
  distance au joueur, sa cellule, ses cibles et ses refus. Les lignes fautives sont marquées
  `<-- CAUSE`

- `/wave debug [on|off]` — **calque 3D** : mât vertical de 300 m à la position de la vague, plus le
  **cercle de matérialisation** (rayon `MaterializeDistance`), le trait de trajectoire et un mât vert
  sur la cible. Couleur = état : bleu en route, rouge assaut à distance, orange sur place

> 💡 **Le cercle est le vrai apport du calque.** Une vague est invisible par construction (ni mesh,
> ni collision) : sans lui, « à partir d'où me voit-elle ? » ne se déduit d'aucun affichage — c'est
> pourtant le seul seuil du système qu'on ne peut pas juger sur un nombre. Le mât part du **sol** et
> non de la vague, qui vole à altitude constante et peut se retrouver sous le terrain. Deux cercles,
> un au sol et un à mi-hauteur : de près, le cercle au sol sort du champ de vision.
>
> ⚠️ Comme partout dans le mod : `ULineBatchComponent` et **jamais** `DrawDebugLine`, dont le corps
> entier est derrière `#if !UE_BUILD_SHIPPING` — l'appel compilerait et ne ferait rien.

> 💡 `/wave diag` existe parce qu'une vague qui « arrive et ne spawne rien » peut échouer à cinq
> endroits différents, tous silencieux et tous d'apparence identique en jeu. Les distinguer par
> essais successifs coûte un rebuild chacun ; les tester tous d'un coup coûte une commande.

Sans eux, chaque essai demande d'attendre qu'un nid décide d'attaquer.

> ⚠️ **La distance de départ est FIXE par défaut, pas celle du nid.** Le premier jet partait toujours
> du nid le plus proche : selon l'endroit de la carte, la vague avait 200 m ou 6 km à parcourir, donc
> une minute ou trente-trois minutes de trajet, sans que rien ne l'annonce. Un cheat de test doit
> donner le même résultat à chaque appel, sinon on ne sait plus si c'est le système ou le terrain qui
> a changé. Le nid le plus proche ne donne qu'une **direction** plausible ; `nest` réclame le vrai
> trajet, un nombre donne une distance en mètres.

**Résultat attendu** : `/wave spawn 6` puis `/wave list` affiche une ligne dont la distance décroît.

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

## Où en est le code

Écrit et compilé en Ship, installé dans le jeu. Rien de tout ça n'a encore tourné en partie.

| Fichier | Rôle |
|---|---|
| [`Waves/HP_Wave.h`](../Source/HostilePlanet/Public/Waves/HP_Wave.h) / [`.cpp`](../Source/HostilePlanet/Private/Waves/HP_Wave.cpp) | l'acteur : état, effectif, trajet, suivi de ses créatures |
| [`Waves/HP_WaveSubsystem.h`](../Source/HostilePlanet/Public/Waves/HP_WaveSubsystem.h) / [`.cpp`](../Source/HostilePlanet/Private/Waves/HP_WaveSubsystem.cpp) | tourniquet 1 Hz, matérialisation, résolution abstraite, sauvegarde, section HUD |
| [`Waves/HP_WaveCommand.h`](../Source/HostilePlanet/Public/Waves/HP_WaveCommand.h) / [`.cpp`](../Source/HostilePlanet/Private/Waves/HP_WaveCommand.cpp) | `/wave spawn\|list\|speed\|kill` |

Modifications aux fichiers existants :

- `AHP_SiegeSubsystem::LaunchAssault` prend un rappel `OnSpawned` optionnel — le spawn étant étalé
  sur plusieurs frames, c'est le seul moyen pour la vague de savoir quelles créatures sont les
  siennes. Une `TFunction` et pas un pointeur : le siège n'a aucune raison de connaître les vagues.
- `UHP_SiegeComponent::GetTargetPriority` passe `public` (étape 5).
- `UHP_NestComponent::TryLaunchAssault` appelle `LaunchWave` au lieu de `LaunchAssault`.
- `AHP_NestDirector::Arbitrate` refuse d'arbitrer sous `MinGamePhaseForWaves`.
- `UHP_GameWorldModule` enregistre le subsystem et la commande.

## Vérification finale

- [ ] Une vague part d'un nid sans commande, en phase 2
- [ ] L'alerte apparaît au départ, avec une direction exploitable
- [ ] En restant loin : la base est abîmée à distance, l'alerte se termine
- [ ] En rentrant en courant : on trouve les créatures encore en train d'attaquer
- [ ] Les dégâts des deux modes sont du même ordre (étape 9)
- [ ] Une vague survit à un aller-retour hors de sa cellule (elle n'est pas déchargée)
- [ ] Une vague survit à une sauvegarde/rechargement
- [ ] Tuer la dernière créature termine l'alerte
- [ ] **`/wave list` affiche un nombre de `cibles` non nul quand le joueur est loin** — c'est ce qui
      décide si la résolution abstraite fonctionne du tout (voir l'avertissement de l'étape 5)

### Recette de test, pas à pas

Chaque étape isole UNE brique. Ne pas enchaîner : si une échoue, les suivantes n'ont pas de sens.

**1. Le HUD répond** — tape `/hud on`. Tu dois voir une ligne **`vagues 0`**.
Si elle manque : le subsystem n'est pas enregistré, rien d'autre ne marchera.

**1 bis. Allume le calque** — `/wave debug on`. Rien ne s'affiche tant qu'aucune vague n'existe,
c'est normal. Garde-le allumé pour toute la suite : c'est lui qui rend le reste lisible.

**2. Une vague part et VOYAGE** — place-toi près de ta base, puis :

```bash
/wave spawn 6 300
```

Le `300` est une distance **en mètres** : la vague part de 300 m, donc ~100 s de trajet à la vitesse
par défaut. Le chat doit répondre `part de 300 m ... arrivee dans ~100 s`, et le HUD afficher une
ligne `! resistance planetaire — <direction>, 6 creatures (en route)`.

**3. Elle avance vraiment** — refais `/wave list` deux fois à quelques secondes d'intervalle. La
distance restante doit **décroître**. Si elle ne bouge pas, le tourniquet ne tourne pas.

**4. Elle se matérialise** — accélère plutôt que d'attendre :

```bash
/wave speed 2000
```

Elle parcourt alors 20 m/s. Regarde dans la **direction annoncée** : les créatures doivent apparaître
à ~150 m de toi (`MaterializeDistance`), puis marcher sur ta base. `/wave list` passe à `sur place`.

> 💡 Si tu ne vois rien apparaître, cherche `vague materialisee` dans `FactoryGame.log` : la ligne
> donne les coordonnées exactes du spawn. Elle distingue « la vague ne s'est jamais matérialisée »
> de « elle l'a fait, mais ailleurs que là où tu regardes ».

**5. La résolution hors champ** — c'est le test de l'étape 9, et il demande de s'éloigner :

```bash
/repair cheat all
/wave spawn 6 3000
```

Pars aussitôt à l'opposé, à plus de 150 m de la vague ET de ta base. La vague doit arriver seule,
passer en `assaut a distance`, et abîmer tes machines. Reviens : compare les dégâts avec ceux du
test n°4. **Regarde surtout la colonne `cibles`** — voir l'avertissement de l'étape 5.

## Pièges & précisions

- Si **la vague disparaît quand le joueur s'éloigne** → elle n'est pas dans le PersistentLevel →
  le spawn lui a donné un `Owner` (ou un `OverrideLevel`) situé dans une cellule de streaming, et
  elle a été détruite avec la cellule → retirer `SpawnParams.Owner`, garder le lien vers le nid en
  donnée. Ne **pas** chercher à corriger avec `bIsSpatiallyLoaded` / `SetIsSpatiallyLoaded()` :
  ces symboles n'existent pas en Shipping.
- Si **le code compile en Build (éditeur) mais pas en Ship** → une propriété ou un appel
  `WITH_EDITOR` / `WITH_EDITORONLY_DATA` s'est glissé dans le code → c'est le Ship qui fait foi,
  pas le build éditeur.
- Si **la vague arrive, ne spawne rien et se termine aussitôt** → lancer `/wave diag`, qui teste les
  cinq maillons d'un coup. Les deux causes déjà rencontrées :
  - **aucun joueur localisé** → `APlayerController::GetPawn()` renvoie null dans plusieurs états de
    Satisfactory (mort, véhicule, transition de possession) → `GetPlayerLocations()` essaie aussi
    `GetControlledCharacter()` puis `AFGPlayerController::GetPawnLocation()`, comme le reste du mod ;
  - **siège introuvable** → la matérialisation y délègue tout. Ne PAS terminer la vague dans ce cas :
    c'est un défaut d'installation, pas une issue de partie, et l'ancienne version la faisait
    disparaître silencieusement — le système avait l'air de marcher tout en ne faisant rien.
- Si **la vague reste « en route » à côté du joueur sans jamais spawner** → le plafond `MaxAlive` du
  siège est atteint → le compteur `refus` de `/wave diag` monte à chaque tour. `/siege stop` libère.
- ⚠️ Si **le jeu plante au CHARGEMENT d'une sauvegarde**, avec un callstack passant par
  `PostLoadGame_Implementation` → **ne pas se fier au numéro de ligne** (en Shipping l'inlining le
  déplace), mais regarder ce que fait la fonction. `PostLoadGame` s'exécute depuis
  `AFGGameMode::InitGameState()` : **le monde n'a pas commencé à jouer**, les subsystems du jeu ne
  sont pas prêts, les timers non plus. Tout appel d'API de gameplay y est un crash en puissance —
  vécu avec `SetIsPersistent()` (qui diffuse un délégué écouté par `AFGCreatureSubsystem`) et
  `ClearKillOrphanTimer()` (qui va chercher le TimerManager). N'y faire que de la restauration de
  DONNÉES ; le reste attend que la partie tourne.
- Si **la vague n'avance pas du tout**, ou si sa distance restante est un gros nombre constant, ou si
  les créatures apparaissent à l'autre bout de la carte → **l'acteur n'a pas de `RootComponent`** →
  `GetActorLocation()` renvoie (0,0,0) et `SetActorLocation()` ne fait rien, silencieusement. Vérifier
  la ligne `composant racine manquant ?` dans `FactoryGame.log` (étape 1).
- Si **les créatures apparaissent dans le vide, sous le sol, ou pas du tout** → la position de la
  vague n'a jamais suivi le terrain → `ProjectToGround()` doit recaler l'origine avant de la passer
  au siège (étape 4).
- Si **la vague est « déjà arrivée » alors que le trajet annoncé durait des minutes** → la condition
  de matérialisation teste la CIBLE en plus de la vague → la cible est là où se tient le joueur, la
  condition est vraie immédiatement → ne tester que la position de la vague (étape 4).
- Si **le trajet dure trente minutes sans prévenir** → `/wave spawn` est parti du vrai nid le plus
  proche → donner une distance explicite (`/wave spawn 6 300`) ; `nest` est l'option, pas le défaut.
- Si **une vague reste bloquée en `Resolving` pour toujours** → plus rien à casser dans la cellule
  mais aucune condition de fin ne s'applique → l'étape 6 doit couvrir les trois cas, y compris
  « cellule vide ».
- ⚠️ **Ne jamais sauvegarder un pointeur d'acteur de vague dans un `UPROPERTY(SaveGame)` sans clé de
  repli** : c'est exactement le piège rencontré en #38 et #43. Sauvegarder les données de la vague
  (positions, effectif), pas l'acteur — il se recrée au chargement.
- Si **une vague se dédouble au rechargement d'une sauvegarde** → une vague *matérialisée* a été
  sauvegardée → ses créatures sont déjà prises en charge par `AHP_SiegeSubsystem` (qui les
  photographie et leur re-attache un composant), la resauvegarder ferait repartir un assaut fantôme
  en double. `PreSaveGame` saute donc les vagues matérialisées.
- Si **une vague reste bloquée à l'arrivée sans jamais se matérialiser** → le plafond `MaxAlive` du
  siège est atteint → c'est voulu : elle réessaie au tour suivant plutôt que de disparaître, sinon
  on perdrait un assaut que le nid a payé. Vérifier avec `/siege debug`.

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
- 2026-08-07 — levée du `❓` de l'étape 1 : `bIsSpatiallyLoaded` est éditeur-seulement et
  n'existe pas en Shipping ; un acteur spawné au runtime survit déjà via le PersistentLevel. Le
  risque réel (`Owner`/`OverrideLevel` qui rattache la vague à une cellule) remplace l'ancien dans
  « Ce que fait le jeu », l'étape 1, les Décisions et les Pièges. Prérequis worktree coché.
- 2026-08-07 — étapes 1-8 et 10 écrites et compilées en Ship. Deux découvertes en cours de route :
  (1) la grille de menace **purge** une cellule dont les buildables sont déchargés, donc la
  résolution abstraite n'a aucun repli si les bâtiments disparaissent — d'où le compteur `cibles`
  ajouté à `/wave list` et l'avertissement de l'étape 5 ; (2) rien dans le dépôt ne prouve que les
  `AFGBuildable` soient réellement déchargés, et le raisonnement de l'étape 1 suggère le contraire.
  Étape 9 et vérification finale : en jeu, non commencées.
- 2026-08-07 — **premier essai en jeu, deux bugs corrigés.** (1) La matérialisation testait « près de
  la vague OU de sa cible » : la cible étant là où se tient le joueur, toute vague se matérialisait
  au premier tour de timer, à son point de départ — trajet annoncé mais jamais parcouru, créatures
  nées hors de vue. La clause est retirée de l'étape 4 et du code. (2) La position de la vague
  n'était pas recalée au sol avant le spawn (piège déjà listé, jamais implémenté) : ajout de
  `ProjectToGround()`. Au passage, `/wave spawn` prend une distance explicite en mètres et ne part
  plus du nid le plus proche par défaut, qui rendait le trajet imprévisible. Recette de test
  détaillée ajoutée.
- 2026-08-07 — **la vraie cause des deux symptômes ci-dessus : `AHP_Wave` n'avait pas de
  `RootComponent`.** Sans lui, `SetActorLocation()` ne fait rien et `GetActorLocation()` renvoie
  (0,0,0) : la vague restait à l'origine du monde, ne bougeait jamais, et se matérialisait là-bas.
  Les « 2000 s » annoncées étaient la distance du joueur à (0,0,0), pas celle d'un nid. Ajout du
  composant racine (étape 1) et d'une vérification post-spawn qui log une erreur si la position
  demandée n'a pas été prise. Les deux corrections précédentes restent valables et nécessaires,
  mais elles portaient sur des défauts secondaires.
- 2026-08-07 — la vague voyage désormais, mais arrive sans rien faire naître. Deux durcissements
  plutôt qu'un pari sur la cause : (1) `IsPlayerNear` ne dépendait que de `GetPawn()`, qui renvoie
  null dans plusieurs états de Satisfactory — passage par `GetControlledCharacter()` puis
  `GetPawnLocation()`, comme le reste du mod ; (2) un siège introuvable **terminait** la vague en
  silence, elle se contente maintenant de journaliser et de réessayer, et les refus de plafond sont
  comptés. Ajout de `/wave diag`, qui teste les cinq maillons d'un coup au lieu d'un rebuild par
  hypothèse.
- 2026-08-07 — ajout du calque 3D `/wave debug`. Une vague n'a ni mesh ni collision : sa position et
  surtout son **seuil de matérialisation** n'étaient visibles nulle part, ce qui rendait tout
  diagnostic indirect. Mât de 300 m depuis le sol, deux cercles au rayon `MaterializeDistance`,
  trajectoire et cible.
- 2026-08-07 — **le calque a immédiatement montré deux défauts de conception.** (1) Un seul seuil
  servait à la fois d'« arrivée » et d'« interception » : comme la cible d'une vague est la base du
  joueur, l'interception gagnait toujours et aucune vague n'atteignait jamais son chunk. Séparation
  en `ArrivalRadius` (20 m, centre à centre, chemin normal) et `MaterializeDistance` (150 m,
  interception, conditionnée à « le joueur est plus près de la vague que ne l'est sa cible »).
  (2) Une vague matérialisée pouvait se déclarer anéantie au tour suivant, avant même que le siège
  ait fini de faire naître ses créatures — ajout de `MaterializeGraceSeconds`. Le calque distingue
  maintenant les deux seuils (vert = arrivée + contour du chunk, gris = interception).
- 2026-08-07 — les créatures naissaient au centre du chunk, donc au milieu de l'usine : une
  apparition, pas un assaut. Ajout de `MaterializeStandoff` (80 m avant la cible, mesuré depuis
  elle) pour qu'elles finissent **à pied**, avec `/wave standoff` et un cercle orange sur le calque.
- 2026-08-07 — persistance des créatures. Recherche dans les headers du jeu : le modèle véhicule
  (`mIsSimulated`) **n'a aucun équivalent créature**, mais `AFGCreature` tue les ORPHELINES (celles
  sans `AFGCreatureSpawner` — c'est-à-dire toutes les nôtres). Ajout de
  `AHP_Creature::EnsurePersistent()` (`SetIsPersistent(true)` + `ClearKillOrphanTimer()`), appelée au
  spawn, à la restauration de sauvegarde, et **ré-assertée** dans la boucle du `UHP_SiegeComponent`
  puisqu'on ignore quand le jeu arme le timer. La classe `AHP_Creature` existe pour les créatures
  custom à venir ; le traitement est statique parce qu'on spawne des `Char_Hog_C`, un Blueprint du
  jeu qu'on ne peut pas reparenter.
- 2026-08-07 — **la persistance appelée depuis `PostLoadGame` faisait planter le chargement de toute
  sauvegarde** contenant des créatures de siège. `PostLoadGame` tourne dans
  `AFGGameMode::InitGameState()`, avant que le monde ait commencé à jouer : `SetIsPersistent()` y
  diffuse un délégué vers un subsystem pas encore prêt, et `ClearKillOrphanTimer()` cherche un
  TimerManager inexistant. Appel retiré, et `EnsurePersistent()` refuse désormais de rien faire tant
  que `World->HasBegunPlay()` est faux. La ré-assertion périodique dans `UHP_SiegeComponent` couvre
  le cas — c'était déjà sa raison d'être.
