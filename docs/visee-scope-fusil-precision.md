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

## Qu'est-ce que je dois modéliser ?

**La lunette** — un placeholder fonctionnel suffit en v1, le fusil peut rester le mesh du
Rifle vanilla. Ce qu'il faut dans le mesh (Blender) :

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

### Étape 5 — Modéliser la lunette placeholder (Blender)

Suivre la section [Qu'est-ce que je dois modéliser ?](#quest-ce-que-je-dois-modéliser-) :
tube creux + plan de réticule + pied (origine au pied) + Empty `SOCKET_Aim` (X+ le long de
l'axe optique), en mètres, Unit Scale 1.0. Export FBX via les scripts de `docs/`
([blender_export_fbx.py](blender_export_fbx.py)), import dans le projet sous
`/HostilePlanet/Weapons/`.

**Résultat attendu** : en éditeur, le static mesh a bien le socket `Aim` (onglet Sockets), et
en plaçant la caméra du viewport derrière l'oculaire on voit la croix du réticule à travers
le tube.

### Étape 6 — Attacher la lunette au fusil

Dans `AHP_PrecisionRifle` : créer en C++ un `UStaticMeshComponent` (`ScopeMeshComponent`),
attaché à `RifleMeshComponent`, positionné sur le dessus du Rifle vanilla via un offset réglé
par `UPROPERTY(EditDefaultsOnly)` (pas de socket rail exploitable garanti sur le mesh
vanilla). Charger le mesh de l'étape 5 au `BeginPlay` (jamais de `ConstructorHelpers` hors
constructeur).

**Résultat attendu** : en jeu, la lunette est posée sur le fusil, visible en tir de hanche.

### Étape 7 — Alignement ADS par socket (le cœur du système)

Dans `EnterScope()` :
1. calculer la transform du socket `Aim` **relative à la racine de l'arme** ;
2. attacher le mesh 1P de l'arme à la caméra du joueur, avec pour transform relative :
   `Offset_œil × (transform du socket Aim)⁻¹` — où `Offset_œil` place l'oculaire ~15-20 cm
   devant la caméra, dans son axe. L'œil est alors mathématiquement sur l'axe optique ;
3. interpoler le FOV vers `ScopeFOV` (~0,15 s pour un épaulé propre).

Dans `ExitScope()` : rattacher l'arme à son socket d'origine (bras/mains), et
`PlayerCameraManager->UnlockFOV()` (voir [Pièges](#pièges--précisions)).

Le tir partant de la caméra, l'impact est **au centre du réticule par construction** — c'est
exactement le mécanisme d'alignement des jeux modernes, et il marchera tel quel pour toute
future lunette munie d'un `SOCKET_Aim`.

**Résultat attendu** : clic droit → l'œil vient dans l'axe du tube, réticule au centre de
l'écran, monde zoomé ; un tir touche le point sous la croix.

### Étape 8 — Adapter la sensibilité souris au zoom

À fort zoom, une sensibilité non corrigée rend la visée injouable (la souris balaye trop vite).

> ❓ **À confirmer** : Satisfactory réduit-il déjà la sensibilité quand le FOV baisse ?
> À tester en jeu à l'étape 4 en balayant une cible en visée. Hypothèse retenue : non.

Si non : pendant la visée, multiplier l'input de rotation par `ScopeFOV / FOV_par_défaut`
(≈ 0,33 pour 30°/90°) et restaurer à la sortie.

### Étape 9 — (plus tard) Lunettes interchangeables et fusil custom

Chaque nouvelle optique = un mesh avec son `SOCKET_Aim` + sa data (FOV, réticule) — le code
d'alignement de l'étape 7 ne change pas. Fusil custom complet : s'appuyer sur
[reference_equipement_en_main.md](reference_equipement_en_main.md) pour le câblage du mesh
d'équipement.

## Vérification finale

- [ ] `/hp rifle` fonctionne dans la 0.4 (fusil + munitions dans l'inventaire)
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
  l'œil (l'`Offset_œil` de l'étape 7), sinon le tube est tranché à l'écran.
- Si l'arme « saute » ou revient toute seule pendant la visée → l'animation des bras
  Satisfactory reprend la main sur la transform.
  > ❓ **À confirmer** en jeu à l'étape 7. Hypothèse retenue : l'attach à la caméra suffit ;
  > sinon, détacher l'arme du socket des bras pendant la visée et re-attacher à la sortie.
- **Pas de sway d'arme en v1** : le recul s'applique à la rotation de contrôle (caméra), pas au
  mesh — sinon le point d'impact quitte le réticule et l'alignement « toujours juste » est perdu.
- `PlayerCameraManager->SetFOV()` **verrouille** le FOV. Restaurer avec un `SetFOV(90)` codé en
  dur écrase le FOV que le joueur a choisi dans ses options → à la sortie de visée, préférer
  `UnlockFOV()` qui rend la main au réglage du joueur. (Le code actuel restaure `mDefaultFOV
  = 90` en dur → à corriger au portage.)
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
