# Poste de maintenance — du réparateur au hub d'entretien

> **Objectif** : faire du Poste de maintenance le **centre de l'entretien** — il stocke, il montre,
> il abrite les agents — et faire de la réparation une progression d'agents (main → rumba → drones)
> plutôt qu'un bâtiment qui répare tout seul.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-08

## Contexte

Le Poste de maintenance existe depuis `f12f14d` ([#60](https://github.com/lepetitglacon/HostilePlanet/issues/60),
worktree `integrity-v03`) : mesh du conteneur Mk1, un inventaire de kits alimenté par tapis, et une
boucle qui remet à neuf le bâtiment le plus abîmé de son rayon toutes les 5 s. Il marche, il est
installé, il est prouvé au cheat.

Ce plan le refond sur trois axes décidés le 2026-08-08 :

1. le **corps** — mesh de l'atelier d'équipement, deux inventaires au lieu d'un ;
2. le **rôle** — il cesse de réparer lui-même ; ce sont des **agents** qui réparent ;
3. l'**interface** — une UI à onglets qui rende les trois usages (stock, liste des abîmés, réglage
   des agents) lisibles au même endroit.

**Hors périmètre** : le calcul du prix d'une réparation (barème par phase, déjà en place dans
`AHP_IntegritySubsystem::GetRepairCostInKits`), le registre des abîmés (#43, fait), et la production
des kits (#46, fait).

## Prérequis

- [x] Registre des bâtiments abîmés — `AHP_IntegritySubsystem` (#43)
- [x] Kit de maintenance + recette + déblocage (#46)
- [x] `UHP_BuildingHealthComponent` avec intégrité, réparation et prix (#41)
- [x] Worktree `integrity-v03` monté (`curl -s localhost:7799/api/state | jq`)
- [ ] Éditeur nécessaire pour l'UI seulement (étapes 11-12). Tout le reste, **y compris le visuel de
      l'outil tenu en main**, se fait en C++ et se teste par un Ship + relance du jeu

> 💡 **Qui shippe** : c'est Esteban qui lance `alpakit.sh`, pas l'assistant — plusieurs sessions
> travaillent sur `integrity-v03` en même temps, et deux AutomationTool en parallèle se marchent
> dessus. L'assistant code, committe, et signale quand il y a de quoi shipper.

## Décisions

### D1 — Le poste ne répare plus ; il héberge ceux qui réparent

La réparation par rayon déjà codée rendrait les rumbas et les drones décoratifs : trois systèmes
pour un seul geste, et c'est le plus ancien qui gagne. On déplace donc la boucle du **bâtiment**
vers l'**agent**, et la progression devient une progression de portée et de main-d'œuvre :

| Palier | Agent | Portée | Ce qui limite |
|---|---|---|---|
| Early | le joueur + outil de réparation (#45) | bras | les allers-retours |
| Mid | rumba, au sol, sous les machines | le sol de la base | vitesse, escaliers, relief |
| Late | drone de maintenance | large rayon | coût, batteries |

Conséquence assumée : **un poste sans agent ne répare rien**. C'est ce qui donne sa raison d'être à
l'outil à main en début de partie, au lieu qu'un bâtiment le périme le lendemain.

Ce n'est pas une réécriture : la boucle actuelle (`RepairTick`) *est* le comportement du rumba, sans
corps. On la déplace, on lui ajoute un déplacement. Méthode « les cheats d'abord » menée jusqu'au
bout — le comportement était prouvé avant que l'incarnation existe.

### D2 — Deux inventaires : kits et batteries

« Un slot pour les repair kit et un pour l'alimentation » = **deux inventaires d'items distincts**.
Le second contient l'énergie des agents.

**Item retenu pour l'énergie : la batterie vanilla** (`Desc_Battery`), pas un nouvel item. C'est
déjà la convention du jeu — les drones vanilla consomment des batteries — donc aucun descripteur,
aucune icône, aucun mesh de convoyeur à produire (voir la checklist des pièges d'un item custom :
mesh convoyeur + icônes + stack size, sinon invisible ou magenta).

Le patron à copier existe dans le jeu : `AFGBuildableDroneStation` tient exactement trois
inventaires — `mInputInventory`, `mOutputInventory`, `mFuelInventory` — avec une UI à onglets
par-dessus. On copie, on ne devine pas.

### D3 — L'UI se coupe en deux, et seule la moitié « slots » passe par l'éditeur

Les slots d'items (glisser-déposer, piles, clic droit) sont le `Widget_Inventory` du jeu, en UMG :
le réécrire en Slate est un piège, et [recettes/widgets-ui-de-machine.md](recettes/widgets-ui-de-machine.md) documente déjà ce que
coûte de *deviner* ce widget.

Tout le reste — onglets, liste des abîmés qui se rafraîchit, bouton « réparer » par ligne, réglages
des rumbas — se fait **sans éditeur** : `FHP_DevPanel` est déjà une fenêtre Slate à onglets, boutons
et texte live, 100 % C++.

La couture qui évite d'avoir à choisir : une **coquille BP figée** (fenêtre + grilles d'inventaire du
jeu, dessinée une fois) qui accueille un `UWidget` C++ dont `RebuildWidget()` rend notre Slate. Tout
ce qui bouge reste en C++, éditable sans rouvrir l'éditeur ; on ne repasse par l'éditeur que si la
*forme* de la fenêtre change.

### D4 — Étiquette de version

[#60](https://github.com/lepetitglacon/HostilePlanet/issues/60) porte le label `v0.4` alors qu'on la
traite dans le worktree `integrity-v03`. L'outil à main [#45](https://github.com/lepetitglacon/HostilePlanet/issues/45),
lui, est bien `v0.3`. Les étapes 1 à 6 ci-dessous sont du v0.3 ; à partir du rumba (étape 7) c'est du
v0.4 — à rebasculer sur le bon jalon quand on ouvrira les issues manquantes.

---

## Étapes

### Étape 1 — Remplacer le mesh par celui de l'atelier d'équipement

Dans le constructeur de
[HP_BuildableMaintenanceStation.cpp](../Source/HostilePlanet/Private/Integrity/HP_BuildableMaintenanceStation.cpp),
remplacer le chemin du conteneur Mk1 par celui de l'atelier :

```cpp
static ConstructorHelpers::FObjectFinder<UStaticMesh> StationMesh(
    TEXT("/Game/FactoryGame/Buildable/Factory/Workshop/Mesh/SM_WorkShop.SM_WorkShop"));
```

**Résultat attendu** : le poste posé en jeu a la silhouette de l'atelier d'équipement (établi bas et
large), pas d'un conteneur.

> 💡 `SM_WorkShop` est le mesh nu. Le `Build_Workshop` vanilla y ajoute un `Deco_Workshop` (les
> objets posés sur l'établi) et un matériau de verre. On ne prend que le mesh principal : la déco
> vanilla appartient au geste de craft à la manivelle, qui n'est pas le nôtre.

### Étape 2 — Recalculer la clearance depuis les bornes du mesh

La clearance actuelle est codée en dur sur l'empreinte du conteneur (±270 cm, 400 cm de haut) : sur
un établi bas et large, elle interdirait de poser des choses à côté et laisserait un vide au-dessus.

Plutôt que de mesurer à l'œil, la **dériver du mesh** — il est déjà chargé à cet instant du
constructeur :

```cpp
const FBox MeshBox = StationMesh.Object->GetBoundingBox();
FFGClearanceData Clearance;
Clearance.Type = EClearanceType::CT_Default;
Clearance.ClearanceBox = MeshBox;
mClearanceData.Add(Clearance);
```

**Résultat attendu** : en tenant l'hologramme, le volume bleu épouse l'établi. Deux postes posés
côte à côte se touchent sans se chevaucher ni laisser 2 m d'écart.

> ⚠️ **À vérifier en jeu, et seulement en jeu.** Dans le starter project, les meshes du jeu sont des
> placeholders vides ([ReuseGameFiles.md](sml-dev-docs/pages/ReuseGameFiles.md)) : `GetBoundingBox()`
> y rendrait les bornes d'un cube, pas celles de l'établi. C'est le jeu installé qui fournit la vraie
> géométrie au moment où le constructeur tourne. Si la clearance se révélait absurde en jeu, la
> repasser en valeurs explicites plutôt que la dériver.

### Étape 3 — Ajouter l'inventaire de batteries

Deuxième `UFGInventoryComponent` à côté de `KitInventory`, restreint à `Desc_Battery`. Le descripteur
se charge **dans le constructeur** — un `FClassFinder` appelé ailleurs compile mais tue le
chargement de la partie.

```cpp
static ConstructorHelpers::FClassFinder<UFGItemDescriptor> BatteryDesc(
    TEXT("/Game/FactoryGame/Resource/Parts/Battery/Desc_Battery.Desc_Battery_C"));
```

Puis, dans `BeginPlay`, le même dimensionnement que pour les kits :
`Resize(2)` + `SetAllowedItemOnIndex` sur la classe trouvée.

**Résultat attendu** : `/repair list` inchangé, et une batterie glissée à la main dans le poste y
reste ; un kit refusé dans le slot batterie et inversement.

### Étape 4 — Donner une entrée de tapis à chaque inventaire

Un `UFGFactoryConnectionComponent` ne pousse que dans **un** inventaire. Avec deux inventaires, il
faut deux connecteurs, sur deux faces distinctes de l'établi, chacun `SetInventory(...)` sur le sien
dans `BeginPlay` — comme `Input0` le fait déjà pour les kits.

**Résultat attendu** : deux points d'accroche de tapis visibles sur le bâtiment. Un tapis de kits sur
l'un remplit le stock de kits ; un tapis de batteries sur l'autre remplit le stock de batteries ;
brancher les tapis à l'envers ne remplit rien (et c'est le comportement voulu, pas un bug).

> 💡 Alternative écartée : un connecteur unique qui trierait l'item entrant vers le bon inventaire.
> Plus confortable pour le joueur, mais invisible — rien à l'écran n'expliquerait pourquoi une
> batterie part à droite et un kit à gauche. Deux entrées se lisent.

### Étape 5 — Sortir la boucle de réparation du bâtiment

`RepairTick()` quitte `AHP_BuildableMaintenanceStation` pour devenir le comportement d'un **agent**.
La sélection de cible (« le plus abîmé du rayon, prix identique à `/repair` ») ne change pas d'une
ligne — seul son propriétaire change.

Forme retenue : un `UHP_RepairAgentComponent` porté par l'agent, qui reçoit une référence vers son
poste (source des kits) et expose `TryRepairOne()`. Le poste, lui, ne garde que le stock, les
compteurs, et la liste de ses agents.

La sélection de cible, elle, remonte d'un cran : `AHP_IntegritySubsystem::FindMostDamagedNear()`.
Ils sont déjà trois à en avoir besoin (l'agent, `/repair list`, l'UI du poste), et trois définitions
de « le plus abîmé » finiraient par ne pas désigner le même bâtiment.

Le poste garde la caisse (`ConsumeKits`, tout ou rien) et les compteurs ; l'agent dépense.

**`/repair auto [on|off]`** allume la ronde de transition — un `UHP_RepairAgentComponent` porté par
le poste lui-même, éteint par défaut. Ce n'est pas un brouillon : c'est exactement le composant qui
sera monté sur le rumba, simplement porté par le bâtiment en attendant qu'un corps existe. Sans
argument la commande bascule.

**Résultat attendu** : un poste posé ne répare plus rien tant qu'on n'a pas tapé `/repair auto` —
c'est la décision D1, pas un oubli. Une fois allumée, la ronde se comporte exactement comme avant.

**État : fait** (`build.sh` OK).

### Étape 6 — L'outil de réparation à main (#45)

Équipement tenu en main : trace depuis la caméra, si la cible est un `AFGBuildable` abîmé, on
consomme des kits de l'inventaire du joueur et on remonte l'intégrité.

- Base : `AFGEquipment`, slot **`ES_ARMS`** — c'est le slot « tenu en main » du jeu (tronçonneuse,
  fusil, scanner). `ES_HANDS` n'existe pas.
- Le clic n'arrive que si `mDefaultEquipmentActions` déclare `PrimaryFire` ; sans ça,
  `HandleDefaultEquipmentActionEvent` n'est jamais appelé.
- La réparation part en **`Server_Repair`** (RPC) : un client ne décide pas de l'état d'un bâtiment
  ni du contenu d'un inventaire. Même schéma que `AFGConsumableEquipment::Server_Consume`.
- Prix : `UHP_BuildingHealthComponent::GetRepairCostInKits()` — le **même** barème que le reste,
  sinon les chemins de réparation divergent.
- Recette : **uniquement** à l'atelier d'équipement (`BP_WorkshopComponent`), ce qui referme la
  boucle de fiction avec l'étape 1. 4 plaques renforcées + 2 rotors, 10 s.
- Assets empruntés : mesh `SM_Trinket_Wrench_01` (la seule vraie clé du contenu vanilla, prévue pour
  pendre à une ceinture → agrandie ×4), icônes de la tronçonneuse.

**Résultat attendu** : viser une machine abîmée, clic, l'intégrité remonte à 100 %, les kits
descendent dans l'inventaire du joueur. Viser une machine intacte ne consomme rien et n'attache
aucun composant.

**État : fait et validé en jeu.** Comportement et visuel, **entièrement en C++**, sans Blueprint.

Le comportement a marché vite ; l'affichage a demandé une journée pour une raison qui méritait d'être
écrite : un `AFGEquipment` reste **invisible** tant que sept réglages ne sont pas posés, et **aucun
ne produit d'erreur**. La sortie est venue de la lecture de [BulkUpgrade](https://github.com/tazzvinnie/BulkUpgrade),
seul mod public avec un outil tenu en main visible — dont le `Content/` ne contient aucun Blueprint.

Les sept réglages, les pièges (mobilité `Movable`, mesh **squelette** obligatoire, montage
d'équipement pour la pose des bras, matériaux 1P/3P, `AccessTransformers` pour les poses privées) :
→ **[recettes/equipement-tenu-en-main.md](recettes/equipement-tenu-en-main.md)**. À relire avant tout futur
équipement — le bracelet (#37), une arme.

### Étape 6 bis — L'invite à l'écran « réparer »

Rien ne dit au joueur qu'un bâtiment est réparable ni quelle touche presser. Il faut une invite du
type « [touche] Réparer — 3 kits », affichée quand l'outil est en main **et** que le bâtiment visé
est abîmé, comme le jeu le fait pour ses propres interactions.

Le C++ a déjà tout ce qu'il faut : la visée (le même trace que la réparation) et le prix
(`GetRepairCostInKits`). Reste à choisir le support d'affichage — la piste à creuser est
`GetEquipmentLookAtDescOverride` / `OnInteractWidgetAddedOrRemoved` de `AFGEquipment`, qui existent
précisément pour ça.

**Comment le jeu fait ça** — deux mécanismes distincts, complémentaires :

- **La surbrillance** : `UFGOutlineComponent::ShowOutline(Actor, EOutlineColor::OC_USABLE)`, obtenu
  par `Character->GetOutline()`. C'est le halo que le jeu met sur ce que tu peux utiliser, et c'est
  exactement ce que fait BulkUpgrade sur sa cible. Couleurs disponibles : `OC_USABLE`,
  `OC_DISMANTLE`, `OC_RED`… — de quoi distinguer « réparable » de « pas assez de kits ».
- **Le texte** : notre `FHP_DebugHud` (Slate, 100 % C++, zéro asset) sait déjà afficher une ligne
  live. Il peut écrire « Réparer : Constructeur — 3 kits (tu en as 12) ».

Ça demande d'activer le tick sur l'outil pour tracer en continu, comme le fait BulkUpgrade.

> ❓ **À confirmer** : l'invite annonce le **clic gauche** (ce qui marche aujourd'hui) ou faut-il
> déplacer la réparation sur le **clic droit** ? Hypothèse retenue : garder le clic gauche et écrire
> la bonne touche dans l'invite — le clic droit reste libre pour un mode secondaire (réparer tout à
> portée ?).

### Étape 7 — Le rumba (corps de l'agent)

Acteur simple, pas une créature : pas de controller, pas d'anim. Un mesh, un déplacement au sol vers
la cible choisie par son `UHP_RepairAgentComponent`, et un retour au poste pour recharger kits et
batterie.

Budget : une créature complète coûte 0,232 ms, sans controller ni anim 0,0035 ms — un rumba tient
largement dans le second ordre de grandeur. Quelques unités par base ne se voient pas au profileur.

**Résultat attendu** : `/repair rumba` fait sortir un rumba du poste, il roule jusqu'à la machine la
plus abîmée, elle remonte à 100 %, il rentre.

### Étape 8 — Rebrancher la réparation automatique sur les agents

Le poste distribue : il pioche les cibles dans le registre des abîmés, les attribue à ses agents
libres, et refuse de lancer un agent sans batterie. Le retrait de `/repair auto` (étape 5) se fait
ici.

**Résultat attendu** : la boucle de la v0.3 est refermée comme avant `f12f14d`, mais visible — on
*voit* qui répare, et couper les batteries arrête l'entretien.

### Étape 9 — Onglet « Intégrité » dans le panneau de dev (zéro éditeur)

Avant toute UI de bâtiment, poser les mêmes données et les mêmes actions dans `FHP_DevPanel` : la
liste des abîmés, le coût total, les boutons « tout réparer » et les réglages d'agents.

C'est la version cheat de l'interface : si la liste est illisible, si le tri est mauvais, si une
action manque, on le découvre ici — pas après avoir monté un widget.

**Résultat attendu** : `/panel` → onglet Intégrité → la liste se rafraîchit en direct pendant qu'un
assaut abîme des machines.

### Étape 10 — Widget C++ hôte du Slate

`UWidget` en C++ dont `RebuildWidget()` rend la liste Slate de l'étape 9. Il se dépose comme
n'importe quel widget dans le designer, mais tout son contenu vit en C++.

**Résultat attendu** : le widget apparaît dans la palette du designer UMG sous la catégorie du mod.

### Étape 11 — Relever les deux inconnues du guide UI (ÉDITEUR, lecture seule)

Deux inspections, **rien à modifier, rien à sauvegarder**. Sans elles, la recette de l'étape 12
devinerait à nouveau la façon d'alimenter une grille d'inventaire — c'est exactement ce qui a produit
les slots magenta de la tourelle. Peut se faire **à n'importe quel moment**, indépendamment des
étapes 1 à 10.

Prérequis : un build éditeur de ce worktree (`build.sh`, ou le bouton *Build* du manager sur la ligne
`integrity-v03`) — le manager n'en a aucun d'enregistré pour cette branche aujourd'hui.

1. Ouvrir l'éditeur (`run-editor.sh`, ou *Ouvrir l'éditeur Unreal* dans le manager).
2. Dans le **Content Browser** (panneau du bas), cliquer l'icône **Settings** (roue dentée, en haut à
   droite du panneau) et cocher **Show Engine Content** *et* **Show Plugin Content**. Sans ça, le
   contenu du jeu n'apparaît pas dans l'arborescence.
3. Coller ce chemin dans la barre de recherche du Content Browser : `Widget_Storage`.
   L'asset est à `Content/FactoryGame/Buildable/-Shared/Widgets/Widget_Storage`.
4. Double-cliquer dessus. La fenêtre du **UMG Designer** s'ouvre.
5. En haut à droite de cette fenêtre, cliquer l'onglet **Graph** (à côté de *Designer*).
   **À relever n°1** : dans le bandeau, ou via le bouton **Class Settings** (barre d'outils du haut)
   → panneau **Details** à droite → section **Class Options** → champ **Parent Class**. Noter le nom
   exact. *C'est là que vit le `Init` qui alimente réellement l'inventaire.*
6. Fermer, puis chercher `Widget_Inventory` — asset à
   `Content/FactoryGame/Interface/UI/InGame/Widget_Inventory`. Double-cliquer.
7. **À relever n°2** : même chemin (**Class Settings** → **Parent Class**), puis dans le panneau
   **My Blueprint** (à gauche), section **Functions** : noter **toute fonction publique dont un
   paramètre est un `FGInventoryComponent`** — son nom exact et l'ordre de ses paramètres.
8. **À relever n°3** : toujours dans `Widget_Inventory`, onglet **Designer**, sélectionner le widget
   racine et regarder dans **Details** ce qui fixe le **nombre de colonnes** / la taille de la grille
   (une variable exposée, un Uniform Grid, une taille en dur).

**Résultat attendu** : trois réponses écrites quelque part. Elles remplacent le bloc « Ce qu'il reste
à confirmer » de [recettes/widgets-ui-de-machine.md](recettes/widgets-ui-de-machine.md) §5, et rendent l'étape 12 mécanique.

> 💡 Ne rien sauvegarder en sortant. Si l'éditeur propose *Save selected assets*, répondre non : ce
> sont des assets du jeu, on les lit, on ne les touche pas.

### Étape 12 — Coquille BP de l'UI du poste (ÉDITEUR — recette pas-à-pas)

À écrire clic par clic dans un `recette_widget_poste_maintenance.md` au moment de la faire, en
s'appuyant sur les leçons déjà tirées dans [recettes/widgets-ui-de-machine.md](recettes/widgets-ui-de-machine.md) :

- fenêtre `Widget_Window_DarkMode`, contenu dans un panneau **avec fond** (sinon il s'écrase sur le
  titre) ;
- les grilles d'inventaire **encadrées**, jamais posées à nu ;
- `Block Movement` + `Block Mouse Look` cochés, sinon le prompt du monde reste affiché ;
- alimentation des grilles au bon endroit du graphe (`Event Init`, pas `Event Construct`), avec la
  fonction relevée à l'étape 11 — et non une fonction devinée.

## Vérification finale

- [ ] Le poste a la silhouette de l'atelier, et sa clearance épouse le mesh
- [ ] Kits et batteries se remplissent chacun par son tapis, et refusent l'item de l'autre
- [ ] `/repair list` liste toujours les abîmés, triés, avec distance et coût
- [ ] L'outil à main répare en visant, au même prix que `/repair`
- [ ] Un rumba sort, répare, rentre ; sans batterie il ne sort pas
- [ ] La sauvegarde survit : recharger la partie garde les stocks, les abîmés et les agents

## Pièges & précisions

- Si un `ConstructorHelpers::FObjectFinder` / `FClassFinder` est appelé **hors** du constructeur →
  ça compile, puis le chargement de la partie plante (log Proton `FactoryGame.log`). Toujours dans
  le constructeur, jamais dans `BeginPlay`.
- Si le poste est shippé sans être committé → l'empreinte du Worktree Manager inclut le commit, donc
  le badge « dans le jeu » ment. Committer d'abord, shipper ensuite.
- Si une machine réparée par deux chemins coûte deux prix différents → un des deux appelle autre
  chose que `GetRepairCostInKits()`. Il n'y a qu'un barème.
- Changement de code pur → **Ship direct** (`alpakit.sh` du worktree), pas de build éditeur : celui-ci
  ne sert qu'aux assets.

## Références

- [#60 Poste de maintenance](https://github.com/lepetitglacon/HostilePlanet/issues/60) ·
  [#45 outil de réparation](https://github.com/lepetitglacon/HostilePlanet/issues/45) ·
  [#46 kits](https://github.com/lepetitglacon/HostilePlanet/issues/46) ·
  [#43 registre](https://github.com/lepetitglacon/HostilePlanet/issues/43)
- [HP_BuildableMaintenanceStation.cpp](../Source/HostilePlanet/Private/Integrity/HP_BuildableMaintenanceStation.cpp)
- [HP_IntegritySubsystem.h](../Source/HostilePlanet/Public/Integrity/HP_IntegritySubsystem.h)
- [HP_BuildingHealthComponent.h](../Source/HostilePlanet/Public/Siege/HP_BuildingHealthComponent.h)
- [HP_DevPanel.h](../Source/HostilePlanet/Public/UI/HP_DevPanel.h) — le Slate à onglets déjà en place
- [recettes/widgets-ui-de-machine.md](recettes/widgets-ui-de-machine.md) — anatomie des UI d'interaction du jeu
- Jeu : `Source/FactoryGame/Public/Buildables/FGBuildableDroneStation.h` (trois inventaires + UI à
  onglets), `Source/FactoryGame/Public/Equipment/FGConsumableEquipment.h` (équipement qui consomme)

## Journal

- 2026-08-08 — création : mesh atelier, deux inventaires (kits + batteries vanilla), bascule
  réparateur → hub, progression main/rumba/drones, découpage de l'UI en Slate C++ + coquille BP
- 2026-08-08 — étapes 1 à 4 faites et committées (`6c2346a`) ; ajout de l'étape 11 (les deux
  inspections éditeur, détaillées clic par clic), l'ancienne étape 11 devient 12 ; précision sur qui
  lance le Ship
- 2026-08-08 — **outil de réparation visible et fonctionnel en jeu**, entièrement en C++. Recette BP
  supprimée (inutile) ; `recettes/equipement-tenu-en-main.md` réécrit sur le modèle BulkUpgrade
- 2026-08-08 — retour de jeu sur l'outil, en trois temps : (1) invisible ; (2) relevé sur
  `Equip_Chainsaw` → les réglages manquants posés en C++, dont
  `mNeedsDefaultEquipmentMappingContext` qui **fait marcher le clic** ; (3) toujours invisible en 1ʳᵉ
  ET 3ᵉ personne → le mesh quitte le C++ pour une coquille BP, comme chaque équipement du jeu. Ajout
  de l'étape 6 bis (invite à l'écran)
- 2026-08-08 — étapes 5 et 6 faites : la ronde passe dans `UHP_RepairAgentComponent`, la requête
  « le plus abîmé » remonte dans le subsystem, `/repair auto` remplace la boucle du bâtiment, et
  l'outil de réparation à main existe (#45). Question ouverte du `/repair auto` tranchée : gardé.
  Piège relevé : `ES_HANDS` n'existe pas, le slot en main est `ES_ARMS`
