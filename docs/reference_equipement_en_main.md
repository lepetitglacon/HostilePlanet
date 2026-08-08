# Référence — un équipement tenu en main, entièrement en C++

> **Objectif** : la recette complète d'un `AFGEquipment` custom **visible** dans la main, sans
> Blueprint. Sept réglages dont **aucun ne produit d'erreur quand il manque**.
> **Statut** : validé en jeu (2026-08-08, outil de réparation #45)
> **Dernière mise à jour** : 2026-08-08

## Le problème, et pourquoi il coûte cher

`AFGEquipment` ne fournit aucun mesh. Si l'un des sept points ci-dessous manque, l'équipement
**s'équipe, fonctionne, réagit au clic — et reste invisible**. Aucun log, aucun avertissement, aucune
erreur de compilation. On peut y passer une journée à changer une variable à la fois.

La doc SML ne couvre pas le sujet (115 pages, aucune sur les équipements). Ce document existe pour
que ça n'arrive qu'une fois.

**La source de vérité : [BulkUpgrade](https://github.com/tazzvinnie/BulkUpgrade)**, un mod dont
l'outil tenu en main est visible et dont le code est public. Son `Content/` ne contient **aucun
Blueprint** — un mesh et deux icônes. Tout le reste est dans `ABulkUpgradeEquipment`. C'est la
preuve qu'un équipement custom se fait entièrement en C++, et le modèle qu'on a copié.

## Les sept points

| # | Réglage | Valeur type | Ce qui casse sans lui |
|---|---|---|---|
| 1 | `mEquipmentSlot` | `ES_ARMS` | pas tenu en main (`ES_HANDS` n'existe pas) |
| 2 | `mDefaultEquipmentActions` | `PrimaryFire` | `HandleDefaultEquipmentActionEvent` jamais appelé |
| 3 | `mNeedsDefaultEquipmentMappingContext` | `true` | l'entrée n'est pas routée : **le clic ne fait rien** |
| 4 | `mAttachSocket` | `hand_rSocket` | rien ne s'accroche à la main |
| 5 | **Mobilité `Movable`** sur le root **et** le mesh | — | composant `Static` par défaut : il ne suit pas un personnage qui bouge |
| 6 | `USkeletalMeshComponent` + `SetAnimationMode(AnimationSingleNode)` | — | un `UStaticMeshComponent` ne s'affiche **ni en 1ʳᵉ ni en 3ᵉ** personne |
| 7 | `mEquipMontage` + les poses de repos | montages 1P/3P | les bras restent dans leur **pose par défaut** — l'outil est tenu par personne |

Plus deux détails de matériaux :

- **3P** : poser chaque slot explicitement (`SetMaterial(0)`, `(1)`, `(2)`…).
- **1P** : `mComponentNameToFirstPersonMaterials`, indexée par **nom de composant**, avec **autant
  d'entrées que le mesh a de slots**. Un remap incomplet ne s'applique pas.

## Le huitième point, côté descriptor : `mCanBeDiscarded = false`

Les sept réglages ci-dessus rendent l'outil **visible**. Il reste un piège qui, lui, le fait
**disparaître pour de bon** — et il vit dans le descriptor, pas dans l'équipement.

`mCanBeDiscarded` autorise le **slot poubelle** de l'inventaire, et c'est précisément là que tombe un
item qu'on fait glisser hors de la fenêtre. À `true`, sortir l'outil de son sac ne le **pose pas au
sol** : le jeu le **détruit**, sans confirmation, sans message, sans retour possible. Il faut le
refabriquer. Ça ressemble à un despawn, ce n'en est pas un — c'est le comportement nominal du jeu.

La doc SML tranche pour les outils
([item.md](sml-dev-docs/pages/BeginnersGuide/SimpleMod/item.md)) : « *We'll uncheck it so that you
can't throw the item into the trashcan — Ficsit does not waste!* »

**Règle : un équipement ⇒ `false`. Un consommable qu'on refait par lots (le kit de maintenance)
⇒ `true`.** Le test : glisser l'objet hors de l'inventaire ; il doit **revenir** dans le sac.

## Le piège des propriétés privées → AccessTransformers

Les cinq poses de repos sont **`private`** dans `AFGEquipment` :

```
mIdlePoseAnimation   mIdlePoseAnimation3p   mCrouchPoseAnimation3p
mSlidePoseAnimation3p   mAttachmentIdleAO
```

SML a le mécanisme officiel pour ça. Dans [`Config/AccessTransformers.ini`](../Config/AccessTransformers.ini) :

```ini
[AccessTransformers]
Friend=(Class="AFGEquipment", FriendClass="AHP_RepairTool")
```

> ⚠️ **Un AccessTransformer force la régénération de tous les headers du jeu.** Le build passe de
> 20 s à ~70 s, et le premier essai s'est fait **tuer par manque de mémoire** (code 137) sur une
> machine à 14 Go dont 6 disponibles. Fermer ce qui traîne, ou lancer le build en fond.

## Le squelette du constructeur

L'implémentation complète et commentée est dans
[HP_RepairTool.cpp](../Source/HostilePlanet/Private/Integrity/HP_RepairTool.cpp). L'ossature :

```cpp
mEquipmentSlot = EEquipmentSlot::ES_ARMS;
mArmAnimation = EArmEquipment::AE_Generic1Hand;
mAttachSocket = TEXT("hand_rSocket");
mNeedsDefaultEquipmentMappingContext = true;
mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
SceneRoot->SetMobility(EComponentMobility::Movable);   // ⚠️
SetRootComponent(SceneRoot);

ToolMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RepairTool_skl"));
ToolMesh->SetMobility(EComponentMobility::Movable);    // ⚠️
ToolMesh->SetupAttachment(SceneRoot);
ToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
ToolMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
// puis : mesh, matériaux 3P, table 1P, mEquipMontage, poses de repos
```

## Assets : emprunter un ensemble cohérent

On a pris **la carcasse entière du scanner d'objets** — `SK_ObjectScanner_01`, ses trois matériaux
(3P et 1P), ses montages d'équipement et ses poses. Emprunter un ensemble *complet* évite de
chercher, mesh par mesh, quelles animations existent pour lui.

> 💡 **Les assets du jeu dans le starter project sont des placeholders vides** (15-36 Ko, cf.
> [ReuseGameFiles.md](sml-dev-docs/pages/ReuseGameFiles.md)) : seuls comptent leur nom, leur chemin
> et leur type. Le viewport de l'éditeur ne montre donc rien d'exploitable — inutile d'espérer y
> placer un mesh à la souris. La vraie géométrie n'arrive qu'au lancement du jeu.
>
> BulkUpgrade, lui, **embarque son mesh extrait du jeu** (1,46 Mo) et ne garde le chemin du jeu
> qu'en repli. Chez nous la simple référence a suffi ; si un jour un mesh reste invisible malgré les
> sept points, c'est la piste suivante (extraction via FModel, cf.
> [ExtractGameFiles.md](sml-dev-docs/pages/ExtractGameFiles.md)).

## Diagnostiquer quand ça ne s'affiche pas

Une surcharge de `Equip()` qui écrit dans `FactoryGame.log` fait gagner des heures. Ce qu'il faut
sortir, dans cet ordre :

1. **La classe réelle** (`GetClass()->GetName()`) — une coquille BP donne `..._C`.
2. **Tous les composants** avec leur classe — pas seulement les primitives.
3. **Le parent d'attache et le socket** — `CharacterMesh0` + `hand_rSocket` = l'attache est bonne.
4. **Le rayon englobant en cm** et les drapeaux (`IsVisible`, `bHiddenInGame`, `bOwnerNoSee`,
   `bOnlyOwnerSee`) — départage « trop petit » de « masqué ».

```bash
grep "\[HP\]\[diag\]" "/home/esteban/Games/Heroic/Prefixes/Satisfactory/pfx/drive_c/users/steamuser/AppData/Local/FactoryGame/Saved/Logs/FactoryGame.log"
```

> ⚠️ **Une variable à la fois.** On a perdu une mesure en changeant le composant en même temps qu'on
> instrumentait : le diagnostic détaillé n'a jamais eu de composant à décrire.

## Ce qui a été essayé et écarté

| Piste | Pourquoi écartée |
|---|---|
| Mesh statique créé en C++ | invisible en 1ʳᵉ **et** 3ᵉ personne, sans message |
| Coquille Blueprint avec le mesh | même résultat ; et le viewport ne montre qu'un placeholder |
| `mAttachmentClass` / `AFGEquipmentAttachment` | **supprimé** en Satisfactory 1.x. Toutes les recettes en ligne qui le mentionnent sont périmées |
| `hand_lSocket` (tronçonneuse) | valide, mais c'est un montage deux mains ; `hand_rSocket` pour un outil à une main |

## Références

- [BulkUpgrade](https://github.com/tazzvinnie/BulkUpgrade) — `Source/BulkUpgrade/Private/BulkUpgradeEquipment.cpp`, **le** modèle
- [MicroManage](https://github.com/TwoTwoEleven/MicroManage) — autre `AFGEquipment` en C++, mais sans mesh visible
- [PaniniProjection.md](sml-dev-docs/pages/Modeling/PaniniProjection.md) — pourquoi les matériaux 1P existent
- `Source/FactoryGame/Public/Equipment/FGEquipment.h` · `Source/FactoryGame/Public/CharacterAnimationTypes.h` (`EArmEquipment`)

## Journal

- 2026-08-08 — **huitième point ajouté** : l'outil disparaissait définitivement quand on le glissait
  hors de l'inventaire. Ce n'était pas un despawn mais le slot poubelle, ouvert par
  `mCanBeDiscarded = true`. Corrigé dans `UHP_RepairToolDescriptor`. Le diagnostic temporaire de
  `Equip()` a été retiré au passage, la cause d'invisibilité étant trouvée depuis.
- 2026-08-08 — création puis réécriture complète. Le premier jet concluait « quatre réglages, tout en
  C++ », puis « il faut une coquille BP » : les deux étaient faux. La version validée en jeu vient de
  la lecture de BulkUpgrade, trouvé par Esteban.
