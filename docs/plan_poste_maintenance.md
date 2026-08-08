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
- [ ] Rien côté éditeur avant l'étape 9 — tout ce qui précède se teste par `alpakit.sh` + relance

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
le réécrire en Slate est un piège, et [UI_Widget_Guide.md](UI_Widget_Guide.md) documente déjà ce que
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

**Résultat attendu** : à cette étape, plus rien ne se répare tout seul en jeu — c'est normal et c'est
la décision D1. `/repair list` et `/repair` à la main restent les seuls chemins jusqu'à l'étape 8.

> ❓ **À confirmer** : faut-il garder une commande `/repair auto` qui fait tourner la boucle sans
> agent, le temps que le rumba existe ? Hypothèse retenue : oui, en cheat pur, pour ne pas perdre le
> banc d'essai de la boucle entre l'étape 5 et l'étape 8.

### Étape 6 — L'outil de réparation à main (#45)

Équipement tenu en main : trace depuis la caméra, si la cible est un `AFGBuildable` abîmé, on
consomme des kits de l'inventaire du joueur et on remonte l'intégrité.

- Base : `AFGEquipment` (`Source/FactoryGame/Public/Equipment/FGEquipment.h`).
- Modèle de consommation : `FGConsumableEquipment` (l'équipement qui dépense un item à l'usage).
- Prix : `UHP_BuildingHealthComponent::GetRepairCostInKits()` — le **même** barème que le reste,
  sinon les chemins de réparation divergent.
- Recette : craftable à l'atelier d'équipement, ce qui referme la boucle de fiction avec l'étape 1.

**Résultat attendu** : viser une machine abîmée, clic, la barre d'intégrité remonte, les kits
descendent dans l'inventaire du joueur. Viser une machine intacte ne consomme rien.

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

### Étape 11 — Coquille BP de l'UI du poste (ÉDITEUR — recette pas-à-pas)

Seule étape qui exige l'éditeur. À écrire clic par clic dans un `recette_widget_poste_maintenance.md`
au moment de la faire, en s'appuyant sur les leçons déjà tirées dans
[UI_Widget_Guide.md](UI_Widget_Guide.md) :

- fenêtre `Widget_Window_DarkMode`, contenu dans un panneau **avec fond** (sinon il s'écrase sur le
  titre) ;
- les grilles d'inventaire **encadrées**, jamais posées à nu ;
- `Block Movement` + `Block Mouse Look` cochés, sinon le prompt du monde reste affiché ;
- alimentation des grilles au bon endroit du graphe (`Event Init`, pas `Event Construct`).

> ❓ **À confirmer avant d'écrire la recette** : les deux inspections encore ouvertes du guide UI —
> la classe parente de `Widget_Storage`, et la vraie fonction publique de `Widget_Inventory` qui
> reçoit un `FGInventoryComponent`. Sans elles, la recette devinerait à nouveau.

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
- [UI_Widget_Guide.md](UI_Widget_Guide.md) — anatomie des UI d'interaction du jeu
- Jeu : `Source/FactoryGame/Public/Buildables/FGBuildableDroneStation.h` (trois inventaires + UI à
  onglets), `Source/FactoryGame/Public/Equipment/FGConsumableEquipment.h` (équipement qui consomme)

## Journal

- 2026-08-08 — création : mesh atelier, deux inventaires (kits + batteries vanilla), bascule
  réparateur → hub, progression main/rumba/drones, découpage de l'UI en Slate C++ + coquille BP
