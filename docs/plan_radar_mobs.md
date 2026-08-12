# Radar à mobs — greffé sur le scanner d'objets vanilla

> **Objectif** : afficher un radar 100 m des créatures autour du joueur sur l'écran du scanner
> d'objets du jeu, avec trois cibles débloquées séparément dans la MAM (vagues, faune hostile, nids).
> **Statut** : étapes 1 à 6 livrées — restent les trois recherches MAM (étape 7)
> **Dernière mise à jour** : 2026-08-10

## Contexte

Quand une vague se termine mal, il reste parfois **une seule créature** quelque part, et la partie
ne repart pas tant qu'elle n'est pas trouvée. Le HUD des vagues dit qu'il en reste une ; il ne dit
pas **où**. Ce document couvre l'appareil qui répond à cette question.

On ne crée **pas** un nouvel équipement : on se greffe sur le **scanner d'objets du jeu**
(`AFGObjectScanner`), qui a déjà tout — un mesh tenu en main, un écran, un menu de sélection de
cible, des bips de proximité. On lui ajoute trois cibles scannables et on **repeint son écran** en
mode radar quand l'une des trois est sélectionnée.

**Hors périmètre** : le mesh (on garde celui du jeu), la carte du monde, les marqueurs de boussole,
et toute modification d'asset vanilla (interdite — voir [CLAUDE.md](../../CLAUDE.md)).

## Décisions

| Choix | Retenu | Alternative écartée |
|---|---|---|
| Appareil | Le scanner vanilla, repeint par hook SML | Un équipement à nous héritant de `AFGObjectScanner` : plus robuste (aucun interne privé), mais ajoute un deuxième scanner dans l'inventaire |
| Surface | Un quad statique posé DEVANT l'écran | Repeindre la render target du jeu : elle ne fait que 256×64, c'est le bandeau de titre |
| Matériau | Un matériau DU JEU (`MI_BlueprintDesigner_Display_01`) | Un matériau à nous : un master Material de mod fait crasher le jeu, voir [recettes/materiaux-et-material-instances.md](recettes/materiaux-et-material-instances.md) |
| Mode | Une cible de scan dans la roue de l'appareil | Une touche dédiée : le joueur sait déjà changer de cible |
| Peinture | Hook natif C++ + `AccessTransformer` | Blueprint Hook Asset (SML 3.11) sur `PaintScannerScreen` : c'est la voie officielle pour une fonction Blueprint, mais elle se déclare dans un graphe d'éditeur, pas en C++ |
| Affichage | Radar plein écran (disque 100 m) | `mScannableType = Fauna` : l'écran vanilla afficherait flèche + distance, gratuitement, mais ce n'est pas un radar |
| MAM | 3 recherches indépendantes | Progression imposée faune → vagues → nids |

## Prérequis

- [ ] Le worktree `defense-v04` est monté (`Mods/HostilePlanet` pointe dessus).
- [ ] Le scanner d'objets est débloqué dans la partie de test (il s'obtient tôt dans la MAM ; sinon
      `/unlock` du jeu ou une partie avec Advanced Game Settings).
- [ ] Lecture rapide de [`docs/sml-dev-docs/pages/Cpp/hooking.md`](sml-dev-docs/pages/Cpp/hooking.md)
      et [`AccessTransformers.md`](sml-dev-docs/pages/ModLoader/AccessTransformers.md).

## Ce que le jeu nous donne (vérifié dans les headers)

Ces quatre points sont la fondation du plan ; ils sont établis, pas supposés.

1. **Une cible de scan = un `UFGItemDescriptor`.** Les champs `mClassToScanFor`,
   `mCustomScannableDetails`, `mScannableType` et `mRequiredSchematicToScan`
   ([FGItemDescriptor.h:485](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Resources/FGItemDescriptor.h))
   décrivent entièrement quoi chercher, comment, et sous quelle recherche.
2. **La logique de recherche est virtuelle.** `UFGScannableDetails::FindClosestRelevantActor()` se
   redéfinit en C++ ; le jeu fournit déjà `UFGScannableDetailsHostileCreature`, donc les créatures
   sont une cible supportée (et non cachée : le commentaire du code dit explicitement que les
   ennemis ne peuvent pas être pré-cachés parce qu'ils bougent).
3. **Le déblocage est public.** `AFGUnlockSubsystem::UnlockScannableObject(FScannableObjectData)`
   s'appelle depuis n'importe où — donc depuis une commande de chat, avant même d'avoir une MAM.
4. **L'écran est peint en Blueprint.** `PaintScannerScreen(UCanvas*, width, height)` est un
   `BlueprintImplementableEvent` ([FGObjectScanner.h:132](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Equipment/FGObjectScanner.h)) :
   le dessin vanilla vit dans un Blueprint du jeu. C'est pour ça qu'on repeint **par-dessus** au
   lieu de le remplacer.

## Étapes

### Étape 1 — Ouvrir l'accès aux internes du scanner

La render target de l'écran (`mScreenCanvasRenderTarget2D`) et la cible sélectionnée
(`mCurrentScannableDescriptor`) sont `private`. Même mécanisme que pour l'outil de réparation et la
munition du fusil : un `Friend`, pas une modification de header du jeu.

Ajouter à [`Config/AccessTransformers.ini`](../Config/AccessTransformers.ini) :

```ini
; L'ecran du scanner d'objets : la render target (mScreenCanvasRenderTarget2D) et la cible
; selectionnee (mCurrentScannableDescriptor) sont privees. On ne remplace pas le dessin vanilla,
; on repeint par-dessus — il faut donc pouvoir lire les deux.
Friend=(Class="AFGObjectScanner", FriendClass="FHP_ScannerRadar")
```

Une classe amie qui n'est **pas** un `UObject` fonctionne — le transformer génère un
`friend class X;` ordinaire dans le header du jeu.

> 💡 Le peintre doit être déclaré `class` et non `struct`, malgré son préfixe `F`. Le transformer
> écrit littéralement `friend class FHP_ScannerRadar;` : déclarer un `struct` de ce nom déclenche
> `-Wmismatched-tags`, traité en erreur par le build (constaté le 2026-08-10).

**Résultat attendu** : `./build.sh` passe. Un transformer mal écrit produit à la compilation
`Unused Friend for class ...` — c'est le signal qu'un nom est faux.

### Étape 2 — Poser la sonde et mesurer l'écran (étape qui valide ou tue le plan)

Avant de dessiner quoi que ce soit, il faut savoir **si** et **quand** le jeu peint sa render
target, sinon notre radar sera écrasé une frame sur deux sans qu'on comprenne pourquoi.

Créer [`Source/HostilePlanet/Public/Scanner/HP_ScannerRadar.h`](../Source/HostilePlanet/Public/Scanner/HP_ScannerRadar.h)
et son `.cpp`, pilotés par la commande `/radar [probe|mire|off]` — inertes tant qu'on n'a rien
demandé, c'est-à-dire que le scanner du jeu reste intact par défaut.

Trois modes, dont deux instruments :

| Mode | Ce qu'il fait |
|---|---|
| `off` | rien, l'écran appartient au jeu |
| `probe` | décrit à 1 Hz : render target présente ? taille ? cible sélectionnée ? combien de ticks par seconde ? |
| `mire` | peint un cadre + un balayage animé, **et relit un pixel témoin magenta au tour suivant** pour savoir si quelqu'un a repeint entre-temps |

La mire est la mesure qui tranche : un témoin encore en place après une frame entière veut dire
qu'on peut peindre cet écran. Sinon, le Blueprint du jeu repasse derrière nous et il faudra un
autre point d'accroche. La relecture de pixel force une synchronisation GPU, d'où le 1 Hz.

Le hook, dans `Private/Scanner/HP_ScannerHooks.cpp`, appelé depuis
[`Private/Core/HostilePlanet.cpp`](../Source/HostilePlanet/Private/Core/HostilePlanet.cpp) à côté
des autres `HP_Register*Hooks()` :

```cpp
// Tick est VIRTUEL : SUBSCRIBE_UOBJECT_METHOD_AFTER, jamais SUBSCRIBE_METHOD (même raison que
// GetProductionCycleTime dans HP_IntegrityHooks.cpp).
if (!WITH_EDITOR)
{
    SUBSCRIBE_UOBJECT_METHOD_AFTER(AFGObjectScanner, Tick,
        [](AFGObjectScanner* Self, float DeltaTime)
        {
            FHP_ScannerRadar::OnScannerTick(Self, DeltaTime);
        });
}
```

**Verdict obtenu le 2026-08-10** : on peut peindre, **mais pas depuis `Tick`**. Le Blueprint du jeu
repeint son écran après le tick du scanner — la mire ne survivait que dans la marge, là où le
panneau arrondi du jeu ne couvre pas (écran mi-mire, mi-FICSIT).

Le dessin est donc accroché à `AFGObjectScanner::PaintScannerScreen` en hook *after* :

```cpp
// PaintScannerScreen est `protected` : cette ligne n'est légale que dans une méthode de la classe
// amie (FHP_ScannerRadar::RegisterHooks), pas dans un fichier de hooks ordinaire.
SUBSCRIBE_METHOD_AFTER(AFGObjectScanner::PaintScannerScreen,
    [](AFGObjectScanner* Self, UCanvas* Canvas, int32 Width, int32 Height)
    {
        FHP_ScannerRadar::OnPaintScreen(Self, Canvas, Width, Height);
    });
```

Un `BlueprintImplementableEvent` **est hookable** : le corps vit dans un Blueprint, mais l'amorce
C++ qui appelle `ProcessEvent` est une fonction ordinaire. En *after*, on récupère le canvas du jeu
une fois qu'il a fini de peindre, et un fond opaque plein écran efface tout son contenu — panneau
orange, bannière FICSIT et icône ronde du centre comprises.

`Tick` reste hooké, mais pour la seule sonde. Son chiffre utile est désormais **peintures par
seconde** : à 0, le jeu n'appelle pas `PaintScannerScreen` et il faudrait un autre accrochage
(créer notre propre render target sur le slot d'écran de `mScannerSkeletalMesh`, qui est public).

### Étape 3 — Dessiner le cadran

Fait : `PaintDial()` peint le fond opaque, trois anneaux (33 / 66 / 100 m), la croix des axes, le
point du porteur au centre et une ligne de balayage.

> 💡 **Ne jamais ouvrir `BeginDrawCanvasToRenderTarget` ici.** Le canvas reçu est déjà ouvert par le
> jeu, qui est en train de peindre sa render target ; en ouvrir un second écraserait le contexte de
> rendu en cours. On dessine directement sur le canvas fourni.

Reste à faire à l'étape 4 : les blips. Repère : `Blip = (MobLocation - PlayerLocation)` projeté en 2D, **tourné de `-PlayerYaw`** pour que
le haut de l'écran soit toujours devant le joueur, puis mis à l'échelle `rayon_écran / 10000 cm`.
Les mobs au-delà de 100 m sont **collés au bord** du disque plutôt qu'écartés : un contact hors
portée doit rester visible, c'est tout l'intérêt pour le traînard.

**Résultat attendu** : le cadran occupe **tout** l'écran de l'objet, sans trace de l'affichage du
jeu, et sans clignoter.

### Étape 4 — Brancher les vraies sources

Les blips ne viennent **pas** d'un balayage d'acteurs : le mod sait déjà tout.

| Couche | Source | Remarque |
|---|---|---|
| Vagues | `AHP_FaunaDirector` — groupes de rôle `Assault` | Inclut les mobs **numériques** (hors champ), donc le traînard invisible apparaît quand même |
| Faune hostile | Créatures instanciées + groupes résidents | La couche la plus bruyante ; c'est pour ça qu'elle est une recherche à part |
| Nids | `AHP_BuildableNest` / `UHP_NestComponent::GetAll()` | Fixes : ils donnent la direction d'où ça part |

Un mob numérique n'a pas de position propre (elle est « groupe + `FormationOffset` ») : pour le
radar, afficher **un blip par mob** avec son offset donne la bonne lecture d'un troupeau.

**Résultat attendu** : `/spawn hog` près du joueur → un blip apparaît au bon azimut, bouge quand le
joueur tourne sur lui-même.

### Étape 5 — Déclarer les trois cibles scannables

Trois `UFGItemDescriptor` en C++ dans `Source/HostilePlanet/Public/Scanner/`, chacun avec sa
logique de recherche :

| Descripteur | `mClassToScanFor` | `mCustomScannableDetails` |
|---|---|---|
| `UHP_WaveScanDescriptor` | `AFGCreature` | `UHP_ScannableDetailsWave` — filtre sur `UHP_MobComponent::GroupKey` appartenant à un groupe d'assaut |
| `UHP_FaunaScanDescriptor` | `AFGCreature` | `UFGScannableDetailsHostileCreature` (celle du jeu) |
| `UHP_NestScanDescriptor` | `AHP_BuildableNest` | aucune (recherche par classe suffit) |

Ces descripteurs ne sont **jamais dans un inventaire** — mais le menu du scanner affiche leur icône
et leur nom : renseigner `mSmallIcon`, `mPersistentBigIcon` et le texte d'affichage, sinon entrée
vide ou carré magenta (piège déjà payé sur les items du mod).

**Résultat attendu** : les trois entrées apparaissent dans le menu du scanner **une fois
débloquées** (étape 6), avec nom et icône corrects.

### Étape 6 — Débloquer en C++, et tricher pour tester

Le déblocage réel passera par la MAM (étape 7), mais on le teste **avant** de toucher à l'éditeur —
c'est la règle « les cheats d'abord ».

1. `UHP_ScannerUnlock : UFGUnlockScannableObject` (la classe du jeu est `abstract`, donc on
   sous-classe et on remplit `mScannableObjects` au constructeur — exactement le motif de
   `UHP_TurretUnlock` face à `UFGUnlockRecipe`). Chaque entrée porte
   `ActorsAllowedToScan = { AFGObjectScanner::StaticClass() }` : la tour radar ne doit pas hériter
   de nos cibles.
2. Commande `/radar unlock [waves|fauna|nests|all]` appelant directement
   `AFGUnlockSubsystem::UnlockScannableObject()`.

**Résultat attendu** : `/radar unlock all` → les trois entrées deviennent sélectionnables dans le
menu du scanner, sans aucune recherche MAM.

### Étape 7 — Créer les trois recherches MAM (partie éditeur)

**C'est la seule partie qui ne peut pas être en C++** : `UFGResearchTreeNode::GetNodeSchematic()`
est un `BlueprintImplementableEvent` — un nœud d'arbre de recherche répond par un Blueprint, pas
par du code. Il faut donc un BP d'arbre et trois BP de nœuds.

Les trois schematics, eux, restent en C++ (`UHP_RadarWaveSchematic`, `…Fauna`, `…Nest`, type
`EST_MAM`), sur le modèle de [`HP_TurretSchematic.h`](../Source/HostilePlanet/Public/Turrets/HP_TurretSchematic.h).

> ❗ La recette clic-par-clic de cette étape sera écrite dans un document séparé
> (`docs/recette_MAM_radar.md`) au moment de la faire, comme pour la tourelle — ce plan-ci s'arrête
> à « ce qu'il faut créer et pourquoi ».

**Résultat attendu** : trois nœuds visibles dans la MAM, chacun débloquant sa cible de scan.

### Étape 8 — Vérifier en jeu

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./alpakit.sh
```

## Vérification finale

- [ ] Scanner en main, cible « vagues » sélectionnée : l'écran affiche le disque radar.
- [ ] `/siege` lance un assaut → les assaillants apparaissent, y compris hors de vue.
- [ ] Le dernier survivant d'une vague est retrouvable en suivant son blip.
- [ ] Cible vanilla sélectionnée (Mercer Sphere, disque dur…) : l'écran est **inchangé**.
- [ ] Aucun message d'erreur `Unused Friend` à la compilation.
- [ ] Le jeu ne perd pas d'images quand le radar tourne (le dessin est du canvas 2D, pas un scan
      d'acteurs — si ça rame, c'est que les sources de l'étape 4 balayent le monde).

## Pièges & précisions

- Si **le radar clignote ou disparaît une frame sur deux** → le Blueprint vanilla repeint après
  nous → dessiner depuis un hook plus tardif, ou repeindre en effaçant tout
  (`bClearRenderTarget = true`) à chaque passage.
- Si **l'éditeur Unreal refuse de s'ouvrir après l'ajout du hook** → un hook a été posé au temps de
  l'éditeur → tout `SUBSCRIBE_*` doit être dans `if (!WITH_EDITOR)`, jamais en `#if`.
- Si **le hook ne se déclenche jamais** → `Tick` est virtuel : utiliser
  `SUBSCRIBE_UOBJECT_METHOD_AFTER`, pas `SUBSCRIBE_METHOD`. Et une fonction `FORCEINLINE` n'est pas
  hookable du tout.
- Si **une entrée du menu du scanner est vide ou magenta** → icônes du descripteur non renseignées.
- Si **le jeu plante au chargement d'une sauvegarde** → un `ConstructorHelpers::FObjectFinder`
  traîne hors d'un constructeur (compile, mais fatal au chargement).
- `EST_MAM` et non `EST_Milestone` : un milestone exige **deux** icônes distinctes, dont un
  `FSlateBrush`, sans quoi le HUB affiche une case vide sans le moindre message d'erreur.
- Committer **avant** de shipper : l'empreinte du worktree manager inclut le commit, sinon le badge
  « dans le jeu » ment.

## Rollback

Le radar ne modifie aucune donnée de sauvegarde : les descripteurs débloqués vivent dans
`AFGUnlockSubsystem` (sauvegardé par le jeu), le reste est du dessin. Pour tout annuler, retirer le
`SUBSCRIBE_UOBJECT_METHOD_AFTER` et re-shipper : l'écran du scanner redevient celui du jeu. Les
trois entrées de menu restent débloquées dans les sauvegardes concernées, mais sans effet.

## Références

- [FGObjectScanner.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Equipment/FGObjectScanner.h) — l'appareil, sa render target, `PaintScannerScreen`
- [FGScannableDetails.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/FGScannableDetails.h) — `FScannableObjectData`, `UFGScannableDetails` et ses sous-classes
- [FGItemDescriptor.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Resources/FGItemDescriptor.h) — les champs de scan d'un descripteur
- [FGUnlockScannableObject.h](../../../SatisfactoryModLoader/Source/FactoryGame/Public/Unlocks/FGUnlockScannableObject.h) — l'unlock à sous-classer
- [HP_FaunaHooks.cpp](../Source/HostilePlanet/Private/Fauna/HP_FaunaHooks.cpp) — le patron de hook du mod
- [HP_TurretUnlock.h](../Source/HostilePlanet/Public/Turrets/HP_TurretUnlock.h) — le patron « sous-classer un unlock abstrait »

## Journal

- 2026-08-10 — création : décisions (greffe sur le scanner vanilla, 3 recherches MAM, mesh vanilla),
  8 étapes, 3 points à confirmer en jeu.
- 2026-08-10 — étapes 1 et 2 livrées (transformer, hook `Tick`, commande `/radar`, mire à pixel
  témoin). Le `Friend` sur une classe non-`UObject` fonctionne, à condition de la déclarer `class`
  et non `struct`. Reste à lire le verdict de la mire en jeu.
- 2026-08-10 — verdict lu : le jeu repeint après `Tick`. Le dessin déménage sur un hook *after* de
  `PaintScannerScreen` (un `BlueprintImplementableEvent` est hookable par son amorce C++), et le
  cadran de l'étape 3 couvre désormais tout l'écran. Reste l'étape 4 : les blips.
- 2026-08-10 — la render target du scanner ne fait que **256×64** : c'est son bandeau de titre, pas
  son écran. Le reste de l'affichage vanilla sort des paramètres du matériau
  `ObjectScannerScreenStatic` (`Value` dessine l'arc). Le plein écran passe donc par un QUAD posé
  devant, et non par la surface du jeu.
- 2026-08-10 — quatre crashes pour apprendre qu'un **master Material de mod** est inutilisable dans
  le jeu empaqueté, quels que soient ses drapeaux. Le quad porte un matériau DU JEU.
- 2026-08-10 — étapes 4 à 6 livrées : échos (vagues / faune / nids) depuis le director, cadence de
  vrai radar (échos à 0,5 Hz au passage de l'aiguille, dessin à 15 Hz, persistance du phosphore),
  et le mode devient la cible de scan « Radar de menace », débloquée par `/radar unlock`.
