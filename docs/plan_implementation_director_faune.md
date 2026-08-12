# Plan d'implémentation — le director de faune

> **Objectif** : le mod HostilePlanet devient la seule autorité sur les créatures hostiles —
> il les stocke en RAM, les déplace en groupes, et ne crée de vrais acteurs que près du joueur.
> **Statut** : validé — prêt à exécuter
> **Dernière mise à jour** : 2026-08-07

> ⚠️ **Ce document est un plan d'EXÉCUTION, autoportant.** Il est destiné à être suivi sans accès
> à la conversation qui l'a produit. La source de vérité des *décisions* reste le suivi GitHub
> (épic [#67](https://github.com/lepetitglacon/HostilePlanet/issues/67), architecture
> [#71](https://github.com/lepetitglacon/HostilePlanet/issues/71)) ; ce fichier en est la traduction
> en étapes de code. En cas de contradiction, GitHub gagne.

## Contexte

Le mod ajoute une menace organisée à Satisfactory : des nids envoient des vagues de créatures
attaquer l'usine du joueur. Trois autorités décident aujourd'hui de l'existence d'une créature sans
se parler — `AFGCreatureSpawner` (le jeu), `AHP_SiegeSubsystem`, `AHP_WaveSubsystem`. On les remplace
par un **director unique**.

**Déjà fait, ne pas refaire** : la coupure du spawn vanilla fonctionne en jeu (hooks annulants sur
`AFGCreatureSpawner::SpawnCreatures` et `SpawnSingleCreature`), l'inventaire des spawners, les cheats
`/fauna`, et l'outillage de benchmark. Tout est dans
[`Source/HostilePlanet/*/Fauna/`](../Source/HostilePlanet/Public/Fauna/).

**Hors périmètre** : les créatures custom (v0.5), la composition des vagues par faction, le
multijoueur.

### Le chiffre qui commande toute l'architecture

Mesuré en jeu (rapport : [#70](https://github.com/lepetitglacon/HostilePlanet/issues/70)) :

| Forme d'une créature | ms de temps de frame, par créature | Budget confortable |
|---|---|---|
| vanilla complète | 0,232 | ~70 |
| **sans `AFGCreatureController`** (animée, mobile) | 0,006–0,014 | **~300** |
| sans controller **ni animation** (mesh dessiné) | 0,0035 | **~1500–2000** |

**Ce qui coûte, c'est le controller (87 % du budget), pas l'animation ni le rendu.**

Deux conséquences qui structurent tout le reste :

1. **Le mod ne crée JAMAIS de `AFGCreatureController`** — et doit donc piloter les déplacements
   lui-même. Ce n'est pas une optimisation, c'est la colonne vertébrale : sans pilotage maison,
   aucune créature du director ne bouge.
2. **Le coût dépend de la DENSITÉ** : à effectif égal, des mobs entassés coûtent le double d'un
   groupe étalé. La règle de séparation des boids est donc une optimisation de premier ordre.

> 💡 Le plafond `mMaxNumCreatures = 20` du jeu **ne s'applique pas** à nos `SpawnActor` : 3000
> créatures coexistent sans suppression. C'était un choix de game design pour le spawner vanilla.

## Prérequis

- [ ] Worktree monté et à jour — vérifier avec `curl -s localhost:7799/api/state | jq`
      (voir [`../../worktree-manager/README.md`](../../worktree-manager/README.md)). Le symlink
      `Mods/HostilePlanet` pointe vers le worktree monté ; ne jamais déduire la branche du chemin.
- [ ] Lire [`../DEV.md`](../DEV.md) — boucle de dev, scripts, dépannage.
- [ ] Lire [`recettes/reference-hierarchie-des-creatures.md`](recettes/reference-hierarchie-des-creatures.md) — hiérarchie des classes de créatures.
      ⚠️ Ce guide est **déduit** des headers, pas observé : il affirme par exemple que `Char_Hog`
      hérite de `AFGEnemy`, ce que le comportement en jeu contredit. Traiter ses affirmations comme
      des hypothèses.

### Conventions du projet, à respecter

- **Préfixe `HP_`** sur tous les types du mod ; classes `AHP_*` (acteurs), `UHP_*` (composants,
  objets), structures `FHP_*`.
- **Includes internes qualifiés** (`bLegacyPublicIncludePaths = false`) :
  `#include "Fauna/HP_FaunaDirector.h"`, jamais `"HP_FaunaDirector.h"`. Les `.generated.h` et les
  includes moteur/FactoryGame restent nus.
- **Commentaires et documentation en français.** Les messages envoyés au chat du jeu sont **sans
  accents** (contrainte d'affichage) ; les commentaires de code, eux, sont accentués normalement.
- **Un commentaire explique POURQUOI**, jamais ce que fait la ligne suivante. Le style du mod
  documente les décisions et les pièges, pas la syntaxe.
- **Pas de Live Coding sur Linux** : tout changement de code demande un Ship puis un redémarrage du
  jeu. Éviter l'éditeur Unreal, réservé aux assets.

## Étapes

### Étape 1 — Poser le modèle de données

Créer [`Source/HostilePlanet/Public/Fauna/HP_MobRecord.h`](../Source/HostilePlanet/Public/Fauna/) :

```cpp
UENUM()
enum class EHP_MobForm : uint8
{
    Numeric,       // aucun acteur — la population qui vit hors de vue
    Visual,        // acteur, mesh dessiné, ni controller ni animation
    Instantiated,  // acteur animé qui combat, toujours sans controller
};

USTRUCT()
struct FHP_MobRecord
{
    GENERATED_BODY()

    UPROPERTY(SaveGame) uint64  Id = 0;             // compteur global du director
    UPROPERTY(SaveGame) uint8   SpeciesIndex = 0;   // index dans la table d'espèces
    UPROPERTY(SaveGame) float   Health = 100.f;
    UPROPERTY(SaveGame) EHP_MobForm Form = EHP_MobForm::Numeric;
    UPROPERTY(SaveGame) FVector FormationOffset = FVector::ZeroVector;
};
```

Puis `HP_CreatureGroup.h` :

```cpp
UENUM()
enum class EHP_GroupRole : uint8 { Resident, Assault };

USTRUCT()
struct FHP_CreatureGroup
{
    GENERATED_BODY()

    UPROPERTY(SaveGame) FName   Key;            // stable : clé du nid, ou "assault_<n>"
    UPROPERTY(SaveGame) EHP_GroupRole Role = EHP_GroupRole::Resident;
    UPROPERTY(SaveGame) FName   AnchorKey;      // le nid, EN DONNÉE — jamais un pointeur
    UPROPERTY(SaveGame) FVector Position = FVector::ZeroVector;
    UPROPERTY(SaveGame) FVector Destination = FVector::ZeroVector;  // Assault seulement
    UPROPERTY(SaveGame) float   Speed = 300.f;
    UPROPERTY(SaveGame) TArray<FHP_MobRecord> Mobs;
};
```

**L'effectif n'est jamais stocké** : c'est `Mobs.Num()`, toujours dérivé. Un compteur séparé
finirait par mentir.

**Résultat attendu** : le projet compile en Ship.

> ⚠️ **L'identité d'un mob est un `uint64`, jamais un pointeur ni un `FGuid`.** Le compteur vit sur
> le director et est sauvegardé. Un pointeur d'acteur en `SaveGame` est le piège déjà payé deux fois
> par ce mod (cartes #38 et #43) : l'acteur n'existe plus au moment de relire.

### Étape 2 — Étendre le director : registre, sauvegarde, peuplement numérique

`AHP_FaunaDirector` existe déjà. Lui ajouter :

- `IFGSaveInterface` (il ne l'implémente pas encore) ;
- `TMap<FName, FHP_CreatureGroup> Groups` en jeu, `UPROPERTY(SaveGame) TArray<FHP_CreatureGroup>
  SavedGroups` aplati dans `PreSaveGame` / relu dans `PostLoadGame` ;
- `uint64 NextMobId` sauvegardé ;
- une table d'espèces (`TArray<TSubclassOf<AFGCreature>>`), résolue **dans le constructeur** ;
- au démarrage, un groupe `Resident` par nid connu, rempli de `FHP_MobRecord` (espèce du spawner
  d'origine, effectif tiré de `AHP_NestDirector::GetTargetPopulation()`, offsets tirés autour de
  l'ancre).

Suivre le patron de [`Nests/HP_NestDirector.h`](../Source/HostilePlanet/Public/Nests/HP_NestDirector.h)
pour la sauvegarde par clé stable et le tourniquet.

**Résultat attendu** : `/fauna list` affiche des centaines de groupes et des milliers de mobs, le
jeu ne rame pas, et la population survit à une sauvegarde/rechargement.

> ⚠️ **`ShouldSave_Implementation()` doit être `const`** — sans quoi la compilation échoue avec un
> message peu parlant.
>
> ⚠️ **`PostLoadGame` s'exécute dans `AFGGameMode::InitGameState()`**, avant que le monde ait
> commencé à jouer. On n'y fait QUE de la restauration de données : aucun timer, aucun spawn, aucune
> API de gameplay. Ce piège a déjà fait planter le chargement de toute sauvegarde du mod.
>
> ⚠️ **`ConstructorHelpers::FClassFinder` uniquement dans un constructeur.** Ailleurs, ça compile et
> ça plante fatalement au chargement.

### Étape 3 — Écrire le pilotage : boids et grille spatiale

Créer `Fauna/HP_FaunaSteering.h|.cpp`. Trois règles classiques — **séparation, alignement,
cohésion** — plus une attraction vers `Destination` pour les groupes `Assault`. Le résultat est une
vitesse appliquée au `CharacterMovementComponent`, qui reste actif et ne calcule aucun chemin.

**Une grille spatiale est obligatoire** pour la recherche de voisinage. Une boucle naïve est en
O(n²) : à 1000 mobs, elle annule tout le gain mesuré.

Cette étape vient AVANT l'instanciation, et ce n'est pas l'ordre intuitif : sans controller, un mob
instancié ne bouge pas du tout, donc l'étape 4 ne serait pas observable sans celle-ci.

**Résultat attendu** : `/fauna bench 300 50 noai` puis une commande de pilotage de test font avancer
le groupe en formation, sans qu'aucun `AFGCreatureController` n'existe.

> 💡 Les boids sont nativement en 3D : les créatures volantes (v0.5) seront gratuites, sans navmesh
> ni navigation à inventer.
>
> 💡 La séparation n'est pas un effet visuel. À effectif égal, des mobs entassés coûtent **le
> double** de mobs étalés — c'est mesuré. Écarter, c'est payer moins.

### Étape 4 — Instancier sous budget, en étalant les spawns

Créer `Fauna/HP_MobComponent.h|.cpp` : un `UActorComponent` minimal portant `uint64 MobId` et
`FName GroupKey`. C'est le lien acteur → record, et il permet de retrouver le record au moment de la
mort ou de la ré-absorption.

Dans le director :

- **la fenêtre se juge au GROUPE** (`InstantiateDistance`), puis on promeut des **mobs un par un**,
  les plus proches du joueur d'abord ;
- **le budget est une enveloppe en millisecondes** (défaut 6 ms, `EditAnywhere`), chaque forme ayant
  un poids issu du tableau de contexte. Une enveloppe unique plutôt que deux plafonds séparés : elle
  dégrade proprement, une grosse horde proche consommant naturellement moins de combattants sans
  règle d'arbitrage à écrire ;
- **priorité** : groupes `Assault` d'abord, puis `Resident` ;
- **file d'étalement** : N spawns par frame, jamais tout d'un coup.

Spawn, exactement :

```cpp
FTransform SpawnTransform(FRotator::ZeroRotator, GroundLocation);
AFGCreature* Creature = World->SpawnActorDeferred<AFGCreature>(
    SpeciesClass, SpawnTransform, nullptr, nullptr,
    ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
Creature->AutoPossessAI = EAutoPossessAI::Disabled;   // AVANT FinishSpawning
Creature->FinishSpawning(SpawnTransform);
```

**Résultat attendu** : marcher vers un nid fait apparaître ses créatures avant de les voir, sans
à-coup de frame, et `/fauna list` montre la répartition des formes.

> ⚠️ **`AutoPossessAI` doit être réglé entre `SpawnActorDeferred` et `FinishSpawning`.** Après un
> `SpawnActor` classique il est trop tard : le controller existe déjà, et c'est lui qui coûte 87 %
> du budget.
>
> ⚠️ **Spawn NU : ni `Owner` ni `OverrideLevel`.** C'est ce qui place l'acteur dans le
> `PersistentLevel` et le fait survivre au world partition. Donner le nid comme `Owner` — le réflexe
> naturel — le ferait naître dans la cellule du nid et mourir avec elle. `bIsSpatiallyLoaded`
> n'existe pas en Shipping et n'est pas la solution.
>
> ⚠️ **1000 spawns dans une même frame figent le jeu ~10 secondes** (mesuré). D'où la file.
>
> ⚠️ **Recaler la position au sol** avant de spawner (trace vertical ±200 m), sinon les créatures
> naissent en l'air ou dans la roche.

### Étape 5 — Ré-absorber, avec hystérésis et promotion à la mort

- **Ré-absorption** : plus aucun joueur à portée depuis `DeinstantiateDelay` → le record est déjà à
  jour (les PV sont synchronisés au fil de l'eau), il suffit de recalculer l'offset et de détruire
  l'acteur. Pas de photographie, rien à reconstruire.
- **Hystérésis au GROUPE** : instancier à `InstantiateDistance`, ne ré-absorber qu'à `×1,3`.
- **Promotion à la mort** : quand un mob instancié meurt, son record est retiré et le director
  promeut le mob numérique suivant du groupe — la pression reste constante, sans rupture visible.

**Résultat attendu** : s'éloigner d'un nid puis revenir rend une population identique, chaque mob
avec ses PV exacts. Tuer une créature d'une grosse vague en fait apparaître une autre.

> ⚠️ **La ré-absorption est OBLIGATOIRE, pas une optimisation.** Le timer d'orphelin du jeu
> (`mKillOrphanHandle`) supprime les créatures sans `AFGCreatureSpawner` en quelques dizaines de
> secondes — **observé en jeu** : un effectif de 1500 est tombé à 1140 tout seul. Sans reprise en
> numérique, toute population fond.
>
> ⚠️ **L'hystérésis se juge au groupe, jamais au mob.** Par mob, chacun clignoterait à son tour à la
> frontière.

### Étape 6 — Ajouter la forme `Visual`

Une fois l'étape 4 en place, la forme `Visual` est **deux drapeaux de plus au moment du spawn** :

```cpp
if (USkeletalMeshComponent* Mesh = Creature->GetMesh())
{
    Mesh->bNoSkeletonUpdate = true;
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    Mesh->SetComponentTickEnabled(false);
}
```

Le mesh reste **dessiné** : on retire l'animation, pas le rendu. Ces créatures se déplacent par les
boids de l'étape 3, exactement comme les `Instantiated`.

**Résultat attendu** : ~1500 mobs visibles qui avancent en formation, à un coût mesurable proche de
zéro.

> 💡 Il n'y a **aucun pipeline de rendu à construire** — ni Vertex Animation Textures, ni Niagara,
> ni MassEntity, ni impostors. C'était la première hypothèse du projet, et la mesure l'a écartée :
> le coût était CPU, pas GPU.
>
> ❓ **À confirmer en jeu** : une créature qui glisse sans animer est-elle acceptable à l'œil, et à
> partir de quelle distance ? Hypothèse retenue : invisible au-delà de ~150 m, choquant en deçà —
> d'où une distance de promotion réglable. C'est un choix esthétique, il se juge en jouant.

### Étape 7 — Faire des vagues le chemin unique et configurable

`AHP_WaveSubsystem` disparaît ; un assaut devient un groupe de rôle `Assault`. Le trajet, les trois
seuils de matérialisation, l'alerte et la résolution abstraite hors champ sont **repris tels quels**
depuis [`Waves/HP_WaveSubsystem.cpp`](../Source/HostilePlanet/Private/Waves/HP_WaveSubsystem.cpp) —
ils sont éprouvés, seul leur propriétaire change.

`AHP_SiegeSubsystem` perd `LaunchAssault`, `StartSiege` et sa persistance : il ne fait plus naître
personne. `/siege n` devient un raccourci qui demande **une vague** au director.

**Résultat attendu** : `grep -r "SpawnActor<A.*Creature" Source/` ne renvoie qu'**un seul** site
d'appel, et `/siege 6` comme `/wave spawn 6 300` passent par le même chemin.

> ⚠️ Ne pas commencer cette étape avant que les vagues aient été **validées en jeu** — voir
> [`plan_vagues_hors_champ.md`](plan_vagues_hors_champ.md). On ne migre pas un système qui n'a pas
> encore prouvé qu'il marche.

### Étape 8 — Découper le composant d'attaque (indépendant)

Extraire `UHP_BuildableAttackComponent` (abstrait) de l'actuel `UHP_SiegeComponent`, et renommer ce
dernier en `UHP_HogLikeBuildableAttackComponent`.

La classe abstraite porte ce qui ne dépend pas de la façon de frapper : choix de la cible, priorité
(`GetTargetPriority`), re-ciblage, application des dégâts, cycle de vie. Les sous-classes ne
définissent que l'approche et la frappe.

Faire **le renommage d'abord** (mécanique, testable immédiatement), **l'extraction ensuite** — sinon
une régression de ciblage serait indistinguable d'une erreur de renommage.

> ⚠️ `GetTargetPriority` doit vivre sur la classe **abstraite** : c'est ce qui garantit qu'une
> attaque en champ et une résolution abstraite hors champ visent les mêmes bâtiments.

> ✅ **2026-08-08 — LES 8 ÉTAPES SONT EXÉCUTÉES.** Étape 8 : renommage (`10d41be`) puis extraction —
> `UHP_BuildableAttackComponent` (abstraite : ciblage, priorité, re-ciblage, dégâts, cycle de vie,
> controller, `GetTargetPriority` et `ReinitializeCreatureActions` en statiques) et
> `UHP_HogLikeBuildableAttackComponent` (chorégraphie Approche/Cercle/Charge seulement). Coutures :
> `UpdateCombat` (pure virtuelle), `OnTargetChanged`, `StopAttackLoop`. La frappe au contact vivait
> déjà dans la boucle générique — la découpe du plan tombait exactement sur le joint naturel.
> Au passage : le maître (`bMasterEnabled`) passe VRAI par défaut — le mod s'active seul (dev).
> Restent les queues de finition listées au journal (calibration abstrait/vécu, calque, rancune sur
> la repop, PV de nid sauvegardés) et le test du critère de sortie.

## Vérification finale

- [ ] Aucune créature n'apparaît ni ne disparaît sans que le director l'ait décidé
- [ ] Une population survit à un aller-retour de 5 km sans changer
- [ ] Une population survit à une sauvegarde/rechargement, chaque mob avec ses PV exacts
- [ ] Un groupe plus gros que le budget s'instancie **partiellement**, et tuer une créature déclenche
      la promotion d'un mob numérique
- [ ] Des milliers de mobs numériques ne coûtent rien de mesurable (`/hud on` affiche mobs et fps)
- [ ] Un assaut part d'un nid non chargé et arrive sur la base
- [ ] Un seul `SpawnActor<AFGCreature>` dans tout le mod
- [ ] Critère de sortie v0.3 : une heure de jeu sans taper une commande, et on se fait harceler

## Décisions

| Décision | Alternative écartée, et pourquoi |
|---|---|
| Les données au **mob**, les décisions au **groupe** | Groupe tout-abstrait (position + effectif) : l'instanciation partielle devient impossible sous budget, les blessés sont moyennés, et rien ne peut porter la forme `Visual`. À l'autre extrême, une IA par mob numérique rendrait le coût proportionnel à l'effectif. |
| **Aucun `AFGCreatureController`**, le director pilote en boids | Un controller par tête coûte 87 % du budget. Les boids apportent en plus la séparation — qui divise le coût par deux — et fonctionnent en 3D, donc gratuitement pour les volants. |
| Budget en **millisecondes**, enveloppe unique | Deux plafonds séparés (combat / horde) : il faudrait écrire une règle d'arbitrage entre eux, là où une enveloppe unique dégrade toute seule. |
| Bascule **par mob**, fenêtre et hystérésis **par groupe** | Tout-ou-rien par groupe : un groupe plus gros que le budget ne deviendrait jamais réel. Hystérésis par mob : clignotement individuel à la frontière. |
| Le pilotage **avant** l'instanciation | L'ordre inverse était prévu : sans controller, un mob instancié ne bouge pas, donc l'instanciation ne serait pas observable. |
| Les nids restent des **ancres** sur les spawners de la carte | Poser nos propres ancres : Coffee Stain a déjà réparti des centaines de points cohérents avec le terrain et les biomes. On garde la géographie, on jette la logique. |

## Pièges & précisions

- Si **le jeu ne démarre plus après avoir posé un hook** → funchook a refusé une fonction trop courte
  (« Too short instructions »), et l'échec est **fatal**, pas un avertissement → passer
  `HP_FAUNA_ENABLE_SPAWN_HOOKS` à 0 dans
  [`HP_FaunaHooks.cpp`](../Source/HostilePlanet/Private/Fauna/HP_FaunaHooks.cpp) et re-shipper.
- Si **le jeu plante ~1 s après le chargement d'une partie** → un timer du mod tourne sur des données
  restaurées incohérentes. La pile est dans `Saved/Crashes/UECC-*/CrashContext.runtime-xml`
  (⚠️ **fichier UTF-16**, la vraie pile est sous `<PCallStack>`). `Unhandled Exception: 0x80000100`
  est la signature générique du jeu sous Proton et n'apprend rien.
- Pour **retrouver une fonction depuis un offset de crash** : les classes du mod sont exportées
  (`HOSTILEPLANET_API`), donc `pefile` sur
  `Binaries/Win64/FactoryGameEGS-HostilePlanet-Win64-Shipping.dll` permet de trier les exports par
  RVA et de prendre le dernier ≤ l'offset. **Vérifier la borne** avec l'export suivant : un offset
  peut tomber au-delà de la fin, dans une fonction non exportée. Chercher d'abord
  `grep -a "\[Callstack\]" Saved/Logs/FactoryGame-backup-*.log` : quand UE arrive à écrire la pile,
  elle donne les noms et les lignes gratuitement.
- Si **une créature disparaît toute seule au bout de quelques dizaines de secondes** → timer
  d'orphelin du jeu, parce qu'elle n'a pas de `AFGCreatureSpawner` → c'est le comportement attendu,
  et c'est la ré-absorption (étape 5) qui le devance. `AHP_Creature::EnsurePersistent` existe mais
  est **éteint par défaut** (il a causé deux crashes) ; `/siege persist on` le rallume.
- Si **un `TActorIterator` ou un parcours de créatures plante** → on détruit pendant l'itération →
  collecter d'abord dans un tableau, détruire ensuite.
- Si **un compteur de créatures fait chuter les fps** → il est appelé depuis un fournisseur de HUD,
  qui tourne à **chaque frame** → le mettre dans un timer à 1 Hz et ne lire qu'un cache.
- Si **une propriété du jeu est `protected`** → passer par la reflection
  (`FindFProperty<FStructProperty>(Class, TEXT("mNom"))`), qui ignore les droits d'accès C++. Patron
  dans `AHP_NestDirector::ReinforceSpawner`.
- ⚠️ **Ne jamais vider `mSpawnData`** d'un `AFGCreatureSpawner`, ni appeler `PopulateSpawnData()`
  avec une population nulle : ce tableau est `SaveGame` et porte l'historique de kills du joueur.
- ⚠️ **Ne jamais présenter une déduction comme un fait.** Les corps des stubs SML sont **vides** :
  tout ce que l'on « sait » du comportement du jeu vient de signatures et de commentaires. Quatre
  affirmations de ce projet ont été démenties par la mesure — le timer d'orphelin, la persistance,
  la hiérarchie `AFGEnemy`, et le coût de l'animation. Marquer chaque affirmation **observé** ou
  **déduit**.

## Références

- Épic et spec : [#67](https://github.com/lepetitglacon/HostilePlanet/issues/67) — architecture
  arrêtée : [#71](https://github.com/lepetitglacon/HostilePlanet/issues/71) — mesures :
  [#70](https://github.com/lepetitglacon/HostilePlanet/issues/70)
- Étapes 1-2 → [#72](https://github.com/lepetitglacon/HostilePlanet/issues/72) · 3 et 6 →
  [#76](https://github.com/lepetitglacon/HostilePlanet/issues/76) · 4-5 →
  [#73](https://github.com/lepetitglacon/HostilePlanet/issues/73) · 7 →
  [#74](https://github.com/lepetitglacon/HostilePlanet/issues/74) · 8 →
  [#78](https://github.com/lepetitglacon/HostilePlanet/issues/78)
- Patron de subsystem sauvegardé par clé stable :
  [`Nests/HP_NestDirector.h`](../Source/HostilePlanet/Public/Nests/HP_NestDirector.h)
- Trajet numérique, seuils de matérialisation et pièges déjà payés :
  [`plan_vagues_hors_champ.md`](plan_vagues_hors_champ.md)
- Hiérarchie des créatures du jeu : [`recettes/reference-hierarchie-des-creatures.md`](recettes/reference-hierarchie-des-creatures.md) (déduit)
- Doc SML hors-ligne : [`sml-dev-docs/INDEX.md`](sml-dev-docs/INDEX.md)

## Journal

- 2026-08-07 — création. Plan d'exécution dérivé de l'architecture arrêtée en #71, après le
  benchmark #70 qui a renversé deux hypothèses : le coût vient du controller et non de l'animation,
  et le plafond de 20 créatures du jeu ne s'applique pas au mod.
- 2026-08-07 — étapes 1–2 codées (#72), avec trois écarts assumés :
  1. **Un seul header** `Fauna/HP_CreatureGroup.h` porte aussi `FHP_MobRecord` — c'est ce que dit
     #72, qui prime sur ce plan.
  2. **Table d'espèces en `TSoftClassPtr`** (18 chemins vérifiés sur disque), pas en `FClassFinder`
     dans le constructeur : un `FClassFinder` raté est fatal, et résoudre 18 classes chargerait
     leurs meshes/anim BP alors que la phase numérique n'instancie rien. Le `LoadSynchronous`
     arrivera à l'étape 4, à la première promotion.
  3. **Le peuplement démarre éteint** (`/fauna groups on`), comme tout le director — la convention
     de bisection prime sur le « peuplement au démarrage ». Le groupe porte en plus `SpeciesIndex`
     (espèce des naissances futures d'un groupe vidé) et `TargetCount` (l'effectif **cible** de la
     vie numérique — un objectif, pas un effectif : l'effectif reste `Mobs.Num()`).
  Cheats : `/fauna groups` (état), `groups on|off` (peuplement + naissances lentes),
  `groups cull <n>` (perte = record retiré, pour observer la repopulation). Reste à valider en
  jeu : voir « Résultat attendu » de l'étape 2.
- 2026-08-07 — étapes 3 à 6 codées (#76, #73), non validées en jeu (choix : tout tester d'un coup).
  - Étape 3 : `Fauna/HP_FaunaSteering.h|.cpp` (boids + grille spatiale, pur calcul) ; le director
    pousse `AddMovementInput` à la frame — **déduit** que ça marche sans controller (l'entrée vit
    sur le Pawn), c'est exactement ce que `/fauna steer` prouve ou réfute. Les `bench ... noai`
    s'enrôlent automatiquement pour ce test.
  - Étapes 4-6 : `Fauna/HP_MobComponent.h` (étiquette acteur→record), fenêtre au groupe (2 Hz,
    hystérésis ×1,3, ré-absorption après 10 s), promotion par mob sous enveloppe (6 ms ; 0,014 ms
    l'animé, 0,0035 le dessiné), file de N spawns/frame, formes `Visual`↔`Instantiated` basculées
    à ~150 m sans respawn. PV/offsets recopiés au fil de l'eau (1 Hz) — la ré-absorption ne
    photographie rien.
  - Contre le timer d'orphelin : `AFGCreature::ClearKillOrphanTimer()` (public, prévu pour le
    « recouplage ») au spawn puis en ceinture à 1 Hz — **déduit** que ça suffit ;
    `ExternallyDestroyedCount` (visible dans `/fauna list` et `/fauna window`) dira la vérité.
    Une destruction subie ≠ une mort : le record survit et redevient `Numeric`.
  - Écart : `Health = -1` en sentinelle « jamais blessé » (au lieu du 100 du plan) — on ne connaît
    pas les PV max d'une espèce sans charger sa classe, écrire 100 amputerait un alpha.
  Cheats : `/fauna window [on|off]` (fenêtre + formes + coût), `/fauna steer [off]` (boids vers
  soi). Tout démarre éteint, comme le reste.
- 2026-08-07 — premier test en jeu : deux bugs, deux **observations** qui remplacent des déductions.
  1. **`AFGCreature::ClearKillOrphanTimer()` est FATALE sur une créature sans spawner** — crash à
     la première promotion, pile désassemblée jusqu'à l'instruction (l'appel importé plante dans
     le jeu ; la fonction est prévue pour le « recouplage », `mOwningSpawner` nul n'y survit pas).
     Parade : `mKillOrphanHandle` est une `UPROPERTY()` → on désarme le timer par reflection
     (`ClearOrphanTimer` dans le .cpp), `ClearTimer` sur un handle vierge étant un no-op.
  2. **Sans controller, le moteur JETTE l'entrée de mouvement** (`ControlledCharacterMove` n'est
     appelé que possédé) : `/fauna steer` « ne faisait rien ». Parade :
     `bRunPhysicsWithNoController = true` sur le `CharacterMovementComponent` de toute créature du
     director (spawns fenêtre + bench `noai`).
- 2026-08-07 — deuxième passe de test : le drapeau seul n'a **pas** suffi (steer toujours mort), et
  les mobs ré-absorbés ne réapparaissaient pas au retour. Trois réponses :
  1. **`EnableUnpossessedMovement`** pose maintenant TROIS verrous : `bRunPhysicsWithNoController`,
     le tick du movement component (que le jeu peut couper pour les non-possédés), et
     `SetDefaultMovementMode()` — le mode n'est initialisé qu'à la POSSESSION, jamais possédé =
     `MOVE_None` = `PerformMovement` ne fait rien. Lequel manquait : le prochain log le dira.
  2. **Télémétrie décisive** : compteur de battements du Tick (`/fauna diag` — tick à 0 = rien ne
     peut marcher), autopsie d'une créature pilotée au premier SteerTick (mode, ticks, controller,
     vitesse — une ligne de log par commande steer), compteurs spawns ok/sans-sol/classe et
     ré-absorptions (`/fauna list`, `diag`), logs ENTRE/SORT de fenêtre par groupe.
  3. **Deux fuites colmatées** : le timer d'orphelin mangeait les créatures de BENCH (~60 s, fonte
     observée 300→273 entre deux commandes) → désarmé pour tout bench ; et l'offset de formation
     garde un Z aplati à la ré-absorption — un acteur tombé (sol déchargé) aurait enterré son point
     de respawn sous le terrain, sol introuvable à jamais.
- 2026-08-07 — **troisième crash observé, et le plus instructif** : ~2 min 30 après `/hp on`, accès
  nul dans `AFGCreatureController::OnCreatureMovementModeChanged` (pile symbolisée via le PDB du
  jeu, appel désassemblé). À chaque changement de mode de mouvement (rebord → chute, atterrissage),
  `UFGCreatureMovementComponent::OnMovementModeChanged` notifie `mCreatureController` **sans test
  de nullité** — vérifié instruction par instruction : la créature est testée, son rôle aussi,
  jamais le controller. Une créature vanilla en a toujours un ; les nôtres jamais. Parade : hook
  `SUBSCRIBE_METHOD_VIRTUAL` (drapeau de secours `HP_FAUNA_ENABLE_MOVEMENT_HOOK`) — controller
  présent = original intact ; absent = on refait l'appel au Super moteur (comptabilité de mouvement)
  et on saute la seule notification fautive. Outil nouveau au passage :
  [`docs/pdb_resolve.py`](pdb_resolve.py) — le PDB de 295 Mo livré à côté de la DLL du jeu se parse
  en ~30 s et symbolise n'importe quel offset de crash FactoryGame
  (`python3 docs/pdb_resolve.py 4adcd1 5c32f8`).
- 2026-08-07 — **`/hp on|off`, l'interrupteur maître** (demande d'ergonomie : quatre commandes par
  session, c'était le prix de la convention « tout éteint »). Bascule ensemble inventaire, coupure
  vanilla, peuplement et fenêtre ; **retenu en sauvegarde** (`bMasterEnabled`, SaveGame) et réarmé
  seul 2 s après BeginPlay — jamais dans PostLoadGame. Les leviers fins `/fauna` restent l'outil de
  bisection ; `/hp` sans argument affiche l'état des quatre.
- 2026-08-07 — **étapes 1–6 validées en jeu** (« tout fonctionne bien »), et trois évolutions de
  design demandées au retour de test :
  1. **Les paliers deviennent : < 100 m = `Vanilla`** — le mob est POSSÉDÉ (`SpawnDefaultController`)
     et retrouve le comportement du jeu, aggro et attaques comprises — **100–250 m = `Visual`**
     (boids, sans controller), **au-delà = numérique**. `Vanilla` est ajouté EN FIN d'enum (valeurs
     sauvegardées) à 0,232 ms au barème : l'enveloppe plafonne d'elle-même à ~25 combattants.
     `AnimateDistance` → `VanillaDistance` (100 m). La forme `Instantiated` subsiste en héritage et
     converge vers les deux autres à l'évaluation. Les boids ne touchent JAMAIS un mob possédé.
     La rétrogradation détruit le controller (un AIController orphelin continuerait de payer BT et
     perception) et repose les trois verrous du mouvement.
  2. **Variété des boids** : cible personnelle par agent dans le module (`SeekTarget`), et chaque
     résident tire de son id une orbite (rayon/sens/vitesse/phase) autour de l'ancre, un pas
     (×0,7–1,3) et des pauses (~1/3 du temps, cycles décalés). Les assauts marchent droit.
  3. **Le nid a un corps frappable** : `AHP_NestBody` (mesh `SM_CrabHatcher_closed_01` du jeu,
     collision bloquante, 100 PV par défaut), posé par le tourniquet de promotion sur chaque nid
     issu d'un spawner (`/nest body on|off`, ON par défaut), détruit avec sa cellule (EndPlay).
     À 0 PV → le MÊME `DestroyNest` que le cheat (soulagement, rancune, jamais re-promu). ⚠️ Les
     dégâts des armes vivent dans les BP du jeu, illisibles : **chaque coup reçu est loggué**
     (montant, type, auteur) — le premier coup de Zapper en jeu donnera sa valeur, et `MaxHealth`
     sera calibré dessus. PV non sauvegardés (v1, assumé).
- 2026-08-08 — **étape 7 exécutée** (#74) : les assauts appartiennent au director.
  - Un assaut = un groupe `Assault` (`assault_<n>`, compteur sauvegardé) ; ses combattants
    **sortent du groupe résident du nid source** (numériques seulement), complétés par des
    naissances. Trajet hors champ à 1 Hz, arrivée sans témoin = résolution abstraite (port fidèle
    de `FindAbstractTarget` : priorité du siège #47, ciblage par cellule de menace), « rien à
    casser » = les survivants **rentrent au nid**. L'alerte vit dans le HUD (`!! N ASSAUT(S) EN
    COURS`) et part au départ.
  - **Écart assumé au plan** : les trois seuils de matérialisation des vagues ne sont PAS repris —
    la **fenêtre d'instanciation** est le mécanisme unique (interception et défense de base sont
    le même cas : « le groupe est à 250 m d'un joueur »). Le centroïde des acteurs devient la
    position du groupe matérialisé.
  - `AHP_WaveSubsystem` et `AHP_Wave` **supprimés** ; `/wave` réécrit mince sur le director
    (spawn/list/kill/debug-drapeau, calque 3D pas reporté) ; `AHP_SiegeSubsystem` réduit à la
    chorégraphie (`circle`, `debug`) — StartSiege/LaunchAssault/spawn étalé/persistance retirés ;
    `/siege n` = un assaut du nid le plus proche via le director ; gate de phase
    (`MinGamePhaseForAssaults`) déménagé sur le director de faune.
  - **Menace → faune mariés** : le soulagement (#37) freine aussi la repopulation des groupes
    (accumulation × `GetReliefMultiplierAt`) ; la chaîne complète est menace → force des nids →
    arbitrage → `LaunchAssault` du director. Sites de spawn de créatures restants : le director
    (bench + fenêtre) et le cheat brut `/spawn` (POC, assumé).
  - **PV des nids par phase** (`NestBodyHealthByPhase`) calibrés sur la mesure du Zapper (5/coup,
    observé) : 50/75/100/150/200 — phase 1 = 10 coups, moitié de l'ancien réglage « trop long ».
- 2026-08-08 — décision de design (retour de test) : **`/siege` n'existe plus** — un assaut part
  d'un nid, point ; `AHP_SiegeCommand` et `AHP_SiegeSubsystem` (déjà réduit à une coquille) sont
  supprimés, `/wave` et `/nest attack` couvrent les cheats. Et **l'effectif d'assaut devient la
  fraction de jauge appliquée à la population du nid** : un nid à 50 % envoie 50 % de son effectif
  disponible (records numériques — les mobs sous les yeux du joueur restent), à 100 % il envoie
  tout, et l'assaut **vide la jauge** dans tous les cas. L'ancien forfait
  (`Strength/StrengthPerCreature`, plafonné à 6) ne sert plus que de repli quand le nid n'a pas de
  population résidente. La chaîne est donc : menace → jauge du nid (#32) → arbitrage (#33) →
  fraction de la population → groupe `Assault` du director.
- 2026-08-08 — retuning après 15 min de jeu : **l'early débordait**. `PopulationByPhase` revient au
  gabarit vanilla en phase 1 (2–4 par nid, puis 3–6 / 5–9 / 8–14 / 12–20). Les cibles des groupes
  sont **re-tirées à chaque changement de phase** (et au premier tick d'une session — sans ça, une
  sauvegarde garderait ses cibles 5–10 pour toujours), et un groupe au-dessus de sa cible
  **dégonfle** au rythme de la repopulation, en ne retirant que des records numériques (retirer le
  record d'un acteur vivant fabriquerait un fantôme hors registre).
