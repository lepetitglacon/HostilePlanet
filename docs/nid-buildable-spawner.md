# Nid buildable — spawner de créatures posable

> **Objectif** : un buildable posable en jeu qui fait apparaître des mobs en réutilisant
> `AFGCreatureSpawner` (le spawner vanilla), au lieu de `SpawnActor` bruts.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-04

## Contexte

En vanilla, toutes les créatures viennent d'acteurs `AFGCreatureSpawner` posés à la main dans la
map par Coffee Stain. Le `AFGCreatureSubsystem` les pilote : activation par distance au joueur,
spawn dans un rayon, despawn quand on s'éloigne, respawn après N jours, sauvegarde. On veut le
même moteur, mais **créé à la volée par un buildable** : c'est la brique de base du futur système
de nids (le nid n'est alors qu'un buildable-spawner piloté par une logique d'évolution).

Périmètre : la brique technique (spawner runtime + buildable). Hors périmètre : l'évolution des
nids, les raids, la menace par nid (voir [README](../README.md), section Exploration).

Faisabilité vérifiée dans les headers :
- `AFGCreatureSpawner` est un `AActor` classique — rien ne l'empêche d'être spawné au runtime
  ([FGCreatureSpawner.h:53](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Creature/FGCreatureSpawner.h)).
- Le subsystem expose `RegisterSpawner()` / `UnregisterSpawner()` **publiquement**
  ([FGCreatureSubsystem.h:112](../../../SatisfactoryModLoader/Source/FactoryGame/Public/FGCreatureSubsystem.h)).
- Les propriétés utiles (`mCreatureClass`, `mNumberOfCreatures`, `mSpawnRadius`,
  `mCanSpawnDuringDay/Night`) sont `protected` → accessibles depuis une **sous-classe**.
  `mRespawnTimeIndays` est publique.

## Prérequis

- [ ] Worktree `nests` monté (vérifier `curl -s localhost:7799/api/state | jq` ; *Build*/*Ship*
      depuis le dashboard le montent automatiquement).
- [ ] Avoir lu le pattern buildable existant : `Source/HostilePlanet/Public/Turrets/`
      (`HP_BuildableTurret`, `HP_TurretDescriptor`, `HP_TurretRecipe`, `HP_TurretSchematic`,
      `HP_TurretUnlock`) et `docs/recettes/coquille-blueprint-d-un-buildable.md`.
      > ⚠️ Ces fichiers vivent sur **`feat/turrets`**, pas encore sur `main` (donc absents de ce
      > worktree) : les consulter dans `hp-worktrees/turrets/`, ou merger `feat/turrets` d'abord —
      > l'étape 5 en dépend pour copier le pattern descriptor/recipe/unlock.

## Plan de livraisons (vue QA)

Le travail est découpé en **livraisons** : chacune se termine par un *Ship* et un scénario de test
à dérouler en jeu. Pas de validation intermédiaire fichier par fichier.

| Livraison | Contenu | Ce que le QA teste en jeu |
|---|---|---|
| **A — Le nid en commande** | `AHP_CreatureSpawner` + commande `/nest spawn\|list\|force\|clear` (étapes 1-3) | Des hogs sortent d'un nid posé par commande, y restent, respawnent, survivent à un save/load |
| **B — Le nid posable** | `AHP_BuildableNest` + descriptor/recette/unlock (étapes 4-5) | Le nid se construit depuis le build menu et se démantèle proprement |
| **C — Le nid visible** | Coquille BP + mesh + hologramme (étape 6) | Le nid a une vraie apparence et un placement correct |

Scénario de test de la livraison A : voir **Tests QA — Livraison A** plus bas.

## Étapes

### Livraison A — le nid en commande (cheat)

### Étape 1 — Créer la sous-classe `AHP_CreatureSpawner`

Nouveau dossier feature `Nests/`. La sous-classe sert à (a) exposer une méthode de configuration
runtime des propriétés `protected`, (b) neutraliser les comportements vanilla gênants (near-base).

Fichiers : `Source/HostilePlanet/Public/Nests/HP_CreatureSpawner.h` + `Private/Nests/HP_CreatureSpawner.cpp`.

```cpp
// HP_CreatureSpawner.h
#pragma once
#include "Creature/FGCreatureSpawner.h"
#include "HP_CreatureSpawner.generated.h"

UCLASS()
class HOSTILEPLANET_API AHP_CreatureSpawner : public AFGCreatureSpawner
{
	GENERATED_BODY()
public:
	/** À appeler ENTRE SpawnActorDeferred et FinishSpawningActor (avant BeginPlay). */
	void ConfigureNest( TSubclassOf<AFGCreature> creatureClass, int32 minCreatures,
	                    int32 maxCreatures, float spawnRadius );
};
```

```cpp
// HP_CreatureSpawner.cpp
#include "Nests/HP_CreatureSpawner.h"

void AHP_CreatureSpawner::ConfigureNest( TSubclassOf<AFGCreature> creatureClass,
	int32 minCreatures, int32 maxCreatures, float spawnRadius )
{
	mCreatureClass = creatureClass;
	mCreatureClassArachnidOverride = creatureClass; // pas d'arachnide pour l'instant
	mNumberOfCreatures = FInt32Interval( minCreatures, maxCreatures );
	mSpawnRadius = spawnRadius;
	mCanSpawnDuringDay = true;
	mCanSpawnDuringNight = true;
	mRespawnTimeIndays = 1; // respawn quotidien ; -1 = jamais
}
```

**Résultat attendu** : compile via le manager (*Build* ou *Ship*).

### Étape 2 — Cheat d'abord : commande `/nest`

**Implémentée** : `Nests/HP_NestCommand.h|.cpp`, enregistrée dans `HP_GameWorldModule`.

- `/nest spawn [hog]` — pose un `AHP_CreatureSpawner` ~20 m devant le joueur, recalé au sol par
  un trace vertical (3-5 créatures, rayon 30 m, jour+nuit, respawn 1 jour) ;
- `/nest list` — pour chaque nid : distance, actif/inactif, créatures vivantes, restantes à
  spawner, et **s'il est enregistré au `FGCreatureSubsystem`** ;
- `/nest force` — `ForceTriggerSpawnersInRange()` : évite d'attendre le cycle du subsystem ;
- `/nest clear` — détruit tous les nids et leurs créatures (`DestroyCreatures()` + désenregistrement).

La question de l'auto-enregistrement au subsystem est **tranchée en jeu par la commande
elle-même** : après le spawn, elle vérifie la présence du nid dans `GetAllSpawners()` ; si absent,
elle appelle `RegisterSpawner()` et le message chat dit `enregistrement force` au lieu de
`auto-enregistre`. Dans les deux cas le nid fonctionne — l'info sert juste à savoir ce que fait
le moteur (et à simplifier le code du buildable si l'auto marche).

**Résultat attendu** : après *Ship* + relance du jeu, `/nest spawn hog` → des hogs apparaissent
autour du point posé dans les secondes qui suivent (sinon `/nest force`), et y retournent si on
les éloigne (comportement de territoire vanilla).

### Étape 3 — Tester le cycle de vie complet

Toujours au cheat, valider ce que le buildable héritera :

1. `/nest spawn hog`, tuer les hogs → vérifier qu'ils **ne respawnent pas immédiatement**
   (respawn géré en jours via `mRespawnTimeIndays`).
2. S'éloigner (> distance de despawn), revenir → les créatures réapparaissent.
3. Sauvegarder, recharger la partie → le spawner et son état (`mSpawnData` est `SaveGame`,
   l'acteur implémente `IFGSaveInterface`) doivent survivre.

> ❓ **À confirmer** : la persistance d'un spawner **spawné au runtime** dans la save (les acteurs
> level-placed et runtime ne sont pas sérialisés pareil). Hypothèse retenue : ça marche car
> `ShouldSave_Implementation()` renvoie true. Si le spawner disparaît au reload, le buildable
> (étape 4) devra le **recréer** dans son propre `BeginPlay` à partir de ses réglages sauvegardés —
> c'est le fallback simple.

**Résultat attendu** : les 3 points ci-dessus se comportent comme un spawner vanilla.

### Livraison B — le nid posable

### Étape 4 — Créer le buildable `AHP_BuildableNest`

Le buildable possède le spawner : il le crée côté serveur à son `BeginPlay`, le détruit (créatures
comprises) quand il est démantelé. Base : `AFGBuildable` (pas besoin de production ; si un jour le
nid consomme/produit, passer à `AFGBuildableFactory` comme `AHP_BuildableAmmoSource`).

Fichiers : `Public/Nests/HP_BuildableNest.h` + `Private/Nests/HP_BuildableNest.cpp`.

Points clés :

```cpp
UPROPERTY( EditDefaultsOnly, Category = "Nest" )
TSoftClassPtr<AFGCreature> mCreatureClassSoft; // réglable par BP enfant, chargé au BeginPlay

UPROPERTY( SaveGame )
TObjectPtr<AHP_CreatureSpawner> mSpawner;
```

- `BeginPlay` (serveur, `HasAuthority()`) : si `mSpawner` est nul → même séquence deferred-spawn
  qu'à l'étape 2, position = celle du buildable, et `SetOwner(this)`.
- `EndPlay` / `Dismantle` : `mSpawner->DestroyCreatures(); mSpawner->Destroy();` — un nid
  démantelé ne laisse pas de créatures orphelines.
- **Pas** de `ConstructorHelpers` ici : la classe créature vient d'un `TSoftClassPtr` chargé
  (`LoadSynchronous()`) au `BeginPlay`.

**Résultat attendu** : compile ; pas encore posable en jeu (il faut l'étape 5).

### Étape 5 — Descriptor, recette, unlock (chaîne buildable)

**Implémentée** via le skill **`satisfactory-buildable-cpp`** (créé pour ne plus refaire cette
chaîne à la main) : `Nests/HP_NestDescriptor`, `HP_NestRecipe`, `HP_NestUnlock`, `HP_NestSchematic`,
+ `mSchematics.Add(UHP_NestSchematic::StaticClass())` dans `HP_GameWorldModule`. Coût trivial
(1 Iron Plate), catégorie empruntée à la Radar Tower (Organisation > Tours), `mBuildableClass` en
repli sur la classe C++ nue tant que `BP_Nest` n'existe pas.

**Résultat attendu** : après *Ship*, le nid apparaît dans le build menu (Organisation > Tours) et se
pose ; les mobs apparaissent autour — **même si le nid est invisible** (pas encore de mesh).

### Livraison C — le nid visible

### Étape 6 — Coquille Blueprint (mesh)

Comme pour la tourelle : la logique reste 100 % C++, le visuel est une coquille BP enfant de
`AHP_BuildableNest` avec un static mesh (placeholder : un rocher/dôme vanilla). Suivre la même
recette pas-à-pas que `docs/recettes/coquille-blueprint-d-un-buildable.md` (sur `feat/turrets`) — création du BP enfant,
assignation du mesh, hologramme par défaut — en remplaçant la classe parente.

**Résultat attendu** : le nid posé a un visuel et un hologramme de placement corrects.

## Tests QA — Livraison A

Environnement : partie avec **Advanced Game Settings** (No Build Cost / Unlock All Tiers), mod
shippé depuis le worktree `nests`, jeu relancé. Dérouler dans l'ordre :

1. **Pose** — taper `/nest spawn hog` en regardant une zone dégagée.
   *Attendu* : message vert `Nid 'hog' pose a 20 m ... Subsystem : auto-enregistre` (ou
   `enregistrement force` — **noter lequel des deux s'affiche**, ça nous intéresse).
2. **Spawn** — attendre ~30 s en regardant la zone. Si rien : `/nest force`.
   *Attendu* : 3 à 5 hogs apparaissent dans un rayon de ~30 m autour du point, pas sous tes pieds.
3. **État** — `/nest list`.
   *Attendu* : `Nid 0 : ~20 m, ACTIF, 3-5 creature(s) vivante(s), 0 a spawner, subsystem: oui`.
4. **Territoire** — attirer un hog à ~50 m du nid puis le semer.
   *Attendu* : il finit par retourner traîner vers le nid (comportement vanilla).
5. **Kill sans respawn immédiat** — tuer tous les hogs puis `/nest list`.
   *Attendu* : `0 creature(s) vivante(s)` et **aucun** respawn dans la minute (le respawn est
   quotidien). Dormir/attendre un jour en jeu → les hogs reviennent.
6. **Despawn/respawn distance** — s'éloigner de plus de ~750 m (le nid disparaît du radar de
   spawn), revenir.
   *Attendu* : les hogs sont de nouveau là (ni doublés, ni disparus — `/nest list` doit rester
   à un seul nid).
7. **Save/load** — sauvegarder, quitter au menu, recharger. `/nest list`.
   *Attendu* : le nid est toujours là avec son état. **Si `0 nid(s)` : le point ❓ persistance
   est tranché en négatif** — le noter, le buildable (livraison B) recréera le spawner à son
   `BeginPlay`, ce n'est pas bloquant.
8. **Nettoyage** — `/nest clear`.
   *Attendu* : message `1 nid(s) detruit(s)`, plus aucun hog du nid, `/nest list` → `0 nid(s)`.

Bonus si le temps : poser un nid **au milieu de fondations** et vérifier que des hogs spawnent
quand même (piège navmesh + near-base ci-dessous).

## Tests QA — Livraison B (le nid posable)

Prérequis : mod shippé, jeu relancé, partie avec No Build Cost / Unlock All Tiers.

1. **Trouver le nid** — ouvrir la build gun, catégorie **Organisation > Tours**.
   *Attendu* : une entrée **« Nid alien »** (vignette de Radar Tower empruntée).
2. **Poser** — le construire sur sol dégagé.
   *Attendu* : il se pose (coût 1 plaque de fer), l'animation de construction se termine. Le nid
   est **invisible** (normal, pas de mesh) mais présent — l'hologramme de placement s'affiche bien.
3. **Spawn** — attendre ~30 s près du nid.
   *Attendu* : 3-5 hogs apparaissent autour, comme avec `/nest`. `/nest list` doit d'ailleurs lister
   ce nid (le spawner possédé par le buildable est un `AHP_CreatureSpawner`).
4. **Démantèlement** — démonter le nid (mode démantèlement).
   *Attendu* : le bâtiment disparaît **et ses créatures aussi** (pas de hogs orphelins), 1 plaque
   remboursée.
5. **Save/load** — poser un nid, sauvegarder, recharger.
   *Attendu* : le nid est toujours là et re-spawn ses créatures (soit le spawner a persisté, soit le
   `BeginPlay` du nid l'a recréé — les deux mènent au même résultat, c'est voulu).

## Vérification finale

- [ ] `/nest spawn hog` fait apparaître des hogs qui patrouillent autour du point (étape 2).
- [ ] Save/reload : spawner et créatures dans l'état attendu (étape 3).
- [ ] Le buildable nid se construit depuis le build menu, spawn ses mobs, et son démantèlement
      supprime spawner + créatures.
- [ ] Poser le nid **près de la base** : les mobs spawnent quand même (voir piège near-base).

## Pièges & précisions

- **Worktree neuf : amorcer avant le premier Ship.** Si le cook échoue en ~30 s avec
  `Plugin 'HostilePlanet' failed to load because module 'HostilePlanet' could not be found`
  (exit code 25) → le worktree n'a pas de binaires éditeur Linux → l'amorcer depuis un worktree
  compilé (bouton *Amorcer* du dashboard, ou
  `curl -X POST localhost:7799/api/worktree/seed -H 'Content-Type: application/json' -d '{"name":"nests","from":"main","force":true}'`
  — `force` nécessaire si un Ship raté a déjà laissé des restes dans `Binaries/`), puis relancer.
- **Near-base tue le respawn** : le spawner trace la proximité d'une base
  (`TraceForNearbyBase()` → `mCachedIsNearBase`,
  [FGCreatureSpawner.h:168](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Creature/FGCreatureSpawner.h)).
  En vanilla c'est ce qui pacifie les abords d'une usine : créatures tuées près d'une base ne
  respawnent plus. Un nid **posé par le joueur est par définition près d'une base** → si les mobs
  ne respawnent plus après un premier nettoyage, forcer `mCachedIsNearBase = false` dans la
  sous-classe (elle est `protected`), p. ex. en fin de `Tick`.
- **`ConstructorHelpers` hors constructeur = crash au chargement** (compile très bien). Runtime →
  `TSoftClassPtr` + `LoadSynchronous()`.
- **Pas de navmesh, pas de mobs** : les créatures ont besoin de navmesh pour spawner (le spawn
  attend une projection : `WaitingForSpawnLocation`). D'où le
  `RegisterAsNavigationInvoker( true )`. Si rien ne spawn sur des fondations, tester d'abord sur
  sol naturel — le navmesh sur fondations joueur est un sujet à part.
- **Jour/nuit** : `mCanSpawnDuringDay` doit être true, sinon le nid semble mort en journée.
- **Ne pas poser le spawner enfant du buildable via `CreateDefaultSubobject`** : c'est un acteur
  séparé (le subsystem gère des acteurs spawner, pas des composants).

## Décisions

- **Réutiliser `AFGCreatureSpawner`** plutôt que des `SpawnActor` directs (comme `/spawn`) :
  on hérite gratuitement de l'activation par distance, du despawn, du respawn en jours, du
  recouplage après save/load et du debug vanilla (`CVarCreatureSpawnerDebug`). `/spawn` reste le
  cheat "pop immédiat", le nid est la source **persistante**.
- **Buildable = porteur, spawner = moteur** : la logique d'évolution future (petit nid → ruche)
  vivra dans le buildable/subsystem et ne fera que reconfigurer/remplacer le spawner.

## Références

- [FGCreatureSpawner.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Creature/FGCreatureSpawner.h) — le spawner vanilla.
- [FGCreatureSubsystem.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/FGCreatureSubsystem.h) — `RegisterSpawner` / `ForceTriggerSpawnersInRange` (utile en debug).
- [recettes/reference-hierarchie-des-creatures.md](recettes/reference-hierarchie-des-creatures.md) §3.7 — le spawner dans la hiérarchie créatures.
- `docs/recettes/coquille-blueprint-d-un-buildable.md` (sur `feat/turrets`) — recette éditeur du buildable de référence.
- `Source/HostilePlanet/Public/Turrets/` (sur `feat/turrets`) — pattern descriptor/recipe/schematic/unlock complet.

## Journal

- 2026-08-04 — création (faisabilité vérifiée dans les headers, plan en 6 étapes).
- 2026-08-04 — déplacé sur le worktree `nests` (`feat/nests`, basé sur `main`) ; notes ajoutées :
  le pattern tourelle référencé vit encore sur `feat/turrets`.
- 2026-08-04 — étape 1 implémentée (`Nests/HP_CreatureSpawner.h|.cpp`) ; piège ajouté :
  amorçage obligatoire d'un worktree neuf avant le premier Ship.
- 2026-08-04 — restructuration en **livraisons testables** (A/B/C) + section Tests QA ;
  livraison A implémentée : `/nest spawn|list|force|clear` (`Nests/HP_NestCommand`), avec
  vérification en jeu de l'auto-enregistrement au subsystem (❓ n°1 auto-tranché par la commande).
- 2026-08-04 — livraison B implémentée : nid posable `Nests/HP_BuildableNest` + chaîne buildable
  (`HP_Nest{Descriptor,Recipe,Unlock,Schematic}`, enregistrée dans `HP_GameWorldModule`). Chaîne
  produite via le nouveau skill **`satisfactory-buildable-cpp`** (`.claude/skills/`, racine starter).
  Tests QA livraison B ajoutés.
