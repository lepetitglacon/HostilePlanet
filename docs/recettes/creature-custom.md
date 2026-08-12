# Recette — le scorpion, de Blender au mob jouable

> **Objectif** : passer du scorpion riggé sous Blender à une créature hostile qu'on fait apparaître en jeu avec `/spawn scorpion`.
> **Statut** : jalon 1 atteint (le scorpion apparaît en jeu) — jalon 2 (animations) en pause
> **Dernière mise à jour** : 2026-08-06

## Contexte

Le mesh et le squelette existent déjà : [`docs/blender_satisfactory_scorpion.py`](blender_satisfactory_scorpion.py)
génère 48 os / 752 verts / 470 faces, `root` à l'origine, ~2,33 m de long. Cette recette couvre
tout ce qui vient **après** : export FBX, import Unreal, coquille Blueprint, branchement à la
commande de chat, test en jeu.

**Hors périmètre** : la modélisation elle-même (c'est le script) et les animations (jalon 2, en bas
de ce document). À la fin du jalon 1 le scorpion apparaît, aggro et attaque — mais il **glisse sans
animation**. C'est volontaire : on prouve que la créature vit avant d'investir dans les anims.

Comme je débute en UE5, chaque manip éditeur est détaillée clic par clic.

## Décisions

- **Le BP du scorpion hérite de `Char_Hog`, pas de `AFGEnemy` nu.** Le jeu n'a aucune sous-classe C++
  concrète de créature : Hog, Spitter et Stinger sont 100 % Blueprint (cf.
  [`docs/Mob_Hierarchy_Guide.md`](Mob_Hierarchy_Guide.md) §6). Hériter de `Char_Hog` récupère
  gratuitement son controller, son Behavior Tree, sa perception, son aggro et ses actions d'attaque
  — on n'a plus qu'à remplacer le Skeletal Mesh. C'est déjà le pattern de `Char_HP_Runner`.
  *Alternative écartée* : partir de `BP_Creature` et tout reconfigurer (BT, perception, actions,
  courbes d'aggro) — beaucoup plus long pour le même résultat visible.
- **L'export FBX est scripté**, pas fait à la main via `File > Export`. Les réglages FBX d'un
  skeletal mesh sont nombreux et une seule case oubliée casse l'import. Voir le piège `add_leaf_bones`
  en fin de document.

## Prérequis

- [ ] Blender ouvert sur `/home/esteban/SatisfactoryModding/assets/creatures/scorpion.blend`, scorpion généré
- [ ] Worktree Manager démarré → http://localhost:7799 (`./launch.sh --bg` dans `worktree-manager/`)
- [ ] Le worktree visé est **monté** (badge « monté ») — au moment d'écrire, c'est `nests-v02`
- [ ] Le jeu Satisfactory est **fermé** (la DLL est verrouillée quand il tourne)

---

## Jalon 1 — Le scorpion apparaît et attaque

### Étape 1 — Exporter le FBX depuis Blender

Ouvrir [`docs/blender_satisfactory_scorpion.py`](blender_satisfactory_scorpion.py) et passer la
constante en haut du fichier à `True` :

```python
EXPORT_FBX = True
```

Puis relancer le script (onglet **Scripting** → **Run Script**, ou `Alt+P`).

**Résultat attendu** : dans la console Blender,

```
[OK] Scorpion genere : 48 os, 470 faces.
[HP] Exporte : .../Mods/HostilePlanet/docs/fbx/SK_Scorpion.fbx
```

Le fichier fait ~134 Ko. Remettre `EXPORT_FBX = False` après coup, pour ne pas réécrire le FBX à
chaque régénération.

**Contrôle du FBX avant de l'importer** — évite un aller-retour dans l'éditeur. Depuis
`Mods/HostilePlanet/` :

```bash
python3 docs/check_fbx.py docs/fbx/SK_Scorpion.fbx
```

**Résultat attendu** :

```
UnitScaleFactor    : 1
Lcl Scaling racine : 100

TAILLE VUE PAR UE5 : 232.9 x 143.2 x 122.2 cm  (la plus grande = la longueur)
Sommets            : 752
Os / noeuds        : 50
UV                 : oui (3742 coords)
Os 'root'          : oui
Os '_end' parasites: aucun

OK -- ce FBX peut etre importe.
```

L'outil sort en code retour 1 et explique quoi faire si un des points cloche. Il est générique :
il marche sur n'importe quel FBX du mod.

> 💡 **La taille d'un FBX ne se lit pas dans les coordonnées des sommets.** Selon le réglage
> *Apply Scalings*, Blender range le facteur mètres → centimètres soit dans l'en-tête du fichier
> (`UnitScaleFactor`), soit dans la transformation de l'objet (`Lcl Scaling`). UE5 **ignore
> l'en-tête**. C'est pour ça que le script multiplie l'un par l'autre plutôt que de lire les sommets
> — et pourquoi un FBX « qui a l'air bon » peut donner un mesh 100× trop petit.

> 💡 Ne pas utiliser [`docs/blender_export_fbx.py`](blender_export_fbx.py) ici : ce script générique
> est fait pour des **static meshes** (il détache les parents et n'exporte pas d'armature).

> 💡 **Ouvrir le fichier depuis le disque**, ne pas coller son contenu dans un nouveau bloc texte :
> dans l'éditeur Text de Blender, **Text > Open** puis choisir le `.py`. Un script collé n'a pas de
> chemin sur disque et le script ne peut plus déduire où écrire le FBX (voir *Pièges*).

### Étape 2 — Compiler pour l'éditeur et l'ouvrir

Le C++ doit être à jour côté éditeur avant d'importer des assets.

1. Ouvrir http://localhost:7799
2. Sur la ligne du worktree monté, cliquer **Build** (l'éditeur doit être fermé)
3. Attendre le badge **« éditeur à jour »**
4. Cliquer **Ouvrir l'éditeur**

**Résultat attendu** : l'éditeur Unreal s'ouvre sur le projet FactoryGame.

### Étape 3 — Rendre le contenu du mod visible dans le Content Browser

Sans ça, le dossier du mod est invisible et on ne peut rien y ranger.

1. En bas de l'écran, la fenêtre **Content Browser**
2. Bouton **Settings** (coin haut-droit du Content Browser)
3. Cocher **Show Plugin Content** (et **Show Engine Content** tant qu'à faire)

**Résultat attendu** : dans l'arborescence de gauche apparaît un dossier **HostilePlanet Content**.

### Étape 4 — Créer le dossier d'accueil

1. Clic droit sur **HostilePlanet Content** → **New Folder**
2. Le nommer `Creatures`
3. Entrer dedans, re-clic droit → **New Folder** → `Scorpion`

**Résultat attendu** : le chemin `/HostilePlanet/Creatures/Scorpion` existe.

### Étape 5 — Importer le FBX comme Skeletal Mesh

1. Être dans `/HostilePlanet/Creatures/Scorpion`
2. Bouton **Import** (en haut à gauche du Content Browser)
3. Choisir `Mods/HostilePlanet/docs/fbx/SK_Scorpion.fbx`
4. Dans la fenêtre **FBX Import Options** qui s'ouvre :
   - **Skeletal Mesh** : ✅ **coché**
   - **Skeleton** : laisser **None** (c'est le premier import, il faut créer le squelette)
   - **Import Mesh** : ✅
   - **Import Normals** : dans *Mesh > Advanced*, mettre **Normal Import Method = Import Normals**
   - **Import Animations** : ❌ décoché (il n'y a pas d'anim dans ce FBX)
   - **Import Materials** : ❌ décoché (on fera le matériau à la main, étape 7)
5. Cliquer **Import All**

**Résultat attendu** : trois assets apparaissent dans le dossier —
`SK_Scorpion` (Skeletal Mesh), `SK_Scorpion_Skeleton` (Skeleton), `SK_Scorpion_PhysicsAsset`.

> 💡 Un avertissement du type « no smoothing group information » est sans gravité pour un mesh
> low-poly en flat shading.

### Étape 6 — Vérifier l'échelle et l'orientation

C'est le contrôle qui rattrape 90 % des problèmes d'import. Unreal travaille en **centimètres**,
Blender en mètres : le scorpion doit arriver à **~233 cm de long**, pas 2,33 ni 23 300.

1. Double-cliquer sur `SK_Scorpion` → l'éditeur de Skeletal Mesh s'ouvre
2. Dans le viewport, activer l'affichage des infos : menu **Character** → **Bounds**
3. Lire les dimensions affichées

**Résultat attendu** : l'**Approx Size** affiché en haut à gauche du viewport est de l'ordre de
**123 × 267 × 191**. Unreal annonce des bounds un peu plus larges que la géométrie stricte
(122 × 233 × 143 cm mesurés dans le FBX) — c'est l'ordre de grandeur qui compte : ~2,5 m, pas 2,5 cm.
Le scorpion doit être **debout, pattes vers le bas**, pinces pointant vers l'**avant** (axe X positif
d'Unreal, l'axe rouge).

Si le scorpion est **couché sur le flanc ou sur le dos**, c'est un réglage d'export à reprendre à
l'étape 1. S'il est simplement **tourné autour de la verticale**, c'est normal — ça se règle au
composant Mesh du Blueprint, à l'étape 10.

### Étape 7 — Créer un matériau placeholder

Le mesh arrive sans matériau (on a décoché *Import Materials*) et s'affiche donc en gris ou en
damier magenta.

1. Clic droit dans `/HostilePlanet/Creatures/Scorpion` → **Material**
2. Le nommer `M_Scorpion`
3. Double-cliquer dessus pour ouvrir l'éditeur de matériau
4. Clic droit dans le graphe → chercher **Constant3Vector** → l'ajouter
5. Double-cliquer sur le nœud pour choisir une couleur sable (R 0.62 / G 0.48 / B 0.22)
6. Tirer un fil de sa sortie vers l'entrée **Base Color** du nœud principal
7. **Save** puis fermer

Puis assigner :

1. Rouvrir `SK_Scorpion`
2. Panneau **Asset Details** (à droite) → section **Material Slots**
3. Sur le slot 0, choisir `M_Scorpion` dans la liste déroulante
4. **Save**

**Résultat attendu** : le scorpion est sable uni dans le viewport, plus de damier magenta.

### Étape 8 — Créer les sockets

Deux points d'ancrage servent aux attaques. Ils se créent sur le **Skeleton**, pas sur le mesh.

1. Double-cliquer sur `SK_Scorpion_Skeleton`
2. Panneau **Skeleton Tree** (à gauche) — la liste des 48 os

**Socket de venin** (tir de projectile) :

3. Dérouler jusqu'à l'os `socket_venom` (tout au bout de la chaîne `tail_01…05 > telson`)
4. Clic droit dessus → **Add Socket**
5. Renommer le socket créé en `VenomMuzzle` (F2, ou clic droit → *Rename*)

**Sockets de pince** (point d'accroche d'un grab) :

6. Clic droit sur `claw_manus_l` → **Add Socket** → renommer `ClawGrip_L`
7. Le placer **à la souris**, pas en tapant des chiffres : socket sélectionné, presser **W** dans le
   viewport pour l'outil de déplacement, puis tirer les flèches du gizmo jusqu'au creux entre les
   deux doigts. Les **Relative Location** se remplissent toutes seules.
8. Répéter sur `claw_manus_r` → `ClawGrip_R`
9. **Save**

**Résultat attendu** : trois sockets listés sous leurs os respectifs dans le Skeleton Tree, et les
deux `ClawGrip` visibles entre les doigts de chaque pince. L'ordre de grandeur est de **8 à 15 cm**
depuis l'origine de l'os (la paume fait ~24 cm de long).

> 💡 Les **Relative Location** d'Unreal sont en **centimètres**. Si une valeur de l'ordre de `0.08`
> semble être la bonne, ce n'est pas le socket qui est mal réglé : c'est que le mesh a été importé
> 100× trop petit. Vérifier l'**Approx Size** affiché en haut à gauche du viewport — il doit être de
> l'ordre de `123x267x191`, pas de `1x2x2`.

### Étape 9 — Créer le Blueprint de créature

On dérive de `Char_Hog` pour hériter de tout son comportement.

1. Dans le Content Browser, chercher `Char_Hog` (barre de recherche, en haut)
   — il est dans `/Game/FactoryGame/Character/Creature/Enemy/Hog/`
2. **Clic droit** dessus → **Create Child Blueprint Class**
3. Le nommer `Char_HP_Scorpion` et le ranger dans `/HostilePlanet/Creatures/Scorpion`
4. Double-cliquer pour l'ouvrir

**Résultat attendu** : l'éditeur de Blueprint s'ouvre, avec un composant **Mesh** hérité qui porte
encore le modèle du Hog.

### Étape 10 — Brancher le Skeletal Mesh du scorpion

1. Dans le panneau **Components** (haut gauche), cliquer sur le composant **Mesh**
2. Dans le panneau **Details** (à droite), section **Mesh** :
   - **Skeletal Mesh** → choisir `SK_Scorpion`
3. Section **Animation** juste en dessous :
   - **Anim Class** → **None**

L'étape *Anim Class = None* est **obligatoire** : l'AnimBP du Hog référence les os du Hog, qui
n'existent pas dans notre squelette. La laisser branchée fait spammer des erreurs et peut planter.

4. Toujours dans **Details**, section **Transform** du composant Mesh : vérifier que le scorpion
   n'est ni enfoncé dans le sol ni flottant. Ajuster **Location Z** si besoin (la capsule de
   collision du Hog n'a pas les proportions d'un scorpion).
5. **Orientation** — dans le viewport, la flèche **rouge** est l'avant de la créature. Le scorpion
   est modélisé avec les pinces vers +Y (convention Blender) alors qu'Unreal attend +X : il arrive
   donc tourné. Régler **Rotation Z** du composant Mesh jusqu'à ce que les pinces suivent la flèche
   rouge — essayer **-90**, **90**, puis **180**.
6. **Compile** puis **Save**

**Résultat attendu** : dans le viewport du Blueprint, le scorpion est posé dans la capsule, pattes
au niveau du bas de la capsule.

> 💡 La capsule de collision est héritée du Hog. Un scorpion est plus long et plus bas : si en jeu il
> s'accroche aux murs ou lévite, c'est elle qu'il faut retoucher (composant **CapsuleComponent** →
> *Capsule Half Height* / *Capsule Radius*).

### Étape 11 — Fermer l'éditeur

Les étapes suivantes touchent au C++ : l'éditeur doit être fermé pour que la DLL puisse être
recompilée.

### Étape 12 — Ajouter le scorpion à la commande `/spawn`

Philosophie du projet : tout système arrive avec sa commande de chat qui le pilote. Éditer
[`Source/HostilePlanet/Private/Creatures/HP_SpawnCommand.cpp`](../Source/HostilePlanet/Private/Creatures/HP_SpawnCommand.cpp),
dans le **constructeur** `AHP_SpawnCommand::AHP_SpawnCommand()`, à la suite du bloc `RunnerClass` :

```cpp
	// Le scorpion : Blueprint enfant de Char_Hog, mesh custom (cf. docs/recette_mob_scorpion.md).
	static ConstructorHelpers::FClassFinder<AFGCreature> ScorpionClass(
		TEXT("/HostilePlanet/Creatures/Scorpion/Char_HP_Scorpion.Char_HP_Scorpion_C"));
	if (ScorpionClass.Succeeded())
	{
		CreatureClasses.Add(TEXT("scorpion"), ScorpionClass.Class);
	}
```

**Résultat attendu** : le fichier compile. Rien d'autre à modifier — `ExecuteCommand_Implementation`
résout déjà n'importe quelle entrée de `CreatureClasses`.

> 💡 `ConstructorHelpers::FClassFinder` **doit** rester dans le constructeur. Le même appel ailleurs
> compile mais provoque un crash fatal au chargement.

### Étape 13 — Committer, puis shipper

L'empreinte du Worktree Manager inclut le commit : shipper avant de committer fait mentir le badge
« dans le jeu ».

```bash
cd /home/esteban/SatisfactoryModding/SatisfactoryModLoader/Mods/HostilePlanet && git add -A && git commit -m "feat(creatures): scorpion custom (mesh riggé Blender + BP + /spawn scorpion)"
```

Puis dans le Worktree Manager, sur la ligne du worktree monté : bouton **Ship**.

**Résultat attendu** : badge **« dans le jeu »** sur cette ligne.

### Étape 14 — Tester en jeu

1. Lancer Satisfactory (Heroic / Proton)
2. Charger une partie — de préférence le bac à sable *No Build Cost + Unlock All Tiers*
3. Ouvrir le chat et taper :

```
/spawn scorpion 3
```

**Résultat attendu** : le message `3 'scorpion' apparu(s).` en vert, et trois scorpions apparaissent
en cercle autour du joueur. Ils doivent **aggro et venir au contact** (comportement hérité du Hog).

Ils glissent sans bouger les pattes — c'est attendu à ce stade, l'`Anim Class` est à `None`.

## Vérification finale — jalon 1

- [ ] `/spawn scorpion` répond en vert et fait apparaître la créature
- [ ] Le scorpion est à l'échelle (≈ 2,3 m, comparable à un Hog), pas minuscule ni géant
- [ ] Il est posé au sol, pas enfoncé ni flottant
- [ ] Il **avance dans la direction où pointent ses pinces** (sinon : Rotation Z du composant Mesh)
- [ ] Il est sable uni, pas en damier magenta
- [ ] Il détecte le joueur et vient au contact
- [ ] Il prend des dégâts et meurt

---

## Jalon 2 — Les animations

À faire une fois le jalon 1 vert. Résumé des opérations ; ce bloc sera détaillé quand on y arrivera.

1. **Animer sous Blender** : au minimum `Idle`, `Walk`, `Attack`. Passer `bake_anim=True` dans
   `export_fbx()` de [`docs/blender_satisfactory_scorpion.py`](blender_satisfactory_scorpion.py).
2. **Réimporter** en pointant cette fois **Skeleton = `SK_Scorpion_Skeleton`** (surtout pas `None`,
   sinon Unreal crée un second squelette incompatible).
3. **Créer l'AnimBP** : clic droit → *Animation* → *Animation Blueprint*, classe parente
   **`FGCreatureAnimInstance`**, squelette `SK_Scorpion_Skeleton`. Y brancher une State Machine
   Idle ↔ Walk ↔ Attack.
4. **Rebrancher** : dans `Char_HP_Scorpion`, composant Mesh → **Anim Class** = la nouvelle AnimBP
   (on annule le `None` de l'étape 10).
5. **Notifies** : poser un notify sur la frame d'impact de `Attack` pour que les dégâts partent au
   bon moment.

Ensuite seulement viennent les actions custom (`UFGCreatureActionAmmoAttack` sur le socket
`VenomMuzzle`, `UFGCreatureActionLeapGrabAttack` sur `ClawGrip_L/R`), qui ont besoin d'animations
pour être crédibles.

---

## Pièges & précisions

- Si l'export lève **`NotADirectoryError: Not a directory: '.../scorpion.blend/fbx'`** → le script a
  été **collé** dans un bloc texte de Blender au lieu d'être ouvert depuis le disque. Dans ce cas
  `__file__` existe quand même, mais vaut un pseudo-chemin *interne* au `.blend`
  (`/.../scorpion.blend/Text`), dont le dossier parent est le `.blend` lui-même. Le script gère
  maintenant ce cas et retombe sur `FBX_DIR_DEFAUT` ; si le chemin du repo change, c'est la constante
  `FBX_DIR` en haut du script qu'il faut renseigner.
- Si **des os `_end` parasites apparaissent dans le Skeleton Tree** → l'export s'est fait avec
  *Add Leaf Bones* → réexporter via le script (il force `add_leaf_bones=False`), pas via
  `File > Export` à la main.
- Si **l'os `root` a disparu à l'import** → l'export a été fait avec
  `use_armature_deform_only=True`, qui supprime les os sans vertex group — et `root` n'en a pas,
  par construction. Sans `root`, plus de root motion. Le script le laisse à `False`.
- Si **le scorpion arrive ~100× trop petit** (quelques centimètres) → c'est le réglage
  *Apply Scalings* de l'export. Avec **`FBX All`** (`apply_scale_options='FBX_SCALE_ALL'`), Blender
  range le facteur mètres → centimètres dans l'en-tête du FBX (`UnitScaleFactor=100`) et laisse les
  coordonnées en mètres. UE5 **ignore cet en-tête** et lit 2,33 au lieu de 233 → mesh minuscule.
  Il faut **`All Local`** (`FBX_SCALE_NONE`), qui applique le facteur à la géométrie. Le script est
  corrigé ; utiliser le contrôle de l'étape 1 pour vérifier avant d'importer.
- Si **le scorpion arrive ~100× trop grand** → là c'est bien l'unité de la scène Blender.
  Vérifier *Scene Properties > Units > Unit Scale = 1.0* et **corriger à la source**, jamais par un
  scale de rattrapage dans le BP.
- Si l'import affiche **« Mesh 'SK_Scorpion' has no UV set. Creating a default set. »** → le mesh
  n'avait pas d'UV. Sans gravité pour un matériau de couleur unie, mais toute texture posée ensuite
  serait ininterprétable. Le script déplie maintenant les UV automatiquement (Smart UV Project) :
  réexporter et réimporter fait disparaître l'avertissement.
- Si **l'armature arrive tordue ou les animations partent de travers** → l'export a été fait avec
  *Apply Transform* (`bake_space_transform=True`), connu pour casser les skeletal meshes. Le script
  le laisse à `False` ; l'orientation est portée par *Forward = -Z* / *Up = Y*.
- Si **le scorpion est couché sur le flanc ou sur le dos** → là c'est bien l'export : vérifier
  `axis_forward='-Z'` et `axis_up='Y'`, et que `bake_space_transform` est à `False`.
- Si **le scorpion regarde à côté / à 180°** (il pivote autour de la verticale) → c'est la
  différence de convention d'axe avant entre Blender (+Y) et Unreal (+X). Ça se corrige au
  **Rotation Z du composant Mesh** dans le Blueprint, et **pas** en réexportant : cette rotation est
  purement visuelle, elle ne touche ni la capsule de collision ni l'orientation de l'acteur, donc
  l'IA se déplace toujours correctement. C'est le setup standard d'Unreal — le mannequin d'Epic
  porte lui aussi un Yaw de -90° sur son composant Mesh.
- Si **l'éditeur spamme des erreurs d'os introuvable** → l'`Anim Class` du Hog est encore branchée
  sur notre mesh (étape 10). La mettre à `None`.
- Si **`/spawn scorpion` répond « Type inconnu »** → le `FClassFinder` a échoué : le chemin de
  l'asset ne correspond pas. Le récupérer exactement depuis l'éditeur (clic droit sur
  `Char_HP_Scorpion` → **Copy Reference**) et vérifier le suffixe `_C` final.
- Si **le jeu ne voit pas le changement** → vérifier le badge du Worktree Manager. « dans le jeu /
  périmé » = le jeu tourne encore l'ancien code, il faut re-**Ship**.
- Si **le Build échoue en disant que la DLL est verrouillée** → Satisfactory tourne encore. Le fermer.

## Rollback

- **Annuler le C++** : `git checkout -- Source/HostilePlanet/Private/Creatures/HP_SpawnCommand.cpp`
  puis re-**Ship**.
- **Annuler les assets** : supprimer le dossier `/HostilePlanet/Creatures/Scorpion` depuis le Content
  Browser (clic droit → *Delete*), puis **Build**.
- **Annuler le FBX** : `git checkout -- docs/fbx/SK_Scorpion.fbx` (ou le supprimer, il est
  regénérable par le script).

## Références

- [`docs/blender_satisfactory_scorpion.py`](blender_satisfactory_scorpion.py) — génération du mesh + rig, et l'export FBX
- [`docs/check_fbx.py`](check_fbx.py) — contrôle d'un FBX (taille réelle, os, UV) sans ouvrir l'éditeur
- [`docs/Mob_Hierarchy_Guide.md`](Mob_Hierarchy_Guide.md) — hiérarchie réelle des classes de créatures, §6 pour un mob custom
- [`docs/recette_BP_Turret.md`](recette_BP_Turret.md) — même format de recette, pour un buildable
- [`Source/HostilePlanet/Private/Creatures/HP_SpawnCommand.cpp`](../Source/HostilePlanet/Private/Creatures/HP_SpawnCommand.cpp) — la commande `/spawn`

## Journal

- 2026-08-06 — création : jalon 1 (export → import → BP → `/spawn` → test) et plan du jalon 2 (anims)
- 2026-08-06 — étape 1 exécutée, `docs/fbx/SK_Scorpion.fbx` produit et vérifié (48 os, 0 leaf bone) ;
  ajout du piège `NotADirectoryError` (script collé dans un bloc texte Blender)
- 2026-08-06 — correction du **scale d'export** (`FBX All` → `All Local`, mesh 100× trop petit dans
  UE) et de `bake_space_transform` ; ajout du **dépliage UV** automatique. Même correction reportée
  dans [`docs/blender_satisfactory_mob.py`](blender_satisfactory_mob.py), qui portait la même
  consigne erronée.
- 2026-08-06 — FBX réexporté et validé par le nouvel outil [`docs/check_fbx.py`](check_fbx.py)
  (232,9 cm, `root` présent, UV, 0 leaf bone). Le contrôle de l'étape 1 passe par cet outil.
- 2026-08-06 — import UE vérifié en vrai (Approx Size 123×267×191) ; étape 6 recalée sur cette
  valeur, étape 8 réécrite (placement des sockets au gizmo plutôt qu'en tapant des coordonnées) et
  l'hypothèse en suspens sur l'offset des `ClawGrip` est levée.
- 2026-08-06 — étapes 1 à 13 exécutées. Assets dans `Content/Creatures/Scorpion/`, `/spawn scorpion`
  branché, commit `01e9692`, Ship OK (`installed: true`, `upToDate: true`). Reste l'étape 14 : le
  test en jeu.
- 2026-08-06 — **correction d'une consigne erronée** : le document affirmait qu'il ne fallait pas
  compenser une mauvaise orientation par une rotation du composant Mesh, sous prétexte que l'IA s'en
  trouverait décalée. C'est faux — cette rotation est purement visuelle. Étape 10 complétée d'un
  point sur le Rotation Z, et le piège distingue maintenant « couché » (export) de « tourné autour
  de la verticale » (composant Mesh).
