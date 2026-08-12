# Plan — créer nos propres mobs (socle C++ + pipeline d'assets)

> **Objectif** : disposer d'un socle réutilisable pour ajouter un mob HostilePlanet — sa classe C++, son IA, ses animations et ses attaques — et le valider sur le scorpion.
> **Statut** : **EN PAUSE — non appliqué, et en conflit avec l'issue #5**
> **Dernière mise à jour** : 2026-08-06

## ⚠️ À lire avant d'appliquer ce plan

**Ce plan n'a pas été exécuté, et son architecture est contestée par la roadmap.**

- L'architecture des créatures appartient à
  [#5 v0.5.0-beta « Guerre »](https://github.com/lepetitglacon/HostilePlanet/issues/5).
  Au moment d'écrire, le projet en est à
  [#2 v0.2.0-alpha « Siège & nids »](https://github.com/lepetitglacon/HostilePlanet/issues/2),
  à 31 %. Ce plan est donc **trois versions en avance**.
- **Conflit d'architecture** : #5 prévoit `UHP_CreatureComponent` **paramétré par DataAsset**,
  explicitement *« pour éviter de recompiler à chaque équilibrage »*. Le socle `AHP_EnemyBase`
  décrit ici est une hiérarchie de classes C++, où chaque réglage impose une recompilation —
  l'inverse. **C'est #5 qui fait foi**, pas ce document.
- Ce qui reste valable quoi qu'il arrive : l'**inventaire des assets** (§ Étapes, jalons B et C),
  les contraintes de headers relevées (`mCreatureActionsSetup` et consorts sont `protected`), et
  le pipeline d'animation. C'est le *socle par héritage* qui est à rediscuter, pas le reste.

Le scorpion a été mené jusqu'à l'import UE et le spawn en jeu comme **exploration** : vérifier à
quel point importer un mob depuis Blender était faisable. La réponse est oui. La suite est
volontairement remise à plus tard.

## Contexte

Le scorpion existe (mesh, squelette 48 os, sockets, import UE fait — voir
[`docs/recettes/creature-custom.md`](recettes/creature-custom.md)) mais son Blueprint hérite de `Char_Hog`.
Il se déplace et attaque donc comme un hog, ce qu'on ne veut pas.

Ce plan repart de la classe de base des créatures et construit un socle pour **tous** les mobs du
mod, pas seulement le scorpion. Le scorpion sert de premier cas concret.

**Hors périmètre** : la modélisation sous Blender (script dédié) et le contenu gameplay
(quel mob pour quelle phase, économie) qui vit dans le [README](../README.md).

## Décisions

- **Une classe C++ `AHP_EnemyBase` entre `AFGEnemy` et les Blueprints.** Ce n'est pas de la
  factorisation anticipée : `AFGEnemy` est `UCLASS(Abstract)` et surtout `mCreatureActionsSetup`,
  `mBehaviorTree`, `mPerceptionSettings` sont **`protected`** sur `AFGCreature`. Sans classe C++
  dérivée, ils ne sont configurables que dans l'éditeur. C'est la raison technique qui impose la
  classe ; la mutualisation est un bonus.
  *Alternative écartée* : Blueprint enfant de `Char_Hog` (l'état actuel) — hérite d'un comportement
  qu'on ne veut pas et interdit toute config C++ des actions.
- **`AHP_EnemyBase` fournit des HELPERS, pas des VALEURS.** `AddAction()`, `ConfigureAggro()`,
  `ConfigureSight()` vivent dans la base ; « 250 PV, portée 400 » vivent dans la classe du mob. Une
  base qui porte des valeurs par défaut devient vite un nid de cas particuliers.
- **`UHP_CreatureComponent` est conservé et n'est pas fusionné.** Il sert à teinter une créature
  **vanilla** (`/spawn hog` + rôle Flyer), ce qu'une classe de base ne peut pas faire. Frontière :
  la classe de base = nos mobs ; le composant = les créatures du jeu qu'on détourne.
- **On réutilise les assets d'IA génériques du jeu** (`BB_CreatureBehavior`, `BP_CreatureNavFilter`,
  `Curve_CreatureAggroGain`, `Curve_CreatureVisibilityGain`, `BPCA_MoveToTarget`) plutôt que d'écrire
  un Behavior Tree dès le début. Ils ne sont pas spécifiques au hog.

## Prérequis

- [ ] Le scorpion est importé dans UE (étapes 1 à 11 de [`recettes/creature-custom.md`](recettes/creature-custom.md))
- [ ] Worktree Manager démarré, worktree monté, jeu fermé

## Étapes

### Jalon A — Le mob vit sans une seule animation

### Étape 1 — Écrire `AHP_EnemyBase`

Classe C++ abstraite dérivant de `AFGEnemy`, dans `Source/HostilePlanet/Public|Private/Creatures/`.
Elle n'impose aucune valeur : elle expose des helpers protégés que les mobs appellent dans leur
constructeur.

Contenu visé :

- `AddAction(UFGAction* action, uint8 requiredStates)` — pousse dans `mCreatureActionsSetup`
- `ConfigureAggro(max, fightThreshold, gainRate)` 
- `ConfigureSight(radius, angle, immediateRadius)` — instancie `UAISenseConfig_Sight`
- `SetMoveSpeeds(walk, run, sprint)` — remplit `mMoveSpeedData`
- le branchement au `HP_ThreatSubsystem` à la mort (une seule fois, pour tous les mobs)

**Résultat attendu** : le module compile. Aucun comportement visible encore.

> 💡 `FCreatureAction.Action` est `Instanced` : les actions se créent avec
> `CreateDefaultSubobject`/`NewObject` dans le constructeur, pas en assignant un asset.

### Étape 2 — Écrire `AHP_Scorpion`

Dérive de `AHP_EnemyBase`. Ne contient que des valeurs, dans son constructeur : PV, vitesses, aggro,
perception, distances de spawn/despawn, roaming. `mBehaviorTree` pointe sur `BB_CreatureBehavior`
via `ConstructorHelpers::FObjectFinder`.

**Résultat attendu** : compile.

> 💡 Tout `ConstructorHelpers` doit rester **dans le constructeur** — ailleurs, ça compile mais
> crashe au chargement.

### Étape 3 — Recréer le Blueprint `Char_HP_Scorpion`

Supprimer l'actuel (enfant de `Char_Hog`) et en créer un enfant de `AHP_Scorpion`. Il ne porte que
les assets : Skeletal Mesh `SK_Scorpion`, `Anim Class` à **None** pour l'instant, Rotation Z du
composant Mesh pour l'orientation, capsule de collision aux proportions du scorpion.

**Résultat attendu** : le scorpion s'affiche correctement dans le viewport du BP.

### Étape 4 — Rebrancher `/spawn scorpion` et tester

Le chemin d'asset ne change pas si le BP est recréé au même endroit. Ship, puis en jeu :

```
/spawn scorpion 3
```

**Résultat attendu** : le scorpion apparaît, **erre**, détecte le joueur et **vient au contact** —
en glissant, sans animation. C'est le jalon A : le mob vit avec notre propre code, plus rien du hog.

### Jalon B — Ça bouge

### Étape 5 — Animer un Idle sous Blender et créer l'AnimBlueprint

L'anim la plus courte qui valide toute la chaîne : une ondulation de queue, pattes fixes.
Export avec `bake_anim=True`, réimport en pointant **`SK_Scorpion_Skeleton`** (surtout pas `None`).

Puis `ABP_Scorpion`, AnimBlueprint de classe parente **`FGCreatureAnimInstance`**, qui joue l'idle.
La brancher dans `Char_HP_Scorpion` → composant Mesh → **Anim Class**.

**Résultat attendu** : en jeu, la queue du scorpion bouge. Le pipeline d'animation est prouvé.

> 💡 Une **AnimSequence** est le clip brut (les poses des 48 os). Elle ne se joue pas seule : c'est
> l'**AnimBlueprint** qui décide quoi jouer en continu, et un **AnimMontage** qui permet de
> déclencher un clip ponctuel (une attaque) avec ses notifies.

### Étape 6 — Animer le Walk avec de l'IK

Poser 8 contraintes IK sur les chaînes `femur`+`tibia`, **cibles = des Empties, pas des os** — sinon
le squelette change et l'import UE existant devient incompatible. Pole target sur chaque chaîne pour
que le genou parte vers l'extérieur.

Démarche : deux groupes de 4 pattes en alternance (gauche 1-3 + droite 2-4, puis l'inverse), léger
décalage de phase avant/arrière.

Puis **baker l'action en FK**, supprimer contraintes et Empties, exporter.

**Résultat attendu** : le scorpion marche au lieu de glisser.

> 💡 L'IK n'existe pas dans un FBX : les contraintes servent à *fabriquer* la pose, tout est baké en
> rotations d'os à l'export. C'est un outil d'animation, pas un résultat exporté.

### Jalon C — Il se bat

### Étape 7 — Écrire `AHP_ScorpionController`

Dérive de `AFGCreatureController`, assigné via `AIControllerClass` sur `AHP_Scorpion`. Les virtuals
utiles sont `GetDesiredCreatureState`, `CanBeHostileTowards`, `IsValidTarget`,
`OnTargetPerceptionUpdated`, `OnPawnTakeDamage`, `Tick`.

Y mettre la logique de distance de garde et la décision de tirer.

**Résultat attendu** : compile, et le comportement de déplacement change de façon observable.

### Étape 8 — Ajouter une commande d'observation

Conformément à la méthode du projet (les cheats d'abord) : une commande de chat qui affiche l'état
du scorpion le plus proche (état créature, cible, distance, aggro, cooldown de tir).

**Résultat attendu** : `/scorpion` renvoie les infos en jeu, ce qui rend l'IA débogable sans éditeur.

### Étape 9 — L'attaque de pinces (mêlée)

`UHP_ClawAttackAction : UFGCreatureActionMeleeAttack`, réglée dans son constructeur
(`mAttackRange`, `mMinRange`, `mAttackAngle`, `mKnockbackAmount`, `mDamageTypes`), ajoutée via
`AddAction(..., ECreatureState::CS_Fight)`.

Nécessite : `A_Scorpion_ClawAttack` (AnimSequence) **et** son AnimMontage, assigné à `mActionMontage`.
Un notify sur la frame d'impact déclenche les dégâts au bon moment.

**Résultat attendu** : le scorpion frappe au contact et inflige des dégâts.

### Étape 10 — L'attaque de queue (à distance)

`UHP_TailShotAction : UFGCreatureActionAmmoAttack` avec
`mProjectileFiringSocketName = "VenomMuzzle"` (le socket créé sur l'os du dard) et un `mAmmoType`.

Nécessite en plus : un `UFGAmmoType` et son projectile.

**Résultat attendu** : le scorpion tire du venin depuis la pointe de son dard.

## Vérification finale

- [ ] `/spawn scorpion` fait apparaître un mob qui n'hérite plus rien de `Char_Hog`
- [ ] Il erre, détecte le joueur, le poursuit
- [ ] Il marche (pattes animées), il ne glisse pas
- [ ] Il frappe en mêlée et tire à distance
- [ ] Il meurt et lâche son loot
- [ ] **Ajouter un deuxième mob ne demande qu'une classe fille de `AHP_EnemyBase` + ses assets** —
      c'est le vrai test du socle

## Pièges & précisions

- Si une propriété de `AFGCreature` est **inaccessible en C++** → elle est `protected` : il faut
  passer par `AHP_EnemyBase`, pas par un Blueprint enfant d'un BP du jeu.
- Si **aucune animation ne joue** malgré un import correct → `Anim Class` est resté à `None` sur le
  composant Mesh, ou l'AnimBlueprint ne cible pas `SK_Scorpion_Skeleton`.
- Si le réimport d'une anim **crée un second squelette** → au moment de l'import, `Skeleton` était à
  `None` au lieu de pointer `SK_Scorpion_Skeleton`.
- Si une action ne se déclenche jamais → son `RequiredStates` ne contient pas l'état courant
  (`CS_Fight` pour une attaque), ou `mActionMontage` est vide sur une action animée.
- Si le mob ne bouge pas du tout → `mBehaviorTree` est nul : le controller n'a aucun arbre à faire
  tourner.

## Questions ouvertes

> ❓ **Comportement de combat du scorpion** : garde ses distances et arrose au venin, ou charge au
> corps-à-corps avec le venin en complément ? Hypothèse retenue : **charge au contact, venin en
> attaque secondaire à moyenne portée** — c'est ce qui demande le moins de réglage de BT.

> ❓ **L'ammo du tir de queue** : réutiliser le projectile du Spitter (rapide) ou créer un venin
> custom (mesh, effet, dégâts sur la durée) ? Hypothèse retenue : **Spitter d'abord**, custom ensuite.

> ❓ **Le Behavior Tree** : `BB_CreatureBehavior` générique suffit-il jusqu'au bout, ou faudra-t-il
> un BT custom pour un comportement de garde à distance ? À trancher à l'étape 7, quand le
> comportement voulu sera clair.

## Références

- [`docs/recettes/creature-custom.md`](recettes/creature-custom.md) — la marche à suivre assets (Blender → UE)
- [`docs/recettes/reference-hierarchie-des-creatures.md`](recettes/reference-hierarchie-des-creatures.md) — hiérarchie réelle des classes, chemins des headers
- [`docs/blender_satisfactory_scorpion.py`](blender_satisfactory_scorpion.py) — mesh, rig, export
- [`docs/check_fbx.py`](check_fbx.py) — valider un FBX sans ouvrir l'éditeur
- [`Source/HostilePlanet/Public/Creatures/HP_CreatureComponent.h`](../Source/HostilePlanet/Public/Creatures/HP_CreatureComponent.h) — rôles appliqués aux créatures vanilla

Assets génériques du jeu réutilisables (`Content/FactoryGame/Prototype/Exploration/Creatures/`) :
`BB_CreatureBehavior`, `BP_CreatureNavFilter`, `Curve_CreatureAggroGain`,
`Curve_CreatureVisibilityGain`, `Actions/BPCA_MoveToTarget`, `Actions/BPCA_MoveToFlank`.

## Journal

- 2026-08-06 — création : socle `AHP_EnemyBase`, abandon de l'héritage `Char_Hog`, trois jalons
  (le mob vit / ça bouge / il se bat)
- 2026-08-06 — **mis en pause avant toute écriture de code.** La lecture des issues a montré que
  l'architecture créatures relève de #5 (v0.5) alors que le projet est en v0.2, et que #5 a déjà
  tranché pour une approche par **DataAsset** contraire au socle par héritage décrit ici.
  Avertissement ajouté en tête de document. Aucune classe C++ n'a été écrite.
