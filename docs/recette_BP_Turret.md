# Recette — créer la coquille `BP_Turret` (meshes de la tourelle)

But : brancher les 3 meshes (base + tête + canon) sur la tourelle **dans l'éditeur**, comme le fait la
doc officielle SML. Le C++ garde toute la logique (tir, visée, munitions) ; le Blueprint ne porte que
les **visuels**. Recette clic par clic — aucune connaissance d'UE5 supposée.

> **Pourquoi un Blueprint ici ?** Un bâtiment Satisfactory n'affiche sa silhouette que via le système
> *Abstract Instance* / `FGColoredInstancedMeshProxy` — un `UStaticMeshComponent` posé en C++ reste
> invisible en jeu. C'est pour ça qu'on passe par une coquille BP. Cf. `docs/sml-dev-docs/pages/
> BeginnersGuide/SimpleMod/buildable.md` et `.../Satisfactory/AbstractInstance.md`.

---

## Prérequis (une fois)

1. Le C++ à jour doit être compilé **pour l'éditeur** : dans le Worktree Manager (http://localhost:7799),
   worktree `turrets`, bouton **Build** (éditeur fermé). Attends « éditeur à jour ».
2. Ouvre l'éditeur Unreal : bouton **Ouvrir l'éditeur** (ou `run-editor.sh`).
3. En bas de l'écran, la fenêtre **Content Browser**. Clique **Settings** (coin haut-droit du Content
   Browser) → active **Show Plugin Content** et **Show Engine Content** si ce n'est pas déjà fait,
   sinon tu ne verras pas le dossier du mod.

---

## Étape 1 — Créer le Blueprint `BP_Turret`

1. Dans le Content Browser, colonne de gauche (arborescence des dossiers), déplie
   **HostilePlanet Content** → **Buildables** → **Turret**. Tu dois y voir tes 3 meshes
   `SM_Turret_Base`, `SM_Turret_Yaw`, `SM_Turret_Barrel`.
2. Clic droit dans la zone vide de droite → **Blueprint Class**.
3. La fenêtre « Pick Parent Class » s'ouvre. En haut, déroule **All Classes** et tape dans la
   recherche : `HP_BuildableTurret`. Sélectionne **HP Buildable Turret** (c'est ta classe C++).
   Clique **Select**.
4. Nomme le nouvel asset **exactement** `BP_Turret`. Double-clique dessus pour l'ouvrir.

> Tu dois voir l'éditeur de Blueprint : à gauche le panneau **Components** (avec déjà `Root`,
> `AmmoInventory`, `Input0`, `Output0`, `TurretLogic` — hérités du C++), au centre le **Viewport**.

---

## Étape 2 — Base (palier 1 : juste vérifier que ça s'affiche)

1. Dans le panneau **Components** (haut-gauche), clique **+ Add** → tape `Colored` → choisis
   **FG Colored Instanced Mesh Proxy**. Un composant apparaît sous `Root`.
2. Renomme-le `BaseMesh` (clic droit → Rename, ou F2).
3. Assure-toi qu'il est bien **enfant de Root** (sinon glisse-le sur `Root` dans la liste).
4. Sélectionne `BaseMesh`. À droite, panneau **Details** :
   - Champ **Static Mesh** → clique le déroulant → cherche `SM_Turret_Base` → sélectionne-le.
   - Section **Materials** → slot 0 → mets **MI_Factory_Base_01**. (Survole pour vérifier le chemin
     `/Game/FactoryGame/-Shared/Material`. S'il n'apparaît pas, laisse le matériau du mesh pour l'instant.)
5. **Compile** (bouton en haut-gauche) puis **Save** (Ctrl+S).

**Test palier 1 :** ferme l'éditeur → Manager **Ship** (worktree `turrets`) → lance le jeu →
`/turret unlock` → construis la **Tourelle de defense**. **Tu dois enfin voir la base** (la caisse
`SM_Turret_Base`). Si oui : le passage en BP règle l'invisibilité, on continue. Si non : dis-le moi
avant d'aller plus loin (on regarde le matériau / l'échelle du mesh).

---

## Étape 3 — Tête pivotante (yaw)

1. Rouvre `BP_Turret`. Panneau **Components** → **+ Add** → **Static Mesh Component**. Renomme
   `YawMesh`. Laisse-le **enfant de Root**.
2. Sélectionne `YawMesh` → Details :
   - **Static Mesh** → `SM_Turret_Yaw`.
   - **Materials** → `MI_Factory_Base_01`.
   - **Transform > Location** → mets **Z** à la hauteur du sommet de la base (essaie `200` = 2 m ;
     on ajuste à l'œil ensuite pour que la tête pose bien sur la caisse).
3. **LE POINT CLÉ — le tag.** Toujours dans Details de `YawMesh`, déroule tout en bas la section
   **Tags** (ou **Component Tags**). Clique **+** pour ajouter un élément, et écris **exactement**
   `hp.yaw`. C'est ce tag qui permet au C++ de retrouver la tête pour la faire pivoter.
4. **Compile** + **Save**.

---

## Étape 4 — Canon (pitch)

1. **+ Add** → **Static Mesh Component**. Renomme `BarrelMesh`.
2. **Glisse `BarrelMesh` SUR `YawMesh`** dans la liste des Components : il doit devenir **enfant de
   YawMesh** (indenté dessous). C'est indispensable : le canon doit suivre la tête quand elle tourne.
3. Sélectionne `BarrelMesh` → Details :
   - **Static Mesh** → `SM_Turret_Barrel`.
   - **Materials** → `MI_Factory_Base_01`.
   - **Transform > Location** → **Z** ≈ `100` (1 m au-dessus de l'origine de la tête, l'axe de
     tourillon). On ajuste à l'œil pour que le canon sorte au bon endroit.
   - Section **Tags** → **+** → écris **exactement** `hp.pitch`.
4. **Compile** + **Save**.

---

## Étape 5 — Test final (visée)

1. Ferme l'éditeur → Manager **Ship** (worktree `turrets`) → lance le jeu.
2. `/turret unlock` (si pas déjà fait), construis la tourelle.
3. `/turret ammo 100` (vise la tourelle), puis `/spawn hog`.

**Attendu :** la **tête pivote** vers le hog et le **canon s'incline** pour le viser, puis tire
(tracer) une fois en joue. Le tir part du bout du canon si le socket `Muzzle` a bien été importé.

### Réglages fins (tout est en C++, pas dans le BP)
- Tête/canon mal positionnés (flottent, s'enfoncent) → ajuste les **Location Z** de `YawMesh` /
  `BarrelMesh` dans le BP (Compile + Save + Ship). C'est le seul réglage visuel qui reste dans l'éditeur.
- Vitesse de rotation, tolérance de visée, portée, dégâts, cadence → `UHP_TurretComponent`
  (`TraverseSpeed`, `AimTolerance`, `Range`, `Damage`, `FireInterval`) ou à chaud via `/turret set`.

---

## Résumé du contrat BP ↔ C++

| Le BP fournit | Le C++ attend |
|---|---|
| `BaseMesh` (FGColoredInstancedMeshProxy) | rien de spécial — juste la silhouette |
| `YawMesh` (Static Mesh Comp), tag **`hp.yaw`** | le fait pivoter autour de Z vers la cible |
| `BarrelMesh` (enfant de YawMesh), tag **`hp.pitch`** | le fait basculer autour de Y ; tire depuis son socket `Muzzle` |
