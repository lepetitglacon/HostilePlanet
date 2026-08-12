# Guide de la hiérarchie des créatures / mobs de Satisfactory

> Document de référence pour créer un mob custom (modélisé/riggé sous Blender, importé via l'éditeur Unreal / SML).
> Il recense les **vraies classes C++** présentes dans les headers de ce dépôt (`Source/FactoryGame/Public/...`) et les assets Blueprint fournis (`Content/FactoryGame/Character/Creature/...`).
>
> **Portée / avertissement :** ce dépôt contient les **headers** (`.h`) du FactoryGame — les déclarations de classes, propriétés `UPROPERTY` et signatures `UFUNCTION` sont donc fiables et vérifiables. Les `.cpp` ne sont pas présents (l'implémentation reste dans le moteur du jeu), et les assets `Content/*.uasset` sont binaires : leur existence est confirmée, mais leurs valeurs internes (réglages exacts d'un Hog, etc.) ne sont pas lisibles depuis ce dépôt. Tout ce qui suit provient de code réellement présent ; aucune classe n'a été inventée.

---

## 1. Vue d'ensemble : où se trouve quoi

| Zone | Chemin |
|------|--------|
| Classe de base personnage | `Source/FactoryGame/Public/FGCharacterBase.h` |
| Créatures (passives) | `Source/FactoryGame/Public/Creature/FGCreature.h` |
| Ennemis (agressifs) | `Source/FactoryGame/Public/Creature/Enemy/FGEnemy.h` |
| Contrôleur IA | `Source/FactoryGame/Public/AI/FGCreatureController.h` |
| Composant de mouvement | `Source/FactoryGame/Public/Creature/FGCreatureMovementComponent.h` |
| Composant de santé | `Source/FactoryGame/Public/FGHealthComponent.h` |
| Spawner | `Source/FactoryGame/Public/Creature/FGCreatureSpawner.h` |
| Actions (attaques, etc.) | `Source/FactoryGame/Public/Creature/Actions/*.h` + `Creature/FGCreatureAction.h`, `Creature/FGAction.h` |
| Familles / factions | `Source/FactoryGame/Public/Creature/FGCreatureFamily.h` |
| Loot attaché / au kill | `Source/FactoryGame/Public/Creature/FGAttachedLootComponent.h`, `Creature/FGLootSettings.h` |
| Descripteur d'objet créature | `Source/FactoryGame/Public/Creature/FGCreatureDescriptor.h` |
| Anim instance | `Source/FactoryGame/Public/FGCreatureAnimInstance.h` |
| Sous-système global | `Source/FactoryGame/Public/FGCreatureSubsystem.h` |
| Assets Blueprint de base | `Content/FactoryGame/Prototype/Exploration/Creatures/` |
| Créatures concrètes (Hog/Spitter/…) | `Content/FactoryGame/Character/Creature/Enemy/` et `.../Wildlife/` |

---

## 2. Arbre de hiérarchie des classes

```
UObject
└── AActor
    └── APawn
        └── ACharacter                                  (Unreal)
            └── AFGCharacterBase                         FGCharacterBase.h
                │   + IFGSaveInterface, IFGClearanceInterface, IFGUnsafePawnRelocationInterface
                │   Santé, dégâts, ragdoll, fall damage, sons/VFX de hit
                │
                └── AFGCreature   (Abstract)             Creature/FGCreature.h
                    │   Créature PASSIVE de base : IA, perception, actions,
                    │   états comportementaux, stun, aggro, spawn/despawn, familles
                    │
                    └── AFGEnemy  (Abstract)             Creature/Enemy/FGEnemy.h
                        │   Créature AGRESSIVE (ne fait qu'un ctor spécifique ;
                        │   toute la logique vit dans AFGCreature / le controller)
                        │
                        └── (classes concrètes définies en BLUEPRINT, pas en C++)
                             ex: Char_Hog, Char_Stinger, BPC_Spitter_Alpha, ...

Contrôleur (branche séparée) :
AController
└── AAIController                                        (Unreal)
    └── AFGCreatureController                            AI/FGCreatureController.h
        └── (controllers concrets en Blueprint : BP_HogController, BP_StingerController, ...)

Cas spéciaux (Hatcher — NE dérivent PAS de AFGCreature) :
AActor
├── AFGStaticReplicatedActor
│   └── AFGCrabHatcher                                   Creature/Enemy/FGCrabHatcher.h
│         (le "cocon" fixe qui pond des bébés crabes)
└── AFGFlyingBabyCrab                                    Creature/Enemy/FGFlyingBabyCrab.h
      (le bébé crabe projeté ; simple AActor, pas un ACharacter)
```

**Point clé pour un mob custom :** il n'existe **pas** de classes C++ `AFGHog`, `AFGSpitter`, etc. dans ce dépôt. Les créatures concrètes du jeu (Hog, Spitter, Stinger, Space Rabbit, Beetle…) sont des **Blueprints** qui héritent de `AFGCreature` ou `AFGEnemy`. Votre mob custom suivra le même modèle : un Blueprint dérivé de `AFGEnemy` (agressif) ou `AFGCreature` (passif).

---

## 3. Classes clés en détail

### 3.1 `AFGCharacterBase`
- **Fichier :** `Source/FactoryGame/Public/FGCharacterBase.h:94`
- **Hérite de :** `ACharacter`, `IFGSaveInterface`, `IFGClearanceInterface`, `IFGUnsafePawnRelocationInterface`
- **Rôle :** socle commun à tous les personnages (joueur ET créatures). Gère la santé, la prise de dégâts, le ragdoll, les dégâts de chute, les effets de pas et les sons/particules de hit/mort.
- **Éléments importants :**
  - `mHealthComponent` → `GetHealthComponent()` (`:210`) : chaque personnage possède un `UFGHealthComponent`.
  - `TakeDamage(...)` (`:108`), `Died(AActor*)` (`:147`), `ReceiveDied()` (BlueprintImplementableEvent, `:151`).
  - Événements Blueprint : `NotifyOnTakeDamage`, `NotifyOnTakePointDamage`, `NotifyOnWeakspotHit`, `NotifyOnTakeRadialDamage` (`:154`–`:187`).
  - `RagdollCharacter(bool)` (`:268`), `CalculateFallDamage(float)` (`:199`), `mFallDamageDamageType`.
  - Sons/VFX : `GetTakeDamageSound()`, `GetDeathSound()`, `GetTakeDamageParticle()`.

### 3.2 `AFGCreature` (Abstract) — LE cœur du système
- **Fichier :** `Source/FactoryGame/Public/Creature/FGCreature.h:228`
- **Hérite de :** `AFGCharacterBase`
- **Rôle :** base de **toutes** les créatures. Commentaire du code : *« Base class for passive creatures in the game, see AFGEnemy for aggressive creatures. »* Contient l'essentiel de la config IA, même pour les ennemis.
- **Groupes de propriétés `EditAnywhere` importants** (toutes dans le header ci-dessus) :

  **IA / navigation**
  - `mBehaviorTree` (`:548`) : le Behavior Tree principal exécuté par le controller.
  - `mOverrideBehaviorTrees` (`:556`) : arbres alternatifs par état (`FCreatureBehaviorOverride`).
  - `mNavAgentName` (`:520`), `mNavBoundsScale` (`:524`), `mNavigationGenerationRadius` (`:532`), `mNavigationRemovalRadius` (`:536`).
  - `mRoamingDistance` / `mRoamingWaitTime` (`:540`/`:544`) : errance.

  **Perception** (`mPerceptionSettings`, struct `FFGCreaturePerceptionSettings`, `:560`)
  - `SightConfig` (`UAISenseConfig_Sight`), `ImmediateVisibilityRadius`, `HearingConfig` (`UAISenseConfig_Hearing`).
  - `mNoiseTypesToInvestigate` (`:552`) : bruits à investiguer.

  **Aggro / agressivité**
  - `mMaximumAggroLevel` (`:595`), `mAggroFightThreshold` (`:599`) : seuil de passage en combat.
  - `mAggroGainRate` (`:615`), `mAggroReductionRate` (`:619`).
  - `mAggroGainRateCurve` (`:607`) et `mVisibilityGainRateCurve` (`:611`) : courbes de gain d'aggro/visibilité selon la distance.
  - `mIsPassiveCreature` (`:659`) : **si true, la créature ne peut aggro sur rien** (voir `IsPassiveCreature()`).

  **Stress / fuite**
  - `mFleeStressThreshold` (`:564`, négatif = ne fuit jamais), `mStressReductionRate` (`:568`), `mUnreachableTargetDamageStressMultiplier` (`:572`).
  - `mStimuliStressAccumulators` (`:591`, `UFGStimulusAccumulator`) et `mDamageTypeStressAccumulators` (`:603`, `UFGDamageTypeAccumulator`).

  **États & actions**
  - `mDisabledBehaviorStates` (`:576`) et `mCurrentBehaviorState` (`:580`) — voir enum `ECreatureState` (`:100` : `Roam`, `Alert`, `Fight`, `Flee`, `Investigate`).
  - `mCreatureActionsSetup` (`:584`, `TArray<FCreatureAction>`) : les actions disponibles par état.
  - `mCreatureActionInterrupts` (`:587`, `TArray<FCreatureActionInterrupt>`) : interruptions.

  **Stun** (`:702`–`:727`)
  - `mCanBeStunned`, `mCanBeStunnedByDamage`, `mStunDamageThreshold`, `mStunDamageDuration`, `mStunDamageCooldownDuration`, `mStunDamageReductionRate`. API : `BeginStun(float)` / `EndStun()`.

  **Spawn / persistance**
  - `mIsPersistent` (`:655`), `mSpawnDistance` (`:691`), `mDespawnDistance` (`:695`), `mDayTimePctCountAsNight` (`:687`).

  **Mouvement**
  - `mMoveSpeedData` (`:643`, `TArray<FMoveSpeedPair>`) : associe `EMoveSpeed` (Walk/Run/Sprint, enum `:32`) à une vitesse. API : `SetMoveSpeed(EMoveSpeed)` (`:341`).
  - `mDefaultRotationRate` (`:736`), `mCombatRotationRate` (`:739`).

  **Loot / nourriture / famille / divers**
  - `mItemToDrop` (`:639`, `TSubclassOf<AFGItemPickup>`), `SpawnDeathItem()` (`:345`).
  - `mCreatureFood` (`:646`) : ce que la créature mange (apprivoisement).
  - `mCreatureFamily` (`:623`, `TSubclassOf<UFGCreatureFamily>`).
  - `mPassiveHealthRegen` (`:667`).
  - **Arachnophobie** : `mIsArachnid` (`:631`), `mArachnophobiaModeMaterials` (`:627`), `ConfigureArachnophobiaMode(bool)` — à renseigner si votre mob est une araignée.

### 3.3 `AFGEnemy` (Abstract)
- **Fichier :** `Source/FactoryGame/Public/Creature/Enemy/FGEnemy.h:13`
- **Hérite de :** `AFGCreature`
- **Rôle :** marqueur pour les créatures **agressives**. Le header ne déclare qu'un constructeur spécifique — toute la logique (aggro, combat) est déjà dans `AFGCreature` et le controller. Concrètement, dériver d'`AFGEnemy` = « je suis un mob hostile » (config aggro activée, `mIsPassiveCreature = false`).

### 3.4 `AFGCreatureController`
- **Fichier :** `Source/FactoryGame/Public/AI/FGCreatureController.h:149`
- **Hérite de :** `AAIController`
- **Rôle :** cerveau runtime de la créature. Possède le Blackboard, fait tourner le Behavior Tree, gère la perception, l'aggro, le stress, le ciblage, la sélection d'actions et les transitions d'état.
- **API notable :**
  - Ciblage : `GetCurrentTarget()` / `SetCurrentTarget()` (`:207`/`:212`), `GetHighestAggroTarget`, `GetClosestTarget`, `GetRandomWeightedTarget`, `GetNearestAlertTarget` (`:230`–`:248`).
  - Aggro : `GetAggroForTarget`, `SetAggroForTarget`, `ModifyAggroForTarget`, `NullifyAllAggro` (`:258`–`:280`).
  - Hostilité : `CanBeHostileTowards(actor)` (`:196`), `IsActorConsideredThreat` (`:200`, BlueprintNativeEvent surchargeable), `IsValidTarget` (`:204`).
  - Stress/fuite : `GetStressLevel`, `SetStressLevel`, `ModifyStressLevel`, `IsFleeing()` (`:192`–`:307`).
  - États : `GetCurrentCreatureState()`, `GetDesiredCreatureState()`, `SetCurrentCreatureState()` (`:182`–`:346`).
  - Actions : `GetCurrentAction()`, `OnActionSelectionComplete()` (`:314`/`:321`).
  - Événements Blueprint utiles à surcharger : `OnCreatureStateChanged`, `OnTargetPerceptionUpdated`, `OnPawnTakeDamage`, `OnCreatureTakeAnyDamage`, `OnNoisePerceived`, `OnTargetVisibilityChanged`, `CanBeAlertedByTarget` (`:333`–`:387`).
  - Délégués : `mOnCreatureStateChanged`, `mOnCreatureTargetChanged`, `mOnCreatureCurrentActionChanged`, `mOnNoisePerceived`, `mOnActionSelectionComplete` (`:442`–`:463`).

### 3.5 `UFGHealthComponent`
- **Fichier :** `Source/FactoryGame/Public/FGHealthComponent.h:25`
- **Hérite de :** `UActorComponent`, `IFGSaveInterface`
- **Rôle :** santé & réception des dégâts. Attaché par `AFGCharacterBase`.
- **Propriétés :** `mMaxHealth` (`:181`), `mCurrentHealth` (`:185`), `mRespawnHealthFactor` (`:189`), `mDamageTypeModifiers` (`:177`, résistances/faiblesses par type de dégât).
- **API :** `GetCurrentHealth()` (`:83`), `GetMaxHealth()` (`:87`).

### 3.6 `UFGCreatureMovementComponent`
- **Fichier :** `Source/FactoryGame/Public/Creature/FGCreatureMovementComponent.h:14`
- **Hérite de :** `UCharacterMovementComponent`
- **Rôle :** mouvement spécifique aux créatures (au-dessus du CMC standard d'Unreal). Récupérable via `AFGCreature::GetCreatureCharacterMovement()` (`FGCreature.h:273`). Les vitesses effectives sont pilotées par `mMoveSpeedData` + `SetMoveSpeed()`.

### 3.7 `AFGCreatureSpawner`
- **Fichier :** `Source/FactoryGame/Public/Creature/FGCreatureSpawner.h:53`
- **Hérite de :** `AActor`, `IFGSaveInterface`
- **Rôle :** placé dans le niveau, il fait apparaître les créatures et les gère (recouplage, respawn).
- **Propriétés :** `mCreatureClass` (`:197`, la classe de créature à spawner), `mCreatureClassArachnidOverride` (`:201`), `mNumberOfCreatures` (`:205`), `mCanSpawnDuringDay` / `mCanSpawnDuringNight` (`:209`/`:213`), `mSpawnRadius` (`:217`), `mSplines` (`:229`, patrouille), `mAttachedItemLootTable` (`:233`), `mSpawnDistanceOverride` / `mDespawnDistanceOverride` (`:241`/`:245`), `mRespawnTimeIndays` (`:263`, `-1` = jamais).
- **Asset :** `Content/FactoryGame/Character/Creature/BP_CreatureSpawner.uasset`.

### 3.8 Actions — le système d'attaques et de comportements ponctuels
Hiérarchie (tous sous `Source/FactoryGame/Public/Creature/`) :

```
UFGAction                              FGAction.h:39           (base, tickable)
└── UFGCreatureAction                  FGCreatureAction.h:55
    └── UFGCreatureActionAnimatedBase  Actions/FGCreatureActionAnimatedBase.h:16
        ├── UFGCreatureActionAnimated  Actions/FGCreatureActionAnimated.h:14
        │   ├── UFGCreatureActionMeleeAttack   Actions/FGCreatureActionMeleeAttack.h:26
        │   ├── UFGCreatureActionAmmoAttack    Actions/FGCreatureActionAmmoAttack.h:18   (attaque à distance / projectile)
        │   ├── UFGCreatureActionRoar          Actions/FGCreatureActionRoar.h:14
        │   ├── UFGCreatureActionPull          Actions/FGCreatureActionPull.h:14
        │   └── UFGCreatureActionSpawnActor    Actions/FGCreatureActionSpawnActor.h:41
        ├── UFGCreatureActionCharge    Actions/FGCreatureActionCharge.h:15
        │   └── UFGCreatureActionProjectileCharge  Actions/FGCreatureActionProjectileCharge.h:17
        ├── UFGCreatureActionLeapAttack Actions/FGCreatureActionLeapAttack.h:14
        │   └── UFGCreatureActionLeapGrabAttack   Actions/FGCreatureActionLeapGrabAttack.h:14
        └── UFGCreatureActionForwardJump Actions/FGCreatureActionForwardJump.h:14

Scoring/tests des actions :
UFGActionScorer / UFGActionScorerCompound   Actions/FGActionScorer.h:61, FGActionScorerCompound.h:14
UFGActionTest                               Actions/FGActionScorer.h:13
```

**`UFGCreatureActionMeleeAttack`** (`Actions/FGCreatureActionMeleeAttack.h`) propriétés `EditDefaultsOnly` : `mAttackRange` (`:71`), `mMinRange` (`:75`), `mAttackAngle` (`:79`, 0–360°), `mRotationRate` (`:83`), `mKnockbackAmount` (`:87`), `mVerticalKnockbackAmount` (`:91`), `mDamageTypes` (`:95`, `TArray<UFGDamageType>`).

**`UFGCreatureActionAmmoAttack`** (attaque à distance, `Actions/FGCreatureActionAmmoAttack.h`) : `mAmmoType` (`:48`, `UFGAmmoType`), `mPredictTargetLocation` (`:52`), `mProjectileFiringSocketName` (`:64`, socket du squelette), `mLocalFiringOffsetLocation` (`:68`), `mLaunchAngleOffset` (`:72`), `mProjectileScale` (`:80`), etc.

Les actions se branchent via `mCreatureActionsSetup` sur la créature, chaque `FCreatureAction` étant liée à un masque d'états `ECreatureState` (ex. n'attaquer qu'en état `Fight`).

### 3.9 `UFGCreatureFamily` — factions / relations entre espèces
- **Fichier :** `Source/FactoryGame/Public/Creature/FGCreatureFamily.h:22`
- **Rôle :** définit qui est ami/neutre/hostile envers qui. Enum `ECreatureFamilyHostility` : `Neutral` / `Friendly` / `Hostile` (`:11`).
- **Propriétés :** `mFamilyHostility` (`:35`, map famille→hostilité), `mDefaultResponse` (`:39`). API : `GetHostilityTowards(otherFamily)` (`:30`).

### 3.10 Loot
- **`UFGAttachedLootComponent`** (`Creature/FGAttachedLootComponent.h:13`, `USceneComponent` + `IFGSaveInterface`) : loot physiquement attaché à la créature (ex. objet à récupérer sur le corps). Alimenté par `mAttachedItemLootTable` du spawner.
- **`UFGLootSettings`** (`Creature/FGLootSettings.h:14`) : réglages de loot.
- Loot « simple » au kill : `mItemToDrop` + `SpawnDeathItem()` sur `AFGCreature`.

### 3.11 Cas particuliers : Hatcher / bébés crabes
- **`AFGCrabHatcher`** (`Creature/Enemy/FGCrabHatcher.h:16`) : hérite de `AFGStaticReplicatedActor` (**pas** `AFGCreature`) — c'est le « nid » fixe. Propriétés : `mBabySpawnCenterOffset`, `mBabySpawnExtent`, `mBabySpawnImpulse`. Méthode `SpawnBabyCrab()`.
- **`AFGFlyingBabyCrab`** (`Creature/Enemy/FGFlyingBabyCrab.h:12`) : hérite directement de `AActor` — projectile vivant éjecté par le hatcher.
- Assets : `Content/FactoryGame/Character/Creature/Enemy/CrabHatcher/Char_CrabHatcher.uasset`, `Char_BigCrabHatcher.uasset`.

### 3.12 Autres pièces utiles
- **`UFGCreatureDescriptor`** (`Creature/FGCreatureDescriptor.h:15`, hérite de `UFGItemDescriptor`) : « fiche » de la créature (scanner, MAM, UI). Voir les `Desc_*` dans `Content/.../CreatureDescriptors/`.
- **`FGCreatureAnimInstance`** (`Source/FactoryGame/Public/FGCreatureAnimInstance.h`) : classe d'AnimBP de créature — c'est ici que se branche votre rig Blender.
- **`FGCreatureSubsystem`** (`Source/FactoryGame/Public/FGCreatureSubsystem.h`) : registre global des créatures (optimisation, enable/disable à distance, persistance).
- **`FGAISystem`**, **`FGAIPerceptionComponent`** (`Source/FactoryGame/Public/AI/`) : infra IA globale et perception.

---

## 4. Tableau des comportements disponibles

| Comportement | Classe / composant responsable | Comment l'activer / configurer |
|---|---|---|
| Santé & dégâts | `UFGHealthComponent` (`FGHealthComponent.h`) | `mMaxHealth`, `mDamageTypeModifiers` (résistances) ; ajouté par `AFGCharacterBase` |
| Régénération passive | `AFGCreature::mPassiveHealthRegen` | valeur > 0 |
| Mort + loot | `AFGCreature::mItemToDrop` + `SpawnDeathItem()` | définir la classe de pickup |
| Loot attaché au corps | `UFGAttachedLootComponent` + spawner `mAttachedItemLootTable` | ajouter le composant, remplir la table |
| IA (behavior tree) | `AFGCreature::mBehaviorTree` piloté par `AFGCreatureController` | assigner un `UBehaviorTree` (base : `BB_CreatureBehavior`) |
| BT alternatif par état | `AFGCreature::mOverrideBehaviorTrees` | `FCreatureBehaviorOverride` (états + arbre) |
| Perception (vue/ouïe) | `mPerceptionSettings` (`FFGCreaturePerceptionSettings`) | `SightConfig`, `HearingConfig`, `ImmediateVisibilityRadius` |
| Passif vs agressif | `AFGCreature::mIsPassiveCreature` / dériver d'`AFGEnemy` | `true` = jamais d'aggro ; `AFGEnemy` = hostile |
| Aggro / ciblage | `AFGCreature` (mAggro*) + `AFGCreatureController` | `mMaximumAggroLevel`, `mAggroFightThreshold`, `mAggroGainRate`, `mAggroGainRateCurve` |
| Portée de vision / gain | `mVisibilityGainRateCurve`, `ImmediateVisibilityRadius` | courbe + rayon |
| Hostilité entre espèces | `UFGCreatureFamily` (`mCreatureFamily`) | map de `ECreatureFamilyHostility` |
| Errance / patrouille | `mRoamingDistance`, `mRoamingWaitTime` ; splines via spawner `mSplines` / `AFGSplinePath` | régler intervalles ; assigner splines |
| Fuite (peur) | `mFleeStressThreshold`, stress accumulators | seuil ≥ 0 pour fuir ; `< 0` = ne fuit jamais |
| Stress | `UFGStimulusAccumulator`, `UFGDamageTypeAccumulator` | listes `mStimuliStressAccumulators`, `mDamageTypeStressAccumulators` |
| Attaque mêlée | `UFGCreatureActionMeleeAttack` | dans `mCreatureActionsSetup`, régler `mAttackRange`, `mAttackAngle`, `mDamageTypes`, `mKnockbackAmount` |
| Attaque distance | `UFGCreatureActionAmmoAttack` / `UFGCreatureActionProjectileCharge` | `mAmmoType`, socket de tir, prédiction de cible |
| Charge | `UFGCreatureActionCharge` | action + courbes de turn rate |
| Bond / saut | `UFGCreatureActionLeapAttack`, `UFGCreatureActionForwardJump`, `UFGCreatureActionLeapGrabAttack` | ajouter aux actions |
| Rugissement | `UFGCreatureActionRoar` | action animée |
| Ponte / invocation | `UFGCreatureActionSpawnActor` ; `AFGCrabHatcher` | action de spawn / pattern hatcher |
| Vitesses de mvt | `UFGCreatureMovementComponent` + `mMoveSpeedData` | paires `EMoveSpeed`→vitesse, `SetMoveSpeed()` |
| Rotation combat/défaut | `mDefaultRotationRate`, `mCombatRotationRate` | valeurs en °/s |
| Stun | `AFGCreature` (mStun*) | `mCanBeStunned`, `mStunDamageThreshold`, `BeginStun()/EndStun()` |
| Spawn jour/nuit | `AFGCreatureSpawner` | `mCanSpawnDuringDay/Night`, `mDayTimePctCountAsNight` |
| Spawn / respawn | `AFGCreatureSpawner` | `mCreatureClass`, `mNumberOfCreatures`, `mSpawnRadius`, `mRespawnTimeIndays` |
| Persistance monde | `AFGCreature::mIsPersistent` + `FGCreatureSubsystem` | `SetIsPersistent()` ; distances spawn/despawn |
| Apprivoisement | `mCreatureFood`, `IsTamed()`, `GetAmountToEatWhenTamed()` | ex. Space Rabbit (`BTD_SpaceRabbit_IsTamed`) |
| Mode arachnophobie | `mIsArachnid`, `mArachnophobiaModeMaterials`, `ConfigureArachnophobiaMode()` | remplir si créature type araignée |
| Animation (rig Blender) | `FGCreatureAnimInstance` | AnimBP dérivée + Skeletal Mesh |
| Scanner / MAM / UI | `UFGCreatureDescriptor` | créer un `Desc_*` |

---

## 5. Assets Blueprint : points de départ

**Bases génériques** (`Content/FactoryGame/Prototype/Exploration/Creatures/`) :
- `BP_Creature.uasset` — Blueprint créature de base (dérive de `AFGCreature`).
- `BP_CreatureController.uasset` — controller de base (dérive de `AFGCreatureController`).
- `BB_CreatureBehavior.uasset` — Behavior Tree de référence.
- `Curve_CreatureAggroGain.uasset`, `Curve_CreatureVisibilityGain.uasset` — courbes à réutiliser.
- `BP_CreatureNavFilter.uasset`, `BP_CreatureNavFilterNoWater.uasset` — filtres de navigation.

**Créatures concrètes à étudier / copier** (`Content/FactoryGame/Character/Creature/`) :
- Agressives (`Enemy/`) : `Hog/Char_Hog` (+ `BP_HogController`, actions `BPCA_HogDefaultCharge`, `BPCA_HogPlowCharge`, `BP_HogRockThrowProjectile`), `Stinger/Char_Stinger` (+ `BP_StingerController`), `Spitter/BPC_Spitter_Alpha` et déclinaisons `SpitterAquatic/Desert/Forest`, `CrabHatcher/Char_CrabHatcher` & `Char_BigCrabHatcher`.
- Passives (`Wildlife/`) : `SpaceRabbit/Char_SpaceRabbit` (apprivoisable), `Beetle/Char_Beetle`, `SpaceGiraffe/Char_SpaceGiraffe`, `NonFlyingBird/Char_NonFlyingBird` (+ son BB/BTS), `Manta/BP_Manta`.
- Spawner : `BP_CreatureSpawner.uasset`.

---

## 6. Pour créer votre mob custom

### 6.1 Choisir la classe parente
- **Mob agressif** (attaque le joueur) → Blueprint dérivé de **`AFGEnemy`** (via `BP_Creature` ou directement). Régler `mIsPassiveCreature = false`, configurer aggro + au moins une action d'attaque.
- **Mob passif / faune** (fuit ou ignore) → Blueprint dérivé de **`AFGCreature`** avec `mIsPassiveCreature = true`. Éventuellement `mFleeStressThreshold ≥ 0` pour qu'il fuie.
- **Cas nid/essaim** → s'inspirer du couple `AFGCrabHatcher` + `AFGFlyingBabyCrab` ou de l'action `UFGCreatureActionSpawnActor`.

### 6.2 Composants / assets à brancher
1. **Controller** : dériver un Blueprint de `AFGCreatureController` (ou réutiliser `BP_CreatureController`) et l'assigner au pawn (AI Controller Class).
2. **Behavior Tree** : `mBehaviorTree` (partir de `BB_CreatureBehavior`), + overrides par état si besoin.
3. **Santé** : régler `mMaxHealth` et `mDamageTypeModifiers` sur le `UFGHealthComponent` (déjà présent via `AFGCharacterBase`).
4. **Perception** : renseigner `SightConfig` / `HearingConfig` dans `mPerceptionSettings`.
5. **Aggro** (si ennemi) : `mMaximumAggroLevel`, `mAggroFightThreshold`, `mAggroGainRate`, `mAggroGainRateCurve`, `mVisibilityGainRateCurve`.
6. **Actions** : remplir `mCreatureActionsSetup` avec des `UFGCreatureActionMeleeAttack` / `...AmmoAttack` / `...Charge` / `...LeapAttack`, chacune associée à `ECreatureState::CS_Fight` (ou autre).
7. **Mouvement** : peupler `mMoveSpeedData` (Walk/Run/Sprint) et régler `mDefaultRotationRate` / `mCombatRotationRate`.
8. **Loot** : `mItemToDrop` (drop simple) et/ou `UFGAttachedLootComponent`.
9. **Famille** (optionnel) : créer un `UFGCreatureFamily` et l'assigner à `mCreatureFamily` pour gérer les relations inter-espèces.
10. **Spawn** : placer un `AFGCreatureSpawner` dans le niveau, `mCreatureClass = votre Blueprint`, régler jour/nuit, radius, respawn.
11. **Descripteur** (optionnel) : `UFGCreatureDescriptor` pour le scanner/MAM.

### 6.3 Workflow Blender → Unreal → Blueprint/C++
1. **Blender** : modéliser, rigger (squelette humanoïde/quadrupède au choix), skinner, exporter en **FBX** (mesh + armature + animations). Nommer proprement les os (les actions de tir utilisent des **sockets/bones** nommés, ex. `mProjectileFiringSocketName`).
2. **Import Unreal (éditeur SML)** : importer le FBX → génère un **Skeletal Mesh** + un **Skeleton** + les **AnimSequences**. Créer les sockets nécessaires (bouche pour les projectiles, points de hit).
3. **AnimBlueprint** : créer une AnimBP dérivée de **`FGCreatureAnimInstance`** et brancher les états d'animation (idle/marche/attaque/mort).
4. **Blueprint de créature** : créer un BP enfant de `AFGEnemy` (ou `AFGCreature`), assigner le Skeletal Mesh + l'AnimBP, puis configurer toutes les propriétés de la §6.2. Les **Notifies** d'animation (ex. `FGAnimNotify_CreatureSound`, notifies de « hit frame » sur les attaques) déclenchent les effets aux bons moments.
5. **Controller + BT** : assigner le controller et le behavior tree.
6. **Test** : placer un spawner (ou l'acteur directement) dans un niveau et tester in-game.

> **Remarque C++ vs Blueprint (préférence code-first) :** vous *pouvez* créer une sous-classe C++ de `AFGEnemy` dans un module SML pour votre logique custom, puis un Blueprint enfant pour les assets visuels. Mais notez que **le jeu lui-même n'a aucune sous-classe C++ concrète de créature** — Hog/Spitter/Stinger sont 100 % Blueprint par-dessus `AFGCreature`/`AFGEnemy`. Le système d'**Actions** (`UFGCreatureAction`) et d'**overrides de Behavior Tree** est justement conçu pour éviter d'écrire du C++ : composez le comportement via des actions + BT + `UPROPERTY` plutôt que du code. Pour de la logique vraiment spécifique, sous-classer `UFGCreatureAction` (ou `AFGCreatureController`) est le point d'extension le plus propre.

---

## 7. Récapitulatif des classes principales trouvées

| Classe | Fichier | Rôle |
|---|---|---|
| `AFGCharacterBase` | `FGCharacterBase.h:94` | Socle personnage (santé, dégâts, ragdoll) |
| `AFGCreature` | `Creature/FGCreature.h:228` | Créature de base (IA, perception, actions, stun, aggro) |
| `AFGEnemy` | `Creature/Enemy/FGEnemy.h:13` | Créature agressive (marqueur) |
| `AFGCreatureController` | `AI/FGCreatureController.h:149` | Cerveau IA (BT, ciblage, aggro, stress) |
| `UFGHealthComponent` | `FGHealthComponent.h:25` | Santé & résistances |
| `UFGCreatureMovementComponent` | `Creature/FGCreatureMovementComponent.h:14` | Mouvement créature |
| `AFGCreatureSpawner` | `Creature/FGCreatureSpawner.h:53` | Apparition / respawn |
| `UFGCreatureAction` (+ sous-classes) | `Creature/FGCreatureAction.h:55`, `Creature/Actions/*.h` | Attaques & comportements ponctuels |
| `UFGCreatureFamily` | `Creature/FGCreatureFamily.h:22` | Factions / hostilité inter-espèces |
| `UFGAttachedLootComponent` | `Creature/FGAttachedLootComponent.h:13` | Loot attaché |
| `AFGCrabHatcher` / `AFGFlyingBabyCrab` | `Creature/Enemy/FGCrabHatcher.h:16` / `FGFlyingBabyCrab.h:12` | Nid & bébés crabes (cas spécial) |
| `UFGCreatureDescriptor` | `Creature/FGCreatureDescriptor.h:15` | Fiche objet (scanner/MAM) |
| `FGCreatureAnimInstance` | `FGCreatureAnimInstance.h` | AnimBP créature (rig) |
| `UFGCreatureSubsystem` | `FGCreatureSubsystem.h` | Registre/optimisation global |
