# Recette — importer le katana modélisé sous Blender

> **Objectif** : faire entrer le mesh du katana (`SK_HP_Katana.fbx`) dans le `Content/` du mod
> sous forme de Skeletal Mesh utilisable par le futur équipement `AHP_Katana` (mk1/mk2/mk3).
> **Statut** : brouillon — FBX exporté, import en cours
> **Dernière mise à jour** : 2026-08-11

## Contexte

Le chantier katana (arme de mêlée AOE, salves d'énergie en mk2/mk3) démarre côté code par
l'onde de coupe (`/katana wave`, déjà shippée sur `defense-v04`). Côté visuel, le modèle
Blender est fait : cette recette couvre **uniquement l'import FBX → uasset**, seul passage
obligé par l'éditeur. La classe C++ de l'équipement n'existe pas encore — le branchement du
mesh viendra avec elle.

Même pipeline que le fusil de précision ([recette_fusil_blender_ue5.md](recette_fusil_blender_ue5.md)) :
les conventions du modèle sont identiques, seule la géométrie change.

## Ce que le modèle contient déjà (rien à refaire)

| Élément | Valeur | Pourquoi |
|---|---|---|
| Unités | métrique, **Unit Scale 1.0**, modélisé en **mètres** | le piège d'échelle ×100 est déjà documenté sur ce projet |
| Longueur | **1,05 m** (lame 74 cm + tsuba + poignée 26 cm) | katana taille réelle |
| Orientation | **lame le long de +X**, arête de coupe vers **−Z**, courbure vers +Z | même convention que le fusil (canon +X) : rien à compenser en C++ |
| **Origine (0,0,0)** | dans la **poignée**, 2-3 cm sous la garde | c'est le point qui se pose sur `hand_rSocket` |
| Slots de matériau | **0 = M_Blade** (lame), **1 = M_Fittings** (garde/collier/pommeau), **2 = M_Handle** (poignée) | l'ordre compte : le C++ posera les matériaux par index |
| Skinning | **rigide**, tous les sommets sur `Root` à 1.0 (0 orphelin, vérifié à l'export) | une arme ne se déforme pas |

### L'armature

| Os | Position (cm) | Rôle |
|---|---|---|
| `Root` | (0, 0, 0) | l'os porteur, à l'origine = la poignée |
| `WaveSocket` | (80, 0, 2.2) | **pointe de la lame, +X = direction** — le point de naissance de l'onde de coupe des mk2/mk3. `GetSocketTransform()` accepte un nom d'os : **aucun socket à créer dans l'éditeur** |

## Fichiers produits

| Fichier | Contenu |
|---|---|
| [fbx/SK_HP_Katana.fbx](fbx/SK_HP_Katana.fbx) | mesh + armature, prêt à importer (~29 Ko) |
| [fbx/katana_hp.blend](fbx/katana_hp.blend) | la scène Blender, pour retoucher |
| [fbx/SM_HP_SlashArc.fbx](fbx/SM_HP_SlashArc.fbx) · [fbx/slasharc_hp.blend](fbx/slasharc_hp.blend) | le croissant de la salve (Static Mesh, ~18 Ko) |
| [img/katana_hp_profil.png](img/katana_hp_profil.png) · [img/katana_hp_troisquarts.png](img/katana_hp_troisquarts.png) · [img/slasharc_hp.png](img/slasharc_hp.png) | rendus de contrôle |

## Prérequis

- [ ] Worktree `defense-v04` monté (`curl -s localhost:7799/api/state | jq`)
- [ ] Jeu fermé (l'éditeur et le jeu ne cohabitent pas bien)
- [ ] Aucun build en cours (`pgrep -f AutomationTool.dll` ne rend rien) — UnrealBuildTool est
      un singleton, un build concurrent échoue sur un `Error_SDKNotFound` trompeur

## Étapes

### Étape 1 — Construire l'éditeur

L'éditeur doit contenir le C++ du worktree (les classes Katana viennent d'y arriver).

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./build.sh
```

**Résultat attendu** : `Build OK` sans erreur.

### Étape 2 — Ouvrir l'éditeur Unreal

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./run-editor.sh
```

**Résultat attendu** : l'éditeur s'ouvre sur `FactoryGame.uproject`. Un écran noir ou un
`VK_ERROR_DEVICE_LOST` = pilote NVIDIA (désaccord noyau/userspace), pas les flags.

### Étape 3 — Importer le FBX dans /HostilePlanet/Weapons

Le dossier `/HostilePlanet/Weapons` existe déjà (il contient le fusil). Dans le **Content
Browser** (panneau du bas), colonne de gauche : ouvrir **HostilePlanet → Weapons**. Cliquer
**Import** (barre du haut du Content Browser) et choisir :

```
/home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/docs/fbx/SK_HP_Katana.fbx
```

Dans la fenêtre **FBX Import Options** :

| Réglage | Valeur | Pourquoi |
|---|---|---|
| **Skeletal Mesh** | ✅ coché | un équipement en main exige un `USkeletalMeshComponent` — un static mesh est invisible en 1P **et** 3P |
| **Import Mesh** | ✅ | |
| **Skeleton** | **None** — ⚠️ UE **pré-remplit** ce champ avec `SK_HP_PrecisionRifle_Skeleton` (trouvé dans le dossier). Cliquer le menu déroulant et le **vider** (croix « Clear » / entrée `None` en haut de la liste) **avant** de cliquer Import | chaque arme a son squelette ; fusionner dans celui du fusil échoue (« FAILED TO MERGE BONES ») |
| **Import Materials** | ❌ décoché | les matériaux seront posés par le C++ (assets vanilla, par index de slot) |
| **Import Textures** | ❌ décoché | idem |
| **Import Animations** | ❌ décoché | aucune animation dans le FBX |
| **Import Uniform Scale** | `1.0` | le modèle est déjà en mètres |

Puis **Import**.

**Résultat attendu** : `SK_HP_Katana` (Skeletal Mesh) et `SK_HP_Katana_Skeleton` (Skeleton)
apparaissent. Un avertissement « bone size is too small to create Physics Asset » peut
s'afficher : **sans conséquence** pour une arme en main (voir Pièges).

### Étape 4 — Vérifier le mesh importé

Double-cliquer `SK_HP_Katana` :

- la lame pointe **vers l'avant** et l'ensemble mesure **~105 cm** (infos du viewport).
  1,05 cm ou 105 m = échelle fausse → réimporter en corrigeant **Import Uniform Scale**
  (100 ou 0.01) et le noter ici ;
- onglet **Skeleton Tree** : les os `Root` et `WaveSocket` sont là ;
- panneau **Asset Details**, section **Material Slots** : **3 slots dans cet ordre** —
  `M_Blade`, `M_Fittings`, `M_Handle`. Si l'ordre diffère, ne rien réordonner : le noter ici,
  on ajustera les index côté C++.

### Étape 5 — Importer la version Static Mesh (item posé au sol / tapis)

Le descriptor aura besoin d'un `mConveyorMesh` (Static Mesh) pour que l'item soit visible
au sol et dans les conteneurs. **Même FBX, deuxième import** :

1. Toujours dans `/HostilePlanet/Weapons`, **Import** → le même `SK_HP_Katana.fbx` ;
2. **Décocher `Skeletal Mesh`** → il s'importe en Static Mesh, armature ignorée ;
3. **Renommer** l'asset obtenu en **`SM_HP_Katana`** (sinon collision de nom avec le
   Skeletal Mesh).

**Résultat attendu** : `SM_HP_Katana` (Static Mesh) à côté de `SK_HP_Katana`.

### Étape 6 — Importer le croissant de la salve (SM_HP_SlashArc)

Le visuel de l'onde de coupe des mk2/mk3 : un croissant que `AHP_SlashWave` habille d'un
matériau émissif et anime par code. Sans lui, l'onde reste invisible mais fonctionne
(une ligne « SM_HP_SlashArc absent » l'indique dans le log).

1. Toujours dans `/HostilePlanet/Weapons`, **Import** → choisir :

```
/home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/docs/fbx/SM_HP_SlashArc.fbx
```

2. Dans les options : **décocher `Skeletal Mesh`** (c'est un Static Mesh, il n'a pas
   d'armature), **Import Materials / Textures décochés**, Uniform Scale `1.0` ;
3. **Ne PAS le renommer** : le C++ le cherche sous le nom exact `SM_HP_SlashArc`.

**Résultat attendu** : `SM_HP_SlashArc` (Static Mesh), ~197 cm d'envergure en Y.

### Étape 7 — Sauvegarder et fermer

**File → Save All** (`Ctrl+Shift+S`), puis fermer l'éditeur.

**Résultat attendu** :

```bash
ls -la /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/Content/Weapons/
```

→ `SK_HP_Katana.uasset`, `SK_HP_Katana_Skeleton.uasset`, `SM_HP_Katana.uasset` présents,
à côté des trois assets du fusil.

### Étape 8 — Committer les uasset

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && git add Content/Weapons/ && git commit -m "assets: croissant de salve importe (SM_HP_SlashArc)"
```

**Résultat attendu** : commit créé. (Committer avant tout ship : l'empreinte du Worktree
Manager inclut le commit.)

## Vérification finale

- [ ] `SK_HP_Katana` mesure ~105 cm dans l'éditeur
- [ ] Os `Root` et `WaveSocket` visibles dans le Skeleton Tree
- [ ] 3 slots de matériau : lame, garnitures, poignée — ordre noté si différent
- [ ] `SM_HP_Katana` importé et renommé
- [ ] Les `.uasset` sont sur le disque et committés

## Pièges & précisions

- **« FAILED TO MERGE BONES … Would you like to regenerate the Skeleton from this mesh? »**
  → le champ **Skeleton** de l'import s'était auto-rempli avec le squelette du fusil, et les
  hiérarchies (`Root`+`WaveSocket` vs `Root`+`Main_Body`+…) ne se fusionnent pas → répondre
  **No**, supprimer les assets katana éventuellement créés par cet import raté, relancer
  l'import en **vidant le champ Skeleton** (étape 3). Ne JAMAIS répondre Yes : la
  régénération réécrit `SK_HP_PrecisionRifle_Skeleton` à partir du katana et casse le fusil.
  Si Yes a déjà été cliqué : fermer l'éditeur **sans** Save All ; si c'est déjà sauvegardé,
  restaurer le squelette du fusil depuis git :
  `git -C /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 checkout -- Content/Weapons/SK_HP_PrecisionRifle_Skeleton.uasset`
- **« The bone size is too small to create Physics Asset »** → normal ici : skinning rigide,
  pièces fines, `WaveSocket` sans sommets → rien ne qualifie pour le ragdoll, dont une arme
  en main n'a pas besoin → ignorer. ⚠️ Ce message apparaîtrait **aussi** si le mesh était
  importé 100× trop petit : il ne dit rien sur l'échelle, seule la mesure du viewport tranche.
- **Skeletal Mesh obligatoire** pour la version en main : un `UStaticMeshComponent` sur un
  équipement ne s'affiche ni en 1P ni en 3P, sans le moindre message.
- **Ne pas réutiliser un squelette du jeu** à l'import : les assets vanilla du starter project
  sont des coquilles vides (placeholders 15-36 Ko).
- Un slot de matériau laissé vide en jeu = mesh **invisible ou magenta** : le futur C++ devra
  poser les **3** slots explicitement, et remplir la table 1P
  (`mComponentNameToFirstPersonMaterials`) avec **3 entrées**.
- Si le katana doit être retouché : ouvrir [fbx/katana_hp.blend](fbx/katana_hp.blend),
  modifier, ré-exporter (Forward `X`, Up `Z`, *Add Leaf Bones* décoché, *Apply Unit Scale*
  coché, `FBX_SCALE_NONE`, *Bake Animation* décoché), puis clic droit sur `SK_HP_Katana` →
  **Reimport** — les réglages d'import sont rejoués tels quels.

## Suite (hors périmètre de cette recette)

La classe `AHP_Katana` (C++, étape 2 du chantier) branchera ce mesh :
`mAttachSocket = hand_rSocket`, mesh chargé par soft path comme le fusil, et
`mArmAnimation = EArmEquipment::AE_StunSpear` — la tenue du **Xeno-Basher** (attention au
piège de nommage : les classes internes StunSpear/ShockShank sont croisées par rapport aux
noms en jeu ; `AE_StunSpear` = les animations du Basher, la bonne pose pour un katana).
L'onde des mk2/mk3 naîtra de l'os `WaveSocket`.

## Journal

- 2026-08-11 — création : modèle Blender construit via MCP (katana 1,05 m, lame courbée
  section losange, habaki/tsuba/tsuka/kashira, 3 slots, os Root + WaveSocket), FBX exporté
  (29 Ko, 0 sommet orphelin), rendus de contrôle ; procédure d'import rédigée
- 2026-08-11 — « FAILED TO MERGE BONES » rencontré à l'import : UE avait pré-rempli le champ
  Skeleton avec celui du fusil → réponse No, champ à vider explicitement ; étape 3 et Pièges
  mis à jour
- 2026-08-11 — import du katana fait et validé en jeu (mk1 craftable, AOE OK). Lot v1
  animations+VFX : croissant SM_HP_SlashArc modélisé/exporté (étape 6 ajoutée), montages de
  swing du Basher joués depuis le C++, dégâts basculés sur BP_PointDamageType_Energy_C
