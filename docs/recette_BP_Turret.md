# Recette — la coquille `BP_Turret` (meshes, sockets, matériaux)

But : brancher les 4 meshes de la tourelle (base + bras/tête + canon + bande de munitions) **dans
l'éditeur**, comme le fait la doc officielle SML. Le C++ garde toute la logique (tir, visée,
munitions, chargeur, pieds, clearance, hologramme) ; le Blueprint ne porte que les **visuels** et
**quatre tags**. Recette clic par clic — aucune connaissance d'UE5 supposée.

> **Silhouette "caméra PTZ sur pied" : un BRAS COUDÉ, pas une tour droite.** Socle rond court, puis un
> bras qui monte et se PENCHE VERS L'AVANT en porte-à-faux pour porter la tête (référence : caméra
> Panasonic PTZ) — la tête n'est donc plus centrée au-dessus du socle, elle est décalée. La bande de
> munitions longe ce bras et **tourne avec lui** (elle est fixée sur le "berceau" de l'arme, comme une
> vraie bande sur une arme montée). Conséquence pour le BP : `YawMesh` contient maintenant TOUT le bras
> ET la tête (pas juste la tête) ; `BarrelMesh` a une Location en **3 valeurs** (X, Y, Z) au lieu d'un
> simple Z, car le tourillon est décalé du centre ; `FeedMesh` est de nouveau **enfant de `YawMesh`**
> (elle tourne avec le bras). Les sockets `foot_01..04` et le composant `Legs` ne demandent toujours
> AUCUNE manip BP (tout est C++, cf. `HP_TurretLegs.h`) — juste une vérification au Socket Manager
> (étape 0.c).

> **Pourquoi un Blueprint ici ?** Un bâtiment Satisfactory n'affiche sa silhouette que via le système
> *Abstract Instance* / `FGColoredInstancedMeshProxy` — un `UStaticMeshComponent` posé en C++ reste
> invisible en jeu. C'est pour ça qu'on passe par une coquille BP. Cf. `docs/sml-dev-docs/pages/
> BeginnersGuide/SimpleMod/buildable.md` et `.../Satisfactory/AbstractInstance.md`.

> **Ce que le BP ne fait PAS.** Il ne place aucun connecteur, ne règle aucune boîte de dégagement et
> ne décide d'aucune hauteur de tapis. Les connecteurs viennent des **sockets du mesh de base** (donc
> de Blender), la clearance et l'hologramme viennent du **C++**. Le BP fournit des meshes et des tags.

À quoi ça doit ressembler une fois monté (rendu Blender, pas le jeu) :

| Trois quarts avant | Arrière : les deux ports de tapis |
|---|---|
| ![tourelle vue de trois quarts](img/turret_preview.png) | ![arrière de la tourelle](img/turret_preview_back.png) |

---

## Le contrat, en une table

| Le BP fournit | Le C++ / le mesh attend |
|---|---|
| `BaseMesh` (FGColoredInstancedMeshProxy), tag **`hp.base`** | le C++ y lit les sockets `Input0`, `Output0`, `Power` et y pose les connecteurs ; les sockets `foot_01..04` sont lus directement par le composant `Legs` (aucun tag requis pour ça) |
| `YawMesh` (Static Mesh Comp) = **le bras coudé + la tête**, tag **`hp.yaw`** | le C++ le fait pivoter autour de Z vers la cible (tout le bras tourne, comme le pan d'une caméra) |
| `BarrelMesh` (enfant de `YawMesh`), tag **`hp.pitch`** | le C++ le fait basculer autour de Y ; tire depuis son socket `Muzzle` |
| `FeedMesh` (enfant de `YawMesh`), tag **`hp.feed`** | le C++ le translate en boucle le long de `FeedLocalAxis`, proportionnellement à la progression de fabrication (`GetProductionProgress()`) — tourne AVEC le bras (fixée dessus), en plus de sa translation |

---

## Prérequis (une fois)

1. Le C++ à jour doit être compilé **pour l'éditeur** : dans le Worktree Manager (http://localhost:7799),
   worktree `turrets`, bouton **Build** (éditeur fermé). Attends « éditeur à jour ».
2. Ouvre l'éditeur Unreal : bouton **Ouvrir l'éditeur** (ou `run-editor.sh`).
3. En bas de l'écran, la fenêtre **Content Browser**. Clique **Settings** (coin haut-droit du Content
   Browser) → active **Show Plugin Content** et **Show Engine Content** si ce n'est pas déjà fait,
   sinon tu ne verras pas le dossier du mod.

---

## Étape 0 — Générer et importer les meshes

### 0.a — Sortir les FBX de Blender

1. Ouvre `docs/blender_satisfactory_turret.py` dans un éditeur de texte, mets en haut :
   `EXPORT_FBX = True`.
2. Lance le script. Soit dans Blender (onglet **Scripting** → ouvrir le fichier → **Run Script**),
   soit en ligne de commande depuis `Mods/HostilePlanet/` :

```bash
flatpak run org.blender.Blender --background --python docs/blender_satisfactory_turret.py
```

3. Dans la console tu dois lire, en plus des quatre « Exporte : … » :

```
[HP] Sommet de la base -> Location Z de YawMesh dans BP_Turret = 1.450 m = 145.0 cm
[HP] Axe de tourillon -> Location de BarrelMesh (relatif a YawMesh, PLUS un seul Z -- le bras est decale) = (1.191, 0.000, 1.466) m = (119.1, 0.0, 146.6) cm
[HP] Position de repos de la bande -> Location de FeedMesh (relatif a YawMesh) = (0.000, 0.340, 0.250) m = (0.0, 34.0, 25.0) cm
```

**Note ces trois valeurs** (les chiffres exacts dépendent des dimensions du script au moment de
l'export) : ce sont les seuls réglages chiffrés à recopier dans le Blueprint. Si tu changes les
dimensions dans le script, il te redonne les nouveaux — ne les devine jamais à l'œil.

Les 4 FBX sont écrits dans `docs/fbx/`.

### 0.b — Importer dans Unreal

1. Content Browser → dossier **HostilePlanet Content** → **Buildables** → **Turret**.
2. Bouton **Import** (en haut à gauche du Content Browser) → choisis les 4 fichiers de `docs/fbx/`
   (`SM_Turret_Base`, `SM_Turret_Yaw`, `SM_Turret_Barrel`, `SM_Turret_Feed`).
3. La fenêtre **FBX Import Options** s'ouvre. Vérifie, dans cet ordre :
   - En haut : **Static Mesh** sélectionné (surtout **pas** Skeletal Mesh).
   - Section **Mesh** → **Convert Scene** = coché.
   - Section **Mesh** → **Combine Meshes** = coché (une pièce = un asset).
   - Section **Mesh** → *Normal Import Method* = **Import Normals**.
   - Section **Material** → **Material Import Method** = **Do Not Create Material**.
   - Clique **Import All**.
4. Si Unreal propose d'écraser les assets existants (`SM_Turret_Base`…), accepte : on veut bien
   remplacer les anciennes caisses.

### 0.c — Vérifier que les sockets sont bien arrivés (important)

C'est **la** vérification qui décide si les tapis se brancheront au bon endroit.

1. Double-clique `SM_Turret_Base` → l'éditeur de Static Mesh s'ouvre.
2. Panneau **Socket Manager** (s'il n'est pas visible : menu **Window** → **Socket Manager**).
3. Tu dois y voir **sept** entrées : `Input0`, `Output0`, `Power`, `foot_01`, `foot_02`, `foot_03`,
   `foot_04`. Les 4 sockets `foot_xx` sont ce que lit le composant `Legs` (C++, `HP_TurretLegs.h`) —
   s'ils manquent, l'hologramme affichera en permanence "terrain irrégulier" et bloquera le placement.
4. Même chose sur `SM_Turret_Barrel` : une entrée `Muzzle`.

**Si la liste est vide :** l'export a perdu les empties. Reprends l'étape 0.a — c'est le cas si tu as
exporté à la main via *File > Export* sans cocher **Empty** dans *Object Types* ; le script, lui, le
fait tout seul.

**Pour déplacer une entrée/sortie plus tard :** ne touche PAS au Socket Manager ni au Blueprint.
Change `PORT_Y` / `PORT_Z` dans le script Blender et réimporte. La géométrie ET le point de
branchement bougent ensemble — c'est tout l'intérêt du montage.

---

## Étape 1 — Créer (ou rouvrir) le Blueprint `BP_Turret`

Si `BP_Turret` existe déjà, saute à l'étape 2.

1. Dans le Content Browser, place-toi dans **HostilePlanet Content → Buildables → Turret**.
2. Clic droit dans la zone vide de droite → **Blueprint Class**.
3. La fenêtre « Pick Parent Class » s'ouvre. En haut, déroule **All Classes** et tape dans la
   recherche : `HP_BuildableTurret`. Sélectionne **HP Buildable Turret** (c'est ta classe C++).
   Clique **Select**.
4. Nomme le nouvel asset **exactement** `BP_Turret`. Double-clique dessus pour l'ouvrir.

> Tu dois voir l'éditeur de Blueprint : à gauche le panneau **Components** (avec déjà `Root`,
> `Input0`, `Output0`, `PowerConnection`, `TurretLogic` — hérités du C++), au centre le **Viewport**.

---

## Étape 2 — La base (`BaseMesh`) + le tag `hp.base`

1. Dans le panneau **Components** (haut-gauche), clique **+ Add** → tape `Colored` → choisis
   **FG Colored Instanced Mesh Proxy**. Un composant apparaît sous `Root`.
2. Renomme-le `BaseMesh` (clic droit → **Rename**, ou F2).
3. Assure-toi qu'il est bien **enfant de Root** (sinon glisse-le sur `Root` dans la liste).
4. Sélectionne `BaseMesh`. À droite, panneau **Details** :
   - **Transform > Location** : `0, 0, 0` (la base est le repère de tout le reste).
   - Champ **Static Mesh** → clique le déroulant → cherche `SM_Turret_Base` → sélectionne-le.
   - Section **Materials** : tu dois maintenant voir **3 slots** (`Element 0`, `1`, `2`).
     Assigne-les ainsi (voir l'étape 5 si un matériau reste introuvable) :

     | Slot | Rôle voulu | Matériau |
     |---|---|---|
     | Element 0 | carrosserie claire | `MI_Factory_Base_01` |
     | Element 1 | structure sombre | un `MI_Factory_*` sombre |
     | Element 2 | liserés orange | un `MI_Factory_*` orange |

5. **LE TAG.** Toujours dans Details de `BaseMesh`, déroule tout en bas la section **Tags**
   (ou **Component Tags**). Clique **+**, écris **exactement** `hp.base`.
   > Sans ce tag, le C++ ne trouve pas le mesh, ne lit aucun socket, et retombe sur un placement
   > approximatif : les tapis se brancheraient au milieu des faces du volume englobant.
6. **Compile** (bouton en haut-gauche) puis **Save** (Ctrl+S).

**Test palier 1 :** ferme l'éditeur → Manager **Ship** (worktree `turrets`) → lance le jeu →
`/turret unlock` → construis la **Tourelle de defense**. Tu dois voir le socle (plateforme basse avec
patins, colliers de tapis à l'arrière, socle rond court), et **l'hologramme doit afficher une boîte de
dégagement** qui refuse de s'encastrer dans un autre bâtiment. Le bras/tête n'apparaît qu'à l'étape 3.
Si le socle est invisible ou magenta, arrête-toi là et dis-le moi (matériau / échelle).

---

## Étape 3 — Le bras + la tête (`YawMesh`) + le tag `hp.yaw`

`SM_Turret_Yaw` contient le bras ENTIER (stem + coude) et la tête à son bout — pas juste une tête posée
sur un pivot. Son origine à lui reste sur l'axe de rotation vertical (au sommet du socle), même si sa
géométrie est décalée vers l'avant.

1. Rouvre `BP_Turret`. Panneau **Components** → **+ Add** → **Static Mesh Component**. Renomme
   `YawMesh`. Laisse-le **enfant de Root** (et non enfant de `BaseMesh`).
2. Sélectionne `YawMesh` → Details :
   - **Static Mesh** → `SM_Turret_Yaw`.
   - **Materials** → les 3 mêmes matériaux que ci-dessus, dans le même ordre.
   - **Transform > Location** → `X = 0`, `Y = 0`, **`Z = 145`** — le nombre que le script Blender t'a
     affiché (« Sommet de la base »). Ne l'ajuste pas à l'œil : si le bras flotte ou s'enfonce, c'est
     que tu as changé une dimension dans le script sans relire sa sortie.
3. **LE TAG.** Section **Tags** → **+** → écris **exactement** `hp.yaw`.
4. **Compile** + **Save**.

---

## Étape 4 — Le canon (`BarrelMesh`) + le tag `hp.pitch`

Le tourillon n'est plus à la verticale de l'axe de rotation (le bras porte la tête en porte-à-faux) :
la Location de `BarrelMesh` a maintenant **3 valeurs non nulles**, pas juste un `Z`.

1. **+ Add** → **Static Mesh Component**. Renomme `BarrelMesh`.
2. **Glisse `BarrelMesh` SUR `YawMesh`** dans la liste des Components : il doit devenir **enfant de
   YawMesh** (indenté dessous). C'est indispensable : le canon doit suivre le bras quand il tourne.
3. Sélectionne `BarrelMesh` → Details :
   - **Static Mesh** → `SM_Turret_Barrel`.
   - **Materials** → les 3 mêmes matériaux.
   - **Transform > Location** → le **1ᵉʳ triplet** affiché par le script (« Axe de tourillon »), par ex.
     `X = 119.1`, `Y = 0`, `Z = 146.6` (relatif à `YawMesh`).
   - Section **Tags** → **+** → écris **exactement** `hp.pitch`.
4. **Compile** + **Save**.

---

## Étape 4bis — La bande de munitions (`FeedMesh`) + le tag `hp.feed`

La bande longe le bras et **tourne avec lui** : enfant de `YawMesh`, comme `BarrelMesh`.

1. **+ Add** → **Static Mesh Component**. Renomme `FeedMesh`.
2. **Glisse `FeedMesh` SUR `YawMesh`** dans la liste des Components : il doit devenir **enfant de
   YawMesh**.
3. Sélectionne `FeedMesh` → Details :
   - **Static Mesh** → `SM_Turret_Feed`.
   - **Materials** → les 3 mêmes matériaux que les autres pièces.
   - **Transform > Location** → le **2ᵉ triplet** affiché par le script (« Position de repos de la
     bande »), par ex. `X = 0`, `Y = 34`, `Z = 25` (relatif à `YawMesh`). C'est la position que le C++
     capture comme repos (progression 0) — ne l'ajuste pas à l'œil.
   - Section **Tags** → **+** → écris **exactement** `hp.feed`.
4. **Compile** + **Save**.

> Si tu changes `FEED_TRAVEL`/`FEED_LINK_GAP` dans le script Blender, mets aussi à jour `FeedTravel`
> (en **centimètres**, donc `FEED_TRAVEL * 100`) sur le composant `TurretLogic` dans les Class Defaults
> du BP — sinon la bande ne parcourra pas la même distance que celle modélisée (saut visible trop
> court/trop long à chaque tir).

---

## Étape 5 — Les matériaux (si un nom est introuvable)

Les matériaux du jeu vivent sous `/Game/FactoryGame/Buildable/-Shared/Material/`. Dans le déroulant
d'un slot, clique l'icône **Browse** (la loupe) puis tape `MI_Factory` : tu verras les variantes
disponibles. Les noms exacts changent d'une version du jeu à l'autre — prends, dans l'ordre :

- un `MI_Factory_*` **clair / neutre** pour le slot 0,
- un `MI_Factory_*` **sombre** pour le slot 1,
- un `MI_Factory_*` **orange** pour le slot 2.

Si aucun ne se laisse assigner, mets `MI_Factory_Base_01` sur les trois slots pour l'instant : la
tourelle sera monochrome mais fonctionnelle. Ce n'est pas bloquant.

---

## Étape 6 — Test final

1. Ferme l'éditeur → Manager **Ship** (worktree `turrets`) → lance le jeu.
2. `/turret unlock` (si pas déjà fait), construis la tourelle — essaie sur un terrain **légèrement
   irrégulier** (pas seulement sur fondation plate) pour valider les pieds.
3. Branche un **tapis** sur chacun des deux ports **à l'arrière** de la machine (côté opposé au
   canon) et un **câble électrique** sur la prise du flanc.
4. `/turret ammo 100` (vise la tourelle), puis `/spawn hog`.

**Attendu :**
- L'hologramme se pose sans afficher "terrain irrégulier" à tort sur un sol quasi plat, et les 4 pieds
  s'adaptent visuellement si le terrain est en pente.
- Les deux tapis se branchent **sur les colliers modélisés**, pas dans le vide ni au milieu du corps.
- Le **bras pivote** vers le hog (tout le bras, pas juste une tête) et le **canon s'incline** pour le
  viser, puis tire (tracer).
- Le tir part du **bout du canon** (socket `Muzzle`).
- La **bande de munitions** (`FeedMesh`) avance en boucle le long du bras pendant que la tourelle
  produit/tire, et se fige immédiatement quand elle n'a plus de cible (gate) — elle suit la barre de
  rechargement native, ET tourne avec le bras (elle y est fixée).

### Où régler quoi

| Ce que tu veux changer | Où |
|---|---|
| Forme, taille, angle du bras (`ARM_BEND_ANGLE_DEG`), position des ports/pieds, tracé de la bande, silhouette générale | `docs/blender_satisfactory_turret.py` → réexport → réimport |
| Hauteur du bras / position du canon / position de repos de la bande dans le BP | les valeurs affichées par le script (étape 0.a) |
| Boîte de dégagement (clearance), classe d'hologramme | `AHP_BuildableTurret` (constructeur) |
| Noms des sockets de pieds lus par le composant `Legs` | `UHP_TurretLegs` (constructeur, `mLegSocketNames`) |
| Amplitude/axe du chargeur, vitesse de rotation, tolérance, portée, dégâts, cadence | `UHP_TurretComponent` (`FeedTravel`/`FeedLocalAxis`/`TraverseSpeed`/...), ou à chaud via `/turret set` |
