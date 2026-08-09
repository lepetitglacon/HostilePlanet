# Recette — importer le fusil de précision modélisé sous Blender

> **Objectif** : remplacer le placeholder (mesh du Rifle vanilla + lunette assemblée en meshes vanilla) par le fusil custom modélisé sous Blender, lunette intégrée.
> **Statut** : import fait, bascule C++ faite et shippée (16:51) — reste la vérification en jeu
> **Dernière mise à jour** : 2026-08-09

## Contexte

Le fusil `AHP_PrecisionRifle` tourne aujourd'hui sur des emprunts : le mesh squelette
`SK_Rifle_01` du jeu, et une lunette **assemblée en C++** à partir de meshes vanilla (un
segment de conduite pour le tube, deux cylindres pour le réticule). Ça a permis de valider la
visée sans passer par l'éditeur, mais ça impose deux défauts : le canon du mesh vanilla ne
pointe pas vers +X (d'où le fusil de travers), et le tube n'est pas fait pour ça.

Le modèle Blender règle les deux **par construction** : il est modélisé aux conventions dont
notre code a besoin. Voir [visee-scope-fusil-precision.md](visee-scope-fusil-precision.md)
pour le système de visée lui-même.

**Réponse à « BP ou code ? » : tout se fait en code.** Aucun Blueprint n'est nécessaire — le
mod charge déjà son mesh par soft path (`WeaponMeshAsset`, résolu au `BeginPlay`) et pose ses
matériaux par index de slot en C++. Le seul passage obligé par l'éditeur est **l'import du
FBX** : il n'existe pas d'autre moyen de faire entrer un mesh dans le `Content/` du mod.
Une fois l'asset importé, tout le reste est une poignée de valeurs dans le C++.

## Ce que le modèle contient déjà (rien à refaire)

| Élément | Valeur | Pourquoi c'est comme ça |
|---|---|---|
| Unités | métrique, **Unit Scale 1.0**, modélisé en **mètres** | piège d'échelle déjà rencontré sur ce projet : un Unit Scale à 0.01 donne un mesh ~100× trop petit |
| Longueur | 1,23 m | fusil de précision, canon lourd compris |
| Orientation | **canon le long de +X** | notre code de visée oriente le +X du point de visée vers l'œil : avec cette convention, `ScopeMountRotation` reste à zéro, plus rien à compenser |
| **Origine (0,0,0)** | à la **poignée** | c'est le point du mesh qui vient se poser sur `hand_rSocket` — le « grab » |
| Lunette | **intégrée au mesh**, tube creux ouvert aux deux bouts | on regarde à travers ; plus besoin de la lunette assemblée en C++ |
| Réticule | croix fine à l'intérieur du tube, aux 2/3 avant | sur son **propre slot de matériau** pour recevoir un émissif |
| Slots de matériau | **0 = corps**, **1 = réticule** | l'ordre compte : le C++ pose les matériaux par index |
| Skinning | **rigide**, poids 1.0 par pièce | une arme ne se déforme pas ; pas de poids automatiques |

### L'armature

Les os reprennent **les noms du squelette du fusil vanilla** (`Rifle_Skeleton` : `Root`,
`Main_Body`, `barrel`, `laser`, `Magazine`) — le code du jeu désigne des os **par nom**, donc
garder ces noms évite les mauvaises surprises. Deux os s'y ajoutent :

| Os | Position (cm) | Rôle |
|---|---|---|
| `MuzzleSocket` | (91.25, 0, 5.5) | bouche du canon, **+X = direction du tir**. `USkeletalMeshComponent::GetSocketTransform()` accepte un nom de **socket OU d'os** : en nommant un os ainsi, le `mMuzzleSocketName = "MuzzleSocket"` déjà posé en C++ le trouve tel quel — **aucun socket à créer dans l'éditeur** |
| `scope_aim` | (6, 0, 11.5) | centre de l'**oculaire**, +X le long de l'axe optique — le point de visée |

## Fichiers produits

| Fichier | Contenu |
|---|---|
| [fbx/SK_HP_PrecisionRifle.fbx](fbx/SK_HP_PrecisionRifle.fbx) | le mesh + l'armature, prêt à importer (~44 Ko) |
| [fbx/fusil_hp_precision.blend](fbx/fusil_hp_precision.blend) | la scène Blender, pour retoucher le modèle |
| [img/fusil_hp_profil.png](img/fusil_hp_profil.png) · [img/fusil_hp_troisquarts.png](img/fusil_hp_troisquarts.png) | rendus de contrôle |

## Prérequis

- [ ] Worktree `defense-v04` monté (`curl -s localhost:7799/api/state | jq`)
- [ ] Jeu fermé (l'éditeur et le jeu ne cohabitent pas bien)
- [ ] Aucun build en cours : **UnrealBuildTool est un singleton**, un build concurrent fait
      échouer le suivant avec un `Error_SDKNotFound` trompeur (`pgrep -f AutomationTool.dll`)

## Étapes

### Étape 1 — Construire l'éditeur

L'éditeur doit contenir le C++ à jour avant qu'on y importe un asset.

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./build.sh
```

**Résultat attendu** : build terminé sans erreur. (C'est le seul cas où l'on construit
l'éditeur : la boucle normale du mod est `Ship` direct.)

### Étape 2 — Ouvrir l'éditeur Unreal

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./run-editor.sh
```

**Résultat attendu** : l'éditeur s'ouvre sur `FactoryGame.uproject`.
Si l'écran reste noir ou l'éditeur meurt sur un `VK_ERROR_DEVICE_LOST`, c'est le pilote NVIDIA
(désaccord version noyau / userspace), pas les flags de lancement.

### Étape 3 — Créer le dossier de destination

Dans le panneau **Content Browser** (en bas), colonne de gauche, ouvrir le dossier
**HostilePlanet** (c'est le `Content/` du mod, pas celui du jeu). Clic droit dans la zone des
assets → **New Folder**, la nommer `Weapons`.

**Résultat attendu** : le chemin `/HostilePlanet/Weapons` existe et est vide.

### Étape 4 — Importer le FBX

Dans `/HostilePlanet/Weapons`, cliquer **Import** (ou clic droit → **Import to
/HostilePlanet/Weapons...**), et choisir :

```
/home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/docs/fbx/SK_HP_PrecisionRifle.fbx
```

Dans la fenêtre **FBX Import Options**, régler :

| Réglage | Valeur | Pourquoi |
|---|---|---|
| **Skeletal Mesh** | ✅ coché | `AFGWeapon::mWeaponMesh` est un `USkeletalMeshComponent` : un mesh statique ne s'afficherait **ni en 1P ni en 3P** |
| **Import Mesh** | ✅ | |
| **Skeleton** | **laisser vide** (None) | on crée un nouveau squelette. Ne PAS choisir `Rifle_Skeleton` : dans le starter project les assets du jeu sont des **placeholders vides** |
| **Import Materials** | ❌ décoché | les matériaux sont posés par le C++ depuis des assets vanilla |
| **Import Textures** | ❌ décoché | idem |
| **Import Animations** | ❌ décoché | aucune animation dans le FBX |
| **Convert Scene** | ✅ (défaut) | |
| **Import Uniform Scale** | `1.0` | |

Puis **Import**.

**Résultat attendu** : trois assets apparaissent — `SK_HP_PrecisionRifle` (Skeletal Mesh),
`SK_HP_PrecisionRifle_Skeleton` (Skeleton) et une Physics Asset. Double-cliquer le mesh :
le fusil s'affiche, **canon vers l'avant**, et il mesure **~123 cm** (visible dans les infos du
viewport). S'il mesure 1,23 cm ou 123 m, l'échelle est fausse → réimporter en corrigeant
**Import Uniform Scale** (100 ou 0.01), et le noter ici.

> 💡 Vérifier les **os** dans l'éditeur de squelette (onglet *Skeleton Tree*) : on doit lire
> `Root`, `Main_Body`, `barrel`, `MuzzleSocket`, `Magazine`, `laser`, `scope_aim`. S'il y a des
> os suffixés `_end`, l'export a été fait avec *Add Leaf Bones* — ils sont inoffensifs.

### Étape 5 — Vérifier les slots de matériau

Toujours dans l'éditeur du Skeletal Mesh, panneau **Asset Details** à droite, section
**Material Slots** : il doit y avoir **deux** slots, dans cet ordre — le corps puis le
réticule.

**Résultat attendu** : 2 slots. Leur ordre est ce sur quoi le C++ s'appuie (`SetMaterial(0)`
pour le corps, `SetMaterial(1)` pour le réticule émissif). Si l'ordre est inversé, il suffira
d'inverser les deux index dans le code — le noter ici.

### Étape 6 — Fermer l'éditeur et sauvegarder les assets

Dans l'éditeur : **File → Save All** (ou `Ctrl+Shift+S`), puis fermer.

**Résultat attendu** : les `.uasset` existent sur le disque :

```bash
ls -la /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/Content/Weapons/
```

### Étape 7 — Basculer le C++ sur le nouveau mesh ✅ fait

Valeurs appliquées (commit `d389e7f`) :

- `WeaponMeshAsset` → `/HostilePlanet/Weapons/SK_HP_PrecisionRifle.SK_HP_PrecisionRifle`
- `ScopeMountOffset` → `(6, 0, 11.5)` cm et `ScopeMountRotation` → zéro (l'oculaire est
  désormais **dans le mesh**, ces valeurs ne servent plus qu'à placer `AimPointComponent`)
- **Désactiver la lunette assemblée en C++** (tube, réticule, anneaux) : le mesh la contient.
  Le sélecteur `/hp rifle scope tube N` perd son objet.
- Matériau slot 0 : un métal sombre vanilla ; slot 1 : le MID émissif déjà écrit pour le
  réticule (`MI_CeilingLight_01` + `Emissive Color` / `Emissive Strenght`).
- `MagazineMeshAsset` : le mesh du chargeur est intégré au fusil, donc le composant chargeur
  séparé devient inutile — à retirer ou laisser vide.

### Étape 8 — Shipper et tester

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./alpakit.sh
```

**Résultat attendu** : en jeu, `/hp rifle`, le fusil custom en main, canon vers l'avant, et en
visée (clic droit) l'œil s'aligne dans le tube avec la croix au centre — **sans avoir à
toucher `/hp rifle scope rot`**, puisque le mesh est modélisé à la bonne convention.

## Vérification finale

- [ ] Le mesh mesure ~123 cm dans l'éditeur
- [ ] Les 7 os attendus sont présents, dont `MuzzleSocket` et `scope_aim`
- [ ] 2 slots de matériau, corps puis réticule
- [ ] En jeu : fusil visible en 1P **et** en 3P, tenu par la poignée (pas flottant)
- [ ] En visée : réticule centré, un tir touche sous la croix
- [ ] Aucun `Failed to find` au chargement (`grep "Failed to find" FactoryGame.log`)

## Pièges & précisions

- **« The bone size is too small to create Physics Asset »** à l'import : **sans conséquence
  ici**, on peut ignorer. Un Physics Asset sert au ragdoll et aux requêtes de collision sur un
  mesh squelette — une arme tenue en main n'en a pas besoin (les dégâts viennent du projectile,
  et les pièces de lunette sont en `NoCollision`). Le générateur crée un corps par os à partir
  des sommets qui lui sont liés, et ignore les os sous une taille minimale (~20 unités) : nos
  pièces sont fines (canon Ø 2 cm, chargeur 4 cm) et **4 des 7 os n'ont volontairement aucun
  sommet** (`Root`, `laser`, `scope_aim`, `MuzzleSocket`, qui sont des repères). Rien ne
  qualifie, d'où l'avertissement. Aucun asset à créer.
  > ⚠️ Ce message apparaîtrait **aussi** si le mesh était importé 100× trop petit. Il ne
  > permet donc pas de conclure sur l'échelle : la seule vérification qui tranche est de
  > regarder l'arme en jeu (taille normale, ou grain de poussière).

- **Le mesh doit être un Skeletal Mesh**, pas un Static Mesh : un `UStaticMeshComponent` sur un
  équipement ne s'affiche **ni en 1P ni en 3P**, sans le moindre message.
- **Ne pas importer contre `Rifle_Skeleton`** : les assets du jeu présents dans le starter
  project sont des coquilles vides (15-36 Ko), seuls leur nom et leur type comptent.
- Un slot de matériau laissé vide rend le mesh **invisible ou magenta**. Le C++ doit poser
  **chaque** slot explicitement.
- Pour le 1P, `AFGEquipment` a une table `mComponentNameToFirstPersonMaterials` indexée par nom
  de composant : elle doit avoir **autant d'entrées que le mesh a de slots**, sinon le remap ne
  s'applique pas du tout.
- **L'export FBX par défaut de Blender ne convient PAS.** Son défaut est *Forward : −Y*, ce qui
  ferait pivoter le fusil de 90° par rapport à notre convention canon = +X — et notre code de
  visée s'appuie dessus. Réglages obligatoires : **Forward `X`**, **Up `Z`**, *Add Leaf Bones*
  **décoché** (sinon des os `_end` parasites), *Apply Unit Scale* **coché**,
  *Apply Scalings* `FBX_SCALE_NONE`, *Bake Animation* décoché.
- **Un sommet sans aucun poids reste à la pose de repos dans UE** : la pièce part à l'origine et
  le mesh paraît cassé. Les sommets ajoutés en mode Édition n'héritent pas toujours d'un groupe
  — vérifier après chaque retouche (contrôlé à la révision du 2026-08-09 : 0 sommet orphelin).
- Le tube est à **paroi simple** : les faces n'ont pas d'épaisseur, donc son intérieur est
  constitué de *backfaces* et reste **invisible** quand l'œil est dans l'axe. Ça n'empêche pas
  de viser (le réticule est un volume, lui est bien visible), mais il n'y a pas de vignettage
  sombre dans le tube. Pour un intérieur opaque : ajouter un **Solidify** de 1-2 mm sur les
  faces du tube.

## Comment le personnage TIENT l'arme (et court avec)

**On n'écrit aucune pose de main.** Le Blueprint d'animation du personnage porte un jeu
**complet** de poses par **catégorie d'équipement** — repos, marche, course, accroupi, saut,
glissade — et l'équipement choisit sa catégorie via un simple enum :

```cpp
mArmAnimation = EArmEquipment::AE_Rifle;   // dans le constructeur de l'équipement
```

C'est exactement ce que fait le fusil vanilla, et c'est tout ce qu'il fait : `AE_Rifle` donne
la tenue à deux mains **et** la course avec arme, sans écrire ni importer une seule animation.
`mArmAnimation` est `protected` dans `AFGEquipment` → accessible par héritage, **aucun
AccessTransformer**, et **aucune** des propriétés de pose privées (`mIdlePoseAnimation` & co)
n'est nécessaire.

Les catégories disponibles (`Source/FactoryGame/Public/CharacterAnimationTypes.h`) :
`AE_None`, `AE_ChainSaw`, `AE_RebarGun`, `AE_BuildGun`, `AE_Nobelisk`, `AE_ResourceScanner`,
**`AE_Rifle`**, `AE_ColorGun`, `AE_OneHandEquipment`, `AE_Consumables`, `AE_ObjectScanner`,
`AE_PortableMiner`, `AE_StunSpear`, `AE_ShockShank`, `AE_ResourceCollector`,
`AE_Generic1Hand`, `AE_Generic2Hand`, `AE_BoomBox`.

> 💡 Pour un équipement qui ne ressemble à rien d'existant, `AE_Generic1Hand` /
> `AE_Generic2Hand` sont les gabarits neutres (c'est ce que prend `HP_RepairTool`). Créer une
> pose **vraiment nouvelle** voudrait dire animer le squelette des bras du personnage et passer
> par les propriétés de pose privées — donc `AccessTransformers.ini`. Hors de proportion tant
> qu'une des 18 catégories convient.

### Corollaire : caler l'arme dans la main

`AE_Rifle` pose la main pour la géométrie du **fusil vanilla**, pas pour la nôtre. D'où
`GripOffset` / `GripRotation`, appliqués à l'`Equip` et réglables en jeu :

```bash
/hp rifle grip
```

puis `/hp rifle grip offset X Y Z` (cm) et `/hp rifle grip rot P Y R` (degrés). On cale à
l'œil, on relit les valeurs, on les fige dans les défauts C++.

## L'item dans le monde (au sol, tapis, conteneur) — sans nouvel export

`mConveyorMesh` du descriptor est le mesh utilisé quand l'item est **dans le monde**. Sans lui,
l'arme y est purement **invisible**. Il exige un **Static Mesh** — mais **pas un nouvel export** :
le FBX existant contient déjà la géométrie, c'est **à l'import** qu'on choisit quoi en faire.

1. Dans `/HostilePlanet/Weapons`, **Import** → le **même** `SK_HP_PrecisionRifle.fbx`.
2. **Décocher `Skeletal Mesh`** → Unreal l'importe comme Static Mesh, en ignorant armature et
   skinning.
3. **Renommer** l'asset obtenu en **`SM_HP_PrecisionRifle`** (il sort au nom du FBX et entrerait
   en collision avec le mesh squelette). C'est ce nom exact que le C++ référence.
4. **File → Save All**, puis `./alpakit.sh`.

> 💡 La doc SML recommande qu'un mesh d'item tienne dans `X: ±1 m, Y: ±0,74 m, Z: 0→1,6 m` et
> reste frugal en polygones, car les items sur tapis sont rendus en masse. Le fusil fait 1,23 m
> en X : à la limite pour un tapis, mais **hors sujet ici** — c'est un équipement, il ne circule
> pas dans la production. Taille réelle assumée.

### Le piège qui coûte l'arme

`mCanBeDiscarded` vaut **`true` par défaut** dans le CDO du jeu (`FGItemDescriptor.cpp:160`).
À `true`, sortir l'objet de l'inventaire ne le **pose pas** au sol : le jeu le **détruit**, sans
confirmation ni message, et il faut le refabriquer. Ça ressemble à un despawn, ce n'en est pas
un. **Un équipement ⇒ `mCanBeDiscarded = false`** (corrigé le 2026-08-09).

## Boucle de retouche du modèle

1. Ouvrir [fbx/fusil_hp_precision.blend](fbx/fusil_hp_precision.blend), modifier.
2. Ré-exporter avec les réglages ci-dessus (ou demander à Claude de le faire).
3. **Remesurer les repères** : l'oculaire (centre de l'ouverture arrière du tube) et la bouche
   du canon sont des valeurs de **géométrie**, pas des choix — elles bougent avec le modèle et
   doivent être reportées dans `ScopeMountOffset` et sur les os `scope_aim` / `MuzzleSocket`.
4. Dans l'éditeur : clic droit sur `SK_HP_PrecisionRifle` → **Reimport**. Ça rejoue l'import
   avec les réglages enregistrés au premier coup — rien à recocher.
5. **File → Save All**, fermer l'éditeur.
6. `./alpakit.sh` et tester en jeu.

## Journal

- 2026-08-09 — création : modèle Blender construit (fusil 1,23 m, lunette intégrée, tube creux ouvert, réticule sur slot 1), armature aux noms vanilla + os `MuzzleSocket` et `scope_aim`, FBX exporté ; procédure d'import et de bascule C++ rédigée
- 2026-08-09 — import confirmé par l'utilisateur (2 assets : mesh + squelette, pas de Physics Asset — avertissement « bone size too small », sans conséquence pour une arme tenue en main). Bascule C++ faite et shippée : mesh custom, `ScopeMountOffset` (6, 0, 11.5) cm, rotation nulle, assemblage de secours coupé, slot 0 = matériau du Rifle vanilla, slot 1 = MID émissif, table 1P remplie, chargeur vanilla retiré. Mesh vérifié présent dans le pak livré. Reste : contrôler en jeu la taille, l'orientation et la visée
- 2026-08-09 — **l'arme ne se tenait pas** (verticale hors de l'écran debout, correcte accroupie) : `mArmAnimation` valait `AE_None`. Passé à `AE_Rifle` → tenue et course avec arme héritées du fusil vanilla, sans écrire d'animation. Ajout de `GripOffset`/`GripRotation` + `/hp rifle grip` pour caler l'arme dans la main, la pose venant d'une calibration faite pour le mesh vanilla. Shippé 17:55
- 2026-08-09 — os « offsetés » à l'import : **sans conséquence**. Le skinning est rigide (poids 1.0 par pièce), donc la position d'un os ne déforme rien ; seules comptent fonctionnellement celles de `MuzzleSocket` (origine des effets de tir) et `scope_aim` (repère de visée), qui sont recalées à chaque retouche
- 2026-08-09 — item dans le monde livré : `SM_HP_PrecisionRifle` importé (réimport du même FBX, `Skeletal Mesh` décoché, renommé) et présent dans le pak. Vérifié au cook : aucun `Failed to find` sur le fusil et l'avertissement d'asset manquant ne s'est pas déclenché → `mConveyorMesh` est bien résolu. Descriptor également corrigé : `mCanBeDiscarded = false` (il valait `true`, l'arme était détruite en la sortant de l'inventaire) et `mCategory = Cat_Equipment`. Reste ouvert : les icônes (`mSmallIcon`, `mPersistentBigIcon`), seul morceau encore absent
