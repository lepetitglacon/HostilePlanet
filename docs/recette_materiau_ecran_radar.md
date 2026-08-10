# Recette — le matériau d'écran du radar

> **Objectif** : créer `M_HP_ScannerScreen`, le matériau qui affiche notre image sur l'écran du
> scanner d'objets. C'est la seule étape éditeur du radar (voir [plan_radar_mobs.md](plan_radar_mobs.md)).
> **Statut** : à faire
> **Dernière mise à jour** : 2026-08-10

## Pourquoi cette étape existe

L'écran du scanner est **un mesh squelettique**. Unreal refuse d'y poser un matériau qui n'a pas
été compilé avec le drapeau **« Used with Skeletal Mesh »**, et affiche à la place le matériau par
défaut — le damier gris. Ce drapeau est décidé à la **cuisson** : impossible de l'ajouter au
matériau du moteur depuis le code, à l'exécution.

Mesuré en jeu le 2026-08-10, log du jeu :

```
Warning: Material MID_Widget3DPassThrough_Opaque_OneSided missing bUsedWithSkeletalMesh=True!
         Default Material will be used in game.
```

Il nous faut donc **notre** matériau, avec ce drapeau coché. Il ne fait qu'une chose : afficher une
texture, sans éclairage. Deux nœuds.

## Prérequis

- [ ] Le worktree `defense-v04` est monté.
- [ ] Le jeu est **fermé** (l'éditeur et le jeu ne peuvent pas tenir la même DLL).

## Étapes

### Étape 1 — Ouvrir l'éditeur Unreal

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./build.sh && ./run-editor.sh
```

**Résultat attendu** : l'éditeur s'ouvre sur le projet FactoryGame. Le chargement prend plusieurs
minutes la première fois.

### Étape 2 — Créer le dossier du matériau

Dans le panneau **Content Browser** (en bas de l'écran), colonne de gauche, déplie
**Content → HostilePlanet**. Tu dois y voir les dossiers `Audio`, `Buildables`, `Creatures`,
`Narrative`, `Weapons`.

Clic droit sur **HostilePlanet** → **New Folder**. Nomme-le `UI`.

**Résultat attendu** : un dossier `UI` apparaît sous `HostilePlanet`.

### Étape 3 — Créer le matériau

Double-clique sur le dossier `UI` pour entrer dedans. Clic droit dans la zone vide de droite →
**Material** (tout en haut de la liste, pas « Material Instance » ni « Material Function »).

Nomme-le exactement : `M_HP_ScannerScreen`

**Résultat attendu** : une icône de sphère damier apparaît, nommée `M_HP_ScannerScreen`.

### Étape 4 — Régler le matériau

Double-clique sur `M_HP_ScannerScreen` : l'éditeur de matériau s'ouvre. Clique sur un endroit
**vide** du graphe (pas sur un nœud) pour que le panneau **Details** (à gauche) affiche les
réglages du matériau lui-même.

Dans **Details**, règle :

| Section | Réglage | Valeur |
|---|---|---|
| Material | **Material Domain** | `Surface` (déjà le défaut) |
| Material | **Blend Mode** | `Opaque` |
| Material | **Shading Model** | `Unlit` |
| Material | **Two Sided** | coché |
| Usage | **Used with Skeletal Mesh** | **coché — c'est LA raison de cette recette** |

> 💡 La section **Usage** est repliée par défaut, tout en bas du panneau Details. Si tu ne la vois
> pas, tape `skeletal` dans la barre de recherche en haut du panneau Details.

**Résultat attendu** : le nœud principal du graphe (celui qui porte le nom du matériau) n'a plus
que deux entrées actives, **Emissive Color** et **Opacity Mask** — c'est la signature du mode
`Unlit`.

### Étape 5 — Ajouter le paramètre de texture

Clic droit dans le graphe → tape `TextureSampleParameter2D` dans la recherche → valide.

> 💡 Le nœud apparaît sous **deux** catégories, *Texture* et *Parameters* : c'est le même, prends
> celle que tu veux. Une fois posé, il s'affiche sous le nom court `Param2D`.

Sélectionne le nœud créé, et dans **Details** :

| Réglage | Valeur |
|---|---|
| **Parameter Name** | `HP_Screen` (exactement, le C++ cherche ce nom) |
| **Sampler Type** | `Color` (la valeur par défaut — ne pas y toucher) |

> 💡 **Ne pas mettre `Linear Color`.** Le nœud arrive avec une texture par défaut
> (`/Engine/EngineResources/DefaultTexture`) qui est en sRGB, et l'éditeur refuse alors de
> compiler : *« Sampler type is Linear Color, should be Color »*. C'est le C++ qui s'aligne : la
> render target du radar est créée en `RTF_RGBA8_SRGB`, donc `Color` est le bon réglage des deux
> côtés.

**Résultat attendu** : le nœud affiche `Param2D 'HP_Screen'` avec une vignette de texture, et aucun
message d'erreur en bas de l'éditeur de matériau.

### Étape 6 — Brancher et compiler

Tire un fil depuis la sortie **RGB** du nœud de texture (la première petite broche à droite, celle
sans lettre) jusqu'à l'entrée **Emissive Color** du nœud principal.

Clique sur **Apply** puis **Save** dans la barre d'outils en haut à gauche.

**Résultat attendu** : la sphère d'aperçu (en haut à gauche) devient uniformément colorée, et la
barre d'état ne montre aucune erreur de compilation.

### Étape 7 — Fermer l'éditeur et rebrancher le code

Ferme l'éditeur. Le C++ chargera le matériau par son chemin :
`/HostilePlanet/UI/M_HP_ScannerScreen.M_HP_ScannerScreen`

Je m'occupe de cette partie — elle remplace la liste des matériaux du moteur dans
[HP_ScannerRadar.cpp](../Source/HostilePlanet/Private/Scanner/HP_ScannerRadar.cpp).

## Vérification finale

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./alpakit.sh
```

- [ ] En jeu, `/radar full`, scanner en main : le cadran vert occupe tout l'écran.
- [ ] Plus de damier gris, plus de bande FICSIT, plus d'arc orange.
- [ ] `/radar off` : l'écran du jeu revient intact.

## Pièges & précisions

- Si **l'écran reste un damier gris** → « Used with Skeletal Mesh » n'est pas coché, ou le matériau
  n'a pas été sauvegardé. Le log du jeu le dit mot pour mot :
  `missing bUsedWithSkeletalMesh=True! Default Material will be used in game`.
- Si **le jeu se ferme d'un coup sur `/radar full`** → c'est le même défaut, en pire : le matériau a
  été cuit sans sa variante pour mesh squelettique, la création du pipeline graphique échoue
  (`error 80070057`) et Unreal traite un shader manquant comme une **erreur fatale**, sans dialogue.
  Le code refuse désormais ce matériau au lieu de le poser, donc le crash ne peut plus revenir :
  le log dit alors `refuse les mesh squelettiques (case « Used with Skeletal Mesh » non cochee)`.
  **La façon la plus sûre de vérifier la case**, c'est ce message : s'il apparaît, elle n'est pas
  prise en compte, quelle que soit ce que montre l'éditeur.
- Le drapeau se décide **à la cuisson** : après l'avoir coché, il faut **sauvegarder le matériau**
  puis refaire `./alpakit.sh`. Un `alpakit` lancé avant la sauvegarde empaquette l'ancienne version,
  et rien ne le signale.
- Si **l'écran est noir** → le nom du paramètre ne correspond pas. Il doit être exactement
  `HP_Screen`, sans espace ni majuscule différente.
- Si **l'écran est blanc uni** → le fil part de la mauvaise broche : c'est **RGB** qu'il faut
  brancher, pas `A` ni `R`.
- Si l'éditeur affiche `Sampler type is Linear Color, should be Color` → le **Sampler Type** du
  nœud a été changé. Le remettre à `Color` : c'est la texture par défaut du nœud (en sRGB) qui fixe
  la règle, et le C++ crée sa render target en sRGB pour s'y conformer.
- Si **le matériau n'apparaît pas dans le mod empaqueté** → il a été créé hors de
  `Content/HostilePlanet/`. Seul ce dossier part avec le mod.

## Journal

- 2026-08-10 — création, après l'échec du matériau du moteur `Widget3DPassThrough` (refusé sur un
  mesh squelettique faute du drapeau d'usage, cuit dans le build).
