# Visée dans un scope (ADS) — fusil de précision

> **Objectif** : comprendre comment les jeux modernes (Call of Duty & co) font la visée au scope, décider de notre technique, et ramener le fusil du worktree `weapon-scope` dans la 0.4 avec une vraie lunette.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-09

## Contexte

Le fusil `AHP_PrecisionRifle` existe déjà dans le worktree `weapon-scope` (branche
`feat/weapon-scope`), **non committé** : classe C++ héritant de `AFGWeapon`, mesh du Rifle
vanilla, commande `/hp rifle`, et une visée clic-droit qui baisse le FOV à 30° et réduit la
dispersion. Il manque la vraie visée dans l'optique — **semi-réaliste type ACOG, œil dans le
tube, réticule au centre, même pour le sniper** — et le portage vers la branche
`feat/v0.4-defense` (worktree `defense-v04`, actuellement monté).

Hors périmètre : équilibrage des dégâts, mesh custom définitif du fusil.

## Les techniques des jeux modernes (état de l'art)

### Le zoom n'est PAS un shader : c'est le FOV de la caméra

Un rendu 3D projette un angle de vue (FOV) sur toute la largeur de l'écran. Si on réduit cet
angle, la même surface d'écran affiche une portion plus petite du monde → tout paraît plus
gros. C'est **le** mécanisme de zoom de tous les FPS ; aucun shader n'agrandit quoi que ce soit.

Grossissement ≈ `tan(FOV_base/2) / tan(FOV_zoom/2)`. Avec un FOV de base de 90° :

| FOV en visée | Grossissement ressenti |
|---|---|
| 60° | ~1,7× |
| 30° | ~3,7× (notre `ScopeFOV` actuel) |
| 15° | ~7,6× |
| 10° | ~11× |

### Technique A — Overlay 2D + FOV (CoD classique, tous les snipers jusqu'à MW2019)

Quand on épaule un sniper dans un CoD classique : le jeu **cache l'arme**, affiche une
**texture 2D plein écran** (le rond noir + réticule) et **réduit le FOV** de la caméra.
C'est tout. Le « scope » n'est jamais une optique 3D à travers laquelle on regarde.

- **Alignement garanti par construction** : le réticule est dessiné au centre de l'écran, et
  le tir part de la caméra vers le centre de l'écran. Il n'y a rien à aligner en 3D.
- **Scopes interchangeables** : chaque lunette = une texture d'overlay + une valeur de FOV.
  C'est de la data, zéro logique nouvelle par scope.
- Coût : quasi nul. Défaut : pas de vision périphérique autour du tube.

### Technique B — Optique 3D alignée par socket (red dots, ACOG, viseurs métalliques)

Pour les optiques basses où l'arme reste visible, la vraie question de l'alignement se pose —
et la réponse est : **personne n'aligne à la main**. Chaque optique embarque un **socket
« point de visée »** (une position + un axe optique définis dans le mesh). À l'épaule, le code
calcule la transform qui amène ce socket **sur l'axe de la caméra**, à distance fixe de l'œil,
et interpole l'arme de la pose de hanche vers cette pose. N'importe quelle optique montée sur
n'importe quel rail est donc alignée automatiquement : l'alignement est **calculé depuis le
socket**, pas animé.

Le seul « shader » là-dedans : le réticule du red dot, projeté à l'infini dans le matériau de
la lentille (effet sans parallaxe — le point reste sur la cible quand l'œil bouge). Le zoom
éventuel reste un changement de FOV global.

### Technique C — Picture-in-picture / dual render (MW2019+, Tarkov, Arma, Squad)

La scène est rendue **une deuxième fois** par une caméra virtuelle au FOV étroit, attachée au
socket de l'optique, dans une render target ; le matériau de la lentille affiche cette
texture. Dedans c'est zoomé, autour le monde reste au FOV normal — le fameux « dual render
scope » de Modern Warfare 2019.

- C'est le **seul** cas où le zoom passe par un matériau — et encore : le shader ne fait
  qu'afficher la 2e passe de rendu, le grossissement vient toujours du FOV de la 2e caméra.
  Le shader ajoute les effets : réticule, vignettage/eye-box, aberration chromatique.
- Coût : **énorme** (la scène est rendue presque deux fois). MW2019 le réserve aux lunettes
  de sniper, souvent en résolution réduite.

### Pourquoi c'est « toujours aligné » dans CoD

Trois raisons cumulées : le tir part de la caméra (réticule au centre = point d'impact),
la pose d'épaule est procédurale depuis le socket de l'optique (technique B), et pour les
snipers l'overlay 2D (technique A) supprime le problème entièrement.

## Décisions

| Décision | Pourquoi |
|---|---|
| **Retenu : technique B** — optique 3D, alignement par socket `SOCKET_Aim`, zoom = FOV plein écran | Direction semi-réaliste type ACOG voulue, **même pour le sniper** : on regarde à travers le tube, réticule au centre. L'alignement est calculé depuis le socket → n'importe quelle lunette montée est alignée automatiquement. Faisable 100 % C++ + un mesh Blender. |
| Écartée : technique A (overlay 2D + FOV) | Écartée le 2026-08-09 : rendu « CoD MW2 » jugé trop arcade pour la direction du mod. |
| Écartée : technique C (SceneCapture2D / PiP) | Rendre une usine Satisfactory **deux fois** est intenable en perf, et `USceneCaptureComponent2D` ne bénéficie pas de tout le post-process. Seule voie si un jour on veut un grossissement > ~6× vraiment réaliste — à ne rouvrir qu'à ce moment-là. |
| **Balle : projectile visible avec temps de vol** (décidé le 2026-08-09) | Cohérent avec la direction semi-réaliste : la balle voyage (~200 m/s), il faut anticiper une cible qui bouge. Le hitscan (`UFGAmmoTypeInstantHit`, ce qu'utilise la cartouche standard vanilla) a été écarté malgré sa fiabilité de dégâts — il supprime le temps de vol. |
| **Son du tir : assets vanilla réutilisés** (décidé le 2026-08-09) | On pointe des `UAkAudioEvent` déjà présents dans les banques du jeu : zéro Wwise à toucher, marche tout de suite en Shipping. Un son de sniper custom passerait par le projet Wwise + régénération des SoundBanks (pipeline de la voix d'ADO) — reporté. |

## Qu'est-ce que je dois modéliser ?

**En v1 : rien du tout.** Importer un FBX demande l'éditeur Unreal ; pour rester dans la
boucle « éditer le .cpp → Ship → relancer », la lunette v1 est **assemblée en C++ à partir de
meshes vanilla du jeu** (un segment de tuyau pour le tube, deux barres fines pour le
réticule), avec des offsets réglables en jeu. Le fusil reste le mesh du Rifle vanilla.

**Plus tard, la vraie lunette custom** (quand le gameplay est validé). Ce qu'il faudra dans
le mesh Blender :

- un **tube cylindrique creux, ouvert aux deux bouts**, intérieur sombre et mat : c'est le
  tube lui-même qui fait le vignettage naturel quand l'œil est dans l'axe ;
- un **plan de réticule à l'intérieur du tube** (slot de matériau séparé : croix émissive sur
  fond transparent). Comme l'œil est verrouillé sur l'axe optique en visée, réticule centré =
  point d'impact — **pas besoin de shader sans-parallaxe** en v1 ;
- oculaire et objectif : de simples anneaux, **pas de verre nécessaire** (au plus un disque
  légèrement teinté côté objectif) ;
- un **pied de montage**, avec l'**origine du mesh au pied** (c'est le point d'attache sur
  l'arme) ;
- un Empty **`SOCKET_Aim`** au centre de l'oculaire, **X+ vers l'avant le long de l'axe
  optique** : c'est LUI qui garantit l'alignement — le code amène ce socket sur l'axe caméra,
  quelle que soit la lunette montée ;
- Blender en **mètres, Unit Scale 1.0** (piège d'échelle déjà rencontré, cf. [Pièges](#pièges--précisions)).

Pour des **lunettes interchangeables** plus tard : chaque optique = un mesh avec son
`SOCKET_Aim` + sa data (FOV de zoom, réticule). Le code d'alignement ne change jamais.

## Prérequis

- [ ] Worktree Manager lancé (`http://localhost:7799`)
- [ ] Jeu fermé au moment du ship (DLL verrouillée sinon)
- [ ] Worktree `defense-v04` monté (vérifier sur le dashboard)

## Étapes

### Étape 1 — Committer le fusil dans weapon-scope

Le travail est non committé ; on le fige d'abord sur sa branche d'origine (l'empreinte du
manager inclut le commit — committer avant de shipper).

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/weapon-scope && git add Source/HostilePlanet && git commit -m "feat: fusil de précision bolt-action avec visée FOV (/hp rifle)"
```

**Résultat attendu** : un commit sur `feat/weapon-scope`, `git status` propre.

### Étape 2 — Merger feat/weapon-scope dans la 0.4

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && git merge feat/weapon-scope
```

**Résultat attendu** : `Source/HostilePlanet/{Public,Private}/Weapons/` apparaît dans
`defense-v04`. Conflits possibles sur `HP_PingCommand.cpp/.h` et `HP_GameWorldModule.cpp` si
la 0.4 les a fait évoluer → garder **les deux** apports (la sous-commande `rifle` ET les
changements 0.4).

### Étape 3 — Vérifier le branchement de /hp rifle

```bash
grep -rn "rifle\|PrecisionRifle" /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04/Source/HostilePlanet/Private/Core/
```

**Résultat attendu** : `HP_PingCommand` appelle `AHP_PrecisionRifle::GiveTo`. Sinon, refaire
le raccord perdu au merge.

### Étape 4 — Shipper et tester la base

Changement de code pur → Ship direct via le script du worktree (pas de build éditeur).

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./alpakit.sh
```

**Résultat attendu** : ship OK ; en jeu, `/hp rifle` donne le fusil, clic droit maintenu →
zoom (FOV 30°), dispersion réduite en visée.

### Étape 5 — Assembler la lunette en C++ depuis des meshes vanilla

Dans `AHP_PrecisionRifle`, créer au constructeur (`CreateDefaultSubobject`) et attacher à
`RifleMeshComponent` :

- `ScopeTubeComponent` (`UStaticMeshComponent`) : un segment de tuyau vanilla scalé aux
  dimensions d'une lunette, matériau sombre ;
- deux `UStaticMeshComponent` fins croisés à l'intérieur du tube (barres vanilla scalées) :
  le réticule, matériau émissif ;
- `AimPointComponent` (`USceneComponent`) au centre de l'oculaire, **X+ le long de l'axe
  optique** — c'est l'équivalent C++ du `SOCKET_Aim`, tout l'alignement repose dessus.

Assets retenus (exploration du 2026-08-09, tous **vérifiés présents dans le pak du jeu
installé**) :

| Pièce | Asset | Note |
|---|---|---|
| Tube | `/Game/FactoryGame/Resource/Parts/SteelPipe/SM_SteelPipe_01.SM_SteelPipe_01` | creux, ouvert aux 2 bouts, échelle main, 1 slot matériau déjà bon |
| Barres réticule | `/Engine/BasicShapes/Cylinder.Cylinder` | Ø100×100 uu, pivot centre ; référencé par le `DefaultGame.ini` vanilla → sûr en Shipping |
| Émissif réticule | MID sur `/Game/FactoryGame/Buildable/Factory/CeilingLight/Material/MI_CeilingLight_01.MI_CeilingLight_01` | paramètres `Emissive Color` + `Emissive Strenght` (la faute de frappe est le vrai nom) |

Les assets sont chargés au `BeginPlay` (`FSoftObjectPath` posé au constructeur,
`LoadSynchronous` au BeginPlay), jamais via `ConstructorHelpers` hors constructeur. Les
dimensions réelles des meshes étant illisibles depuis le disque, le BeginPlay mesure
`GetBoundingBox()` et calcule les échelles depuis les vraies valeurs. Position/échelle du
montage réglables par `UPROPERTY` **et par une sous-commande de réglage live**
(`/hp rifle scope ...`, philosophie « les cheats d'abord ») pour caler les offsets en jeu
sans recompiler, puis les figer dans le code.

**Résultat attendu** : en jeu, une lunette (tube sombre) posée sur le fusil, visible en tir
de hanche, avec une croix lumineuse à l'intérieur du tube.

### Étape 6 — Alignement ADS par point de visée (le cœur du système)

Pendant la visée, à chaque frame **après l'animation** (tick en `TG_PostUpdateWork`, pour
que l'anim des bras ne réécrase pas la pose) :

1. lire la transform monde de la caméra du joueur ;
2. poser la transform monde du mesh de l'arme à :
   `Caméra × Offset_œil × (transform de AimPoint relative à la racine de l'arme)⁻¹` — où
   `Offset_œil` place l'oculaire ~15-20 cm devant la caméra, dans son axe. L'œil est alors
   mathématiquement sur l'axe optique, réticule au centre de l'écran ;
3. interpoler le FOV vers `ScopeFOV` (~0,15 s pour un épaulé propre).

À l'entrée en visée, sauvegarder la transform relative d'origine du mesh ; dans
`ExitScope()`, la restaurer et rendre le FOV avec `PlayerCameraManager->UnlockFOV()`
(voir [Pièges](#pièges--précisions)).

Le tir partant de la caméra, l'impact est **au centre du réticule par construction** — c'est
exactement le mécanisme d'alignement des jeux modernes, et il marchera tel quel pour toute
future lunette munie d'un point de visée (`AimPoint` en C++ ou `SOCKET_Aim` dans un mesh).

**Résultat attendu** : clic droit → l'œil vient dans l'axe du tube, réticule au centre de
l'écran, monde zoomé ; un tir touche le point sous la croix.

### Étape 7 — Adapter la sensibilité souris au zoom

À fort zoom, une sensibilité non corrigée rend la visée injouable (la souris balaye trop
vite). L'API existe côté jeu et elle est publique :
`AFGPlayerControllerBase::SetMouseSensitivity(float)` / `GetMouseSensitivityX/Y()`
(`FGPlayerControllerBase.h:84-114`). À l'entrée en visée : sauvegarder la valeur courante,
appliquer `sauvée × ScopeFOV / FOV_avant_visée` ; restaurer à la sortie **et** dans
`UnEquip`/`EndPlay`. Limite connue : le setter est mono-axe (écrase une éventuelle
sensibilité X ≠ Y) — acceptable en v1.

### Étape 8 — Rendre le tir perceptible (son, éclair, balle visible, dégâts)

Constat du premier test en jeu (2026-08-09) : **le tir part correctement** — `/hp rifle status`
montre `chargeur 1→0` puis `reserve 20→19` au rechargement — mais il ne produit **rien** : ni
son, ni éclair, ni traçante, et les créatures ne prennent aucun dégât. Ce n'est pas une
régression de la visée : c'est un trou de configuration présent depuis le premier commit du
fusil. `UFGAmmoType` porte trois champs que la munition ne remplissait pas :

| Champ (`FGAmmoType.h`) | Valeur v1 | Conséquence |
|---|---|---|
| `mFiringSounds` / `mFiringSounds1P` (`:338-341`) | vides | aucun son — c'est `AFGWeapon::PlayFireEffect()` qui les lit **sur la munition** |
| `mMuzzleFlashVFX` (`:332`) | `nullptr` | aucun éclair au canon |
| `mProjectileClass` | `AFGProjectile::StaticClass()` | la classe C++ **nue** : `USphereComponent` + mouvement, **aucun mesh** → balle invisible, aucun effet d'impact |

Les vraies balles du jeu sont des Blueprints (`BP_RebarProjectile`,
`BP_CartridgeSmartProjectile`) qui apportent mesh, son d'impact et dégâts. Côté dégâts,
`AFGProjectile` a son **propre** `mDamageTypesOnImpact` (privé, setter public
`SetImpactDamageTypes`, `FGProjectile.h:83`) : remplir celui de la *munition* ne suffit pas
forcément — à vérifier, les corps des fonctions FactoryGame étant stubés.

À faire : remplir les sons et l'éclair depuis des assets vanilla, pointer `mProjectileClass`
sur un Blueprint de projectile visible, et s'assurer que les 150 dégâts arrivent bien sur le
projectile spawné.

### Étape 9 — (plus tard) Vraie lunette Blender, optiques interchangeables, fusil custom

Modéliser la lunette custom selon la section
[Qu'est-ce que je dois modéliser ?](#quest-ce-que-je-dois-modéliser-) (tube + plan de
réticule + `SOCKET_Aim`, export FBX via [blender_export_fbx.py](blender_export_fbx.py),
import éditeur). Chaque nouvelle optique = un mesh avec son `SOCKET_Aim` + sa data (FOV,
réticule) — le code d'alignement de l'étape 6 ne change pas. Fusil custom complet :
s'appuyer sur [reference_equipement_en_main.md](reference_equipement_en_main.md).

## Vérification finale

- [x] `/hp rifle` fonctionne dans la 0.4 (fusil + munitions dans l'inventaire)
- [x] Le tir part et consomme la munition (`/hp rifle status` : `chargeur 1→0`, `reserve 20→19`)
- [x] L'axe optique de la lunette pointe vers l'œil en visée
- [x] Le tir a un son et une balle visible
- [ ] **Un seul** tube (pas trois) et fusil orienté correctement
- [ ] Un tir tue un hog (`UFGPointDamageType` — à confirmer en jeu)
- [ ] L'épaulé est progressif (pose + zoom ensemble), le retour plus rapide sans être sec
- [ ] Éclair de canon (`mMuzzleFlashVFX` toujours nul — aucun asset vanilla identifié)
- [ ] Lunette visible sur le fusil en tir de hanche
- [ ] Clic droit maintenu : l'œil s'aligne dans le tube, réticule au centre, monde zoomé ;
      relâché : l'arme revient en position de hanche, FOV normal
- [ ] Un tir en visée touche le point sous le réticule à longue distance
- [ ] Pas de FOV bloqué zoomé (ni d'arme collée à la caméra) après avoir rangé l'arme ou être
      mort en visée
- [ ] Badge « dans le jeu » à jour sur le dashboard après le ship

## Pièges & précisions

- Si le FOV reste bloqué zoomé après la mort ou le changement d'arme → `ExitScope()` n'est pas
  appelé sur ce chemin → il doit être appelé dans `UnEquip()` **et** en fin de vie de l'acteur.
- **Plafonner le zoom à ~6× (FOV ≈ 19°)** : avec l'arme visible à l'écran, un FOV très bas
  grossit aussi le mesh 1P (il n'y a pas de FOV séparé pour l'arme comme dans les gros FPS) —
  au-delà de ~6× ça se déforme. ACOG ≈ 4× → FOV ~28° ; sniper v1 ≈ 6× → FOV ~19°. Vouloir
  plus, c'est rouvrir la décision PiP.
- **Near clip** : UE coupe la géométrie à ~10 cm de la caméra. Garder l'oculaire à ≥ 15 cm de
  l'œil (l'`Offset_œil` de l'étape 6), sinon le tube est tranché à l'écran.
- Si l'arme « saute » ou revient toute seule pendant la visée → l'animation des bras
  Satisfactory reprend la main sur la transform.
  > ❓ **À confirmer** en jeu à l'étape 6. Hypothèse retenue : écrire la transform monde en
  > `TG_PostUpdateWork` (après l'anim) suffit ; sinon, détacher l'arme du socket des bras
  > pendant la visée et re-attacher à la sortie.
- **Pas de sway d'arme en v1** : le recul s'applique à la rotation de contrôle (caméra), pas au
  mesh — sinon le point d'impact quitte le réticule et l'alignement « toujours juste » est perdu.
- `PlayerCameraManager->SetFOV()` **verrouille** le FOV. Restaurer avec un `SetFOV(90)` codé en
  dur écrase le FOV que le joueur a choisi dans ses options → à la sortie de visée,
  `UnlockFOV()` rend la main au réglage du joueur. Encore mieux : le jeu fournit
  `UFGCameraModifierLimitFOV` (`SetTargetFOV`/`ResetTargetFOV`, fade natif, respecte le FOV
  joueur — c'est ce qu'utilise le pod de départ). (Le code d'origine restaurait
  `mDefaultFOV = 90` en dur → corrigé à l'étape 6.)
- **L'origine du tir n'est PAS garantie caméra** : les corps des fonctions FactoryGame sont
  stubés, impossible de savoir si le projectile part de la caméra ou du canon. La voie
  robuste : surcharger `FireAmmunition_Implementation` dans `UHP_PrecisionRifleAmmo` et poser
  `SetFiringTransform()` depuis la vue du pawn (~60 cm devant, pour éviter l'auto-collision).
  Réticule = impact devient alors vrai par construction, en visée comme à la hanche.
- `HandleDefaultEquipmentActionEvent` **tourne aussi côté serveur** → tout ce qui touche
  caméra/FOV/sensibilité doit être gardé derrière `IsLocalInstigator()`.
- Le tick des équipements est `TG_PrePhysics` et **désactivé par défaut** (CDO
  `AFGEquipment`). Ne pas changer le tick de l'acteur (risque sur la logique `AFGWeapon`) :
  l'alignement vit dans un **composant dédié** tické en `TG_PostUpdateWork`.
- **Backface culling du tube** : les parois d'un mesh vanilla sont simple-face vers
  l'extérieur → si l'œil ENTRE dans le tube, les parois disparaissent. L'œil doit rester
  derrière l'ouverture arrière (distance œil-oculaire ≥ 15-20 cm) ; on regarde à travers,
  jamais dedans. (Ça se cumule avec le near clip ci-dessus.)
- Le paramètre d'émissif des matériaux d'usine s'appelle littéralement **`Emissive
  Strenght`** (faute de frappe dans le jeu) — `SetScalarParameterValue` avec le nom corrigé
  échoue en silence.
- **On ne peut PAS juger la géométrie d'un mesh vanilla depuis son nom.** `SM_SteelPipe_01`
  a été choisi comme corps de lunette sur la foi de son nom : c'est le mesh de **l'objet
  d'inventaire** « Tuyau en acier », modélisé comme un **fagot de trois tuyaux** → trois
  ouvertures en jeu au lieu d'un tube. Règle : préférer un **spline mesh de buildable**
  (`SM_Pipe`, qui ne peut pas être un fagot puisqu'il se répète le long d'une conduite) à un
  mesh d'objet d'inventaire, et valider en jeu avant de conclure.
- Si les **tubes pointent droit vers l'œil mais le fusil est de travers**, c'est l'axe du mesh
  d'arme : l'alignement oriente le **X+ du point de visée**, et le montage est posé à rotation
  nulle sur le mesh — ça suppose que le canon de `SK_Rifle_01` pointe vers +X dans son propre
  repère, ce qui est faux. Se corrige avec `/hp rifle scope rot` (puis figer la valeur).
- Un log absent du `FactoryGame.log` ne prouve rien tant que la session tourne : le fichier
  n'est écrit que par paquets (la première lecture ne couvrait que les 2 premières minutes).
  Les logs du mod en verbosité `Log` s'affichent bien en Shipping (`LogHPFauna` le prouve).
- **`UFGDamageType` n'infligera JAMAIS de dégâts** : c'est la classe de base, son
  `ProcessDamage()` est virtuel et ce sont `UFGPointDamageType` / `UFGRadialDamageType` qui
  l'implémentent. Une instance de la base est un trou noir silencieux — le projectile touche,
  appelle `ProcessDamage`, rien ne se passe. Tout le vanilla passe par
  `BP_PointDamageType_Physical`, qui dérive du *point*. Toujours instancier une sous-classe.
- **`UFGCameraModifierLimitFOV::SetTargetFOV()` engage le zoom INSTANTANÉMENT** (« Will
  automatically engage the FOV lock ») ; seul `ResetTargetFOV()` a un fondu, de durée
  `mFadeOutDuration`. Pour un épaulé progressif il faut donc lui fournir soi-même un FOV
  **déjà interpolé à chaque frame** — c'est ce que fait `ApplyScopeBlend()`.
- **Pour interpoler la pose, on ne peut pas relire la pose de hanche sur le composant** : dès
  la première frame de visée on y a écrit une transform, donc le composant ne contient plus la
  pose de l'animation. Il faut la **reconstruire** depuis la pose relative sauvegardée,
  replacée dans le repère du socket de la main (`Parent->GetSocketTransform(..., RTS_World)`).
- **L'axe d'un tube n'est pas son plus grand côté.** Mesures réelles : `SM_Pipe` = 100 × 150 ×
  150, son axe est X, soit le PLUS PETIT (150 est le diamètre) ; `SM_SteelPipe_01` = 74 × 70 ×
  99, axe Z. La bonne heuristique est l'**intrus** : une section circulaire donne deux
  dimensions égales, la troisième est la longueur. Trois côtés égaux (cylindre parfait,
  `SM_VFX_Cylinder_01` en 200³) → prendre Z, les cylindres sont modélisés debout.
- La sortie de visée étant devenue **progressive**, le FOV ne doit être rendu qu'à la fin de la
  descente — mais sur un arrachage (déséquipement, mort) personne ne finit la descente : il
  faut alors le rendre sur-le-champ, sinon le joueur reste zoomé définitivement.
- `USceneCaptureComponent2D` pour un « vrai » scope : tentant, mais c'est un second rendu
  complet de la scène à chaque frame — interdit ici, les scènes Satisfactory sont énormes.
- Mesh Blender : modéliser en **mètres** (Unit Scale 1.0), jamais 0.01 — sinon mesh ~100× trop
  petit, et on corrige à la source, pas avec un scale ×10.
- Ship : jeu fermé (DLL verrouillée), et committer **avant** de shipper pour que le badge
  « dans le jeu » du manager dise vrai.

## Rollback

- Portage : `git revert -m 1 <commit_du_merge>` dans `defense-v04` ; la branche
  `feat/weapon-scope` conserve le commit d'origine intact.
- Lunette/alignement/sensibilité : chaque étape est un commit séparé, revert ciblé possible.

## Références

- Code existant : `hp-worktrees/weapon-scope/Source/HostilePlanet/{Public,Private}/Weapons/`
- [reference_equipement_en_main.md](reference_equipement_en_main.md) — câblage d'un équipement en main
- [sml-dev-docs/INDEX.md](sml-dev-docs/INDEX.md) — doc SML locale (équipements, C++)
- [DEV.md](../DEV.md) — boucle de dev, `alpakit.sh`

## Journal

- 2026-08-09 — création : état de l'art (overlay / socket / dual-render), décision technique A, plan de portage vers la 0.4
- 2026-08-09 — changement de direction : overlay « CoD MW2 » écarté, passage au semi-réaliste type ACOG (technique B : optique 3D + `SOCKET_Aim` + zoom FOV, sniper compris) ; étapes 5-9 et section modélisation réécrites, pièges near-clip / plafond 6× / anim ajoutés
- 2026-08-09 — étapes 1-3 exécutées (commit `6d1af95` sur `feat/weapon-scope`, merge `2360c2d` dans `feat/v0.4-defense`, conflits `HP_PingCommand` résolus en gardant faune + rifle) ; v1 de la lunette re-décidée **sans Blender** (assemblage C++ de meshes vanilla — l'import FBX exigerait l'éditeur), étapes renumérotées 5-8
- 2026-08-09 — exploration headers + assets : assets retenus consignés (étape 5), ❓ sensibilité levé (`SetMouseSensitivity` public, étape 7), pièges ajoutés (origine du tir à forcer via `SetFiringTransform`, `IsLocalInstigator`, tick `TG_PostUpdateWork` dans un composant dédié, backface culling du tube, `Emissive Strenght`, `UFGCameraModifierLimitFOV`)
- 2026-08-09 — étapes 5-7 implémentées en C++ : lunette assemblée depuis `SM_SteelPipe_01` (tube ~32 cm, Ø 5 cm, échelle calculée depuis la boîte englobante mesurée et loggée au BeginPlay) + deux cylindres moteur en croix aux 2/3 avant (MID émissif rouge-orangé sur `MI_CeilingLight_01`) ; alignement œil-lunette par `UHP_ScopeAlignComponent` (tick `TG_PostUpdateWork` après l'anim, `Mesh_monde = AimRel⁻¹ · Œil · Caméra`, pose relative restaurée à la sortie) ; FOV via `UFGCameraModifierLimitFOV` (`SetTargetFOV`/`ResetTargetFOV`, fondu natif — le `SetFOV(90)` en dur a disparu, repli `SetFOV`/`UnlockFOV` seulement si le modificateur échoue) ; sensibilité souris × `ScopeFOV/FOV_avant`, restaurée à la sortie/UnEquip/EndPlay ; origine du tir recalée sur la vue du tireur dans `UHP_PrecisionRifleAmmo::FireAmmunition` (réticule = impact, en visée comme à la hanche) ; réglage live `/hp rifle scope [offset X Y Z | rot P Y R | fov N | eye N]` — **reste à faire en jeu** : caler le montage visuellement puis figer les valeurs dans les défauts C++ de `AHP_PrecisionRifle`
- 2026-08-09 — étape 4 + ship : alpakit réussi (04:05 → 04:39, DLL Shipping + pak copiés dans le jeu Heroic). ⚠️ L'artefact en jeu correspond au commit `b48e0c7` (la visée) : trois commits **faune** (`147e5f6`, `52a7d7b`, `5d63d27`) ont été committés PENDANT le build par la session parallèle et ne sont **pas** dans la DLL — re-shipper avant de tester la faune. La [Vérification finale](#vérification-finale) reste à dérouler en jeu (`/hp rifle`)
- 2026-08-09 — étape 8 implémentée et shippée : sons de tir vanilla (`Play_E_Rifle_GunShot[_3P]`, lus dans `Desc_CartridgeStandard`, résolus au runtime depuis le pak du jeu), balle visible (`BP_RebarProjectile`, résolu au premier tir car `TSubclassOf` exige une classe chargée), tube passé à `SM_Pipe` + sélecteur live `/hp rifle scope tube N` (la géométrie n'étant pas lisible depuis le disque). Son et balle OK en jeu ; **dégâts toujours nuls** à ce stade
- 2026-08-09 — **dégâts résolus + épaulé progressif** (shippé 14:35). Dégâts : la cause était la CLASSE du type de dégâts — `UFGDamageType` est la base à `ProcessDamage()` virtuel, il fallait `UFGPointDamageType`. Visée : `SetTargetFOV()` engageant le zoom instantanément, un **alpha unique 0→1 porté par `UHP_ScopeAlignComponent`** pilote désormais la pose (interpolation hanche→visée) ET le FOV, avec des durées distinctes (épaulé 0,30 s / retour 0,14 s, smoothstep) réglables par `/hp rifle scope in|out N`. Corrigé au passage : l'heuristique d'axe du tube, démentie par les dimensions mesurées en jeu
- 2026-08-09 — **premier test en jeu**. Acquis : l'alignement fonctionne (l'axe optique pointe bien vers l'œil). Trois défauts constatés → trois causes identifiées : (1) trois tubes au lieu d'un = `SM_SteelPipe_01` est un fagot de 3 tuyaux (mesh d'objet d'inventaire) ; (2) fusil de travers alors que les tubes sont droits = le canon de `SK_Rifle_01` ne pointe pas vers +X, à corriger par la rotation du montage ; (3) tir sans son/éclair/traçante/dégâts = trou de configuration de la munition, **pas** une régression de la visée (le tir part bien : `chargeur 1→0`, `reserve 20→19`) → nouvelle étape 8, ancienne étape 8 devenue 9. Décisions prises : projectile visible avec temps de vol (hitscan écarté), son vanilla réutilisé (Wwise reporté)
