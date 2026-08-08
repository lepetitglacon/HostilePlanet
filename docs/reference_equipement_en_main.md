# Référence — un équipement tenu en main, entièrement en C++

> **Objectif** : les quatre réglages sans lesquels un `AFGEquipment` s'équipe, fonctionne, et reste
> **invisible dans la main** — avec les valeurs relevées sur un équipement du jeu.
> **Statut** : validé (relevé sur `Equip_Chainsaw`, 2026-08-08)
> **Dernière mise à jour** : 2026-08-08

## Contexte

`AFGEquipment` ne fournit **aucun mesh** : tous les équipements du jeu sont des Blueprints. On a
d'abord conclu qu'il fallait donc une coquille BP, comme pour la tourelle. C'était faux : rien dans
ce que fait ce Blueprint n'exige l'éditeur — il ne fait que **remplir des propriétés**, toutes
accessibles depuis un constructeur C++. Le seul obstacle réel était qu'on ne connaissait pas les
valeurs. Une fois relevées sur `Equip_Chainsaw`, l'outil de réparation tient entièrement en C++
([HP_RepairTool.cpp](../Source/HostilePlanet/Private/Integrity/HP_RepairTool.cpp)).

Ce qui rend le symptôme coûteux : **aucun des quatre oublis ne produit d'erreur**. L'équipement
s'équipe, la commande marche, la réparation s'applique — les mains sont juste vides.

## Les quatre réglages

| # | Propriété | Valeur retenue | Ce qui casse sans lui |
|---|---|---|---|
| 1 | `mEquipmentSlot` | `ES_ARMS` | l'équipement n'est pas tenu en main (`ES_HANDS` n'existe pas) |
| 2 | `mDefaultEquipmentActions` | `PrimaryFire` | `HandleDefaultEquipmentActionEvent` n'est jamais appelé — le clic n'arrive pas |
| 3 | `mAttachSocket` | `hand_lSocket` | rien ne s'accroche à la main |
| 4 | `mComponentNameToFirstPersonMaterials` | `"ToolMesh"` → `MI_Rockpick_01_1p` | pas de rendu correct en vue subjective (projection Panini) |

Plus un cinquième point, qui n'est pas une propriété mais une **erreur de structure** :

> ⚠️ **Le mesh doit être ENFANT du `RootComponent` hérité, jamais le remplacer.** La classe de base
> crée son propre root, et c'est lui qui est accroché au socket. Écrire `RootComponent = ToolMesh`
> casse la chaîne d'attache. Chez la tronçonneuse, `Chainsaw_skl` est bien un enfant de
> `Root Component (RootComponent)`.

`mArmAnimation` complète le tableau sans être obligatoire : `AE_ResourceCollector` (le pic à roche)
pour un outil métallique à une main. `EArmEquipment` liste tous les gabarits dans
`Source/FactoryGame/Public/CharacterAnimationTypes.h`.

## Comment relire ces valeurs sur un autre équipement

Utile pour un futur équipement du mod (une arme, le bracelet #37), ou si l'un de ces noms change
avec une mise à jour du jeu. **Lecture seule — ne rien sauvegarder en sortant.**

1. Éditeur ouvert, **Content Browser** → **Settings** (roue dentée) → cocher **Show Plugin Content**
   et **Show Engine Content**.
2. Chercher `Equip_Chainsaw` (asset : `Content/FactoryGame/Equipment/Chainsaw/Equip_Chainsaw`),
   double-cliquer.
3. Barre d'outils du haut → **Class Defaults**.
4. Dans la recherche du panneau **Details** (à droite), taper `Attach` → lire **M Attach Socket**.
5. Taper `First Person` → déplier **M Component Name To First Person Materials** : la **clé** est le
   nom du composant mesh, la valeur un tableau contenant le matériau `MI_*_1p`.
6. Taper `Equipment Slot`, puis `Arm Animation`, pour les deux autres.
7. Le panneau **Components** (en haut à gauche) montre la structure : le mesh est un **enfant** de
   `Root Component`, lequel affiche « Edit in C++ » — c'est le root de la classe de base.

> 💡 Sur la tronçonneuse, la table des matériaux 1P compte 15 entrées portant toutes le même nom de
> composant (`Chainsaw_skl`), une par slot de matériau du mesh. Pour un mesh à un seul matériau comme
> notre clé, **une entrée suffit**.

## Si l'outil reste invisible après ça

- **Toujours les mains vides** → vérifier que le nom du composant C++ (`ToolMesh`) est bien la clé
  utilisée dans la table 1P : c'est une correspondance par nom, une faute de frappe est silencieuse.
- **Visible mais mal placé / dans le sol** → `hand_lSocket` est bon, c'est le `SetRelativeScale3D` /
  la Location du mesh qui ne l'est pas. Se règle en C++, donc par un simple Ship.
- **Visible mais se décale quand on change le FOV dans les options** → le matériau 1P n'a pas la
  projection Panini activée. Voir
  [PaniniProjection.md](sml-dev-docs/pages/Modeling/PaniniProjection.md).
- **Visible pour les autres joueurs mais pas pour soi** (ou l'inverse) → c'est la distinction
  première/troisième personne : seul le point 4 concerne la vue subjective.

## Repli : la coquille Blueprint

Inutile aujourd'hui, mais le C++ la reste ouverte : le descripteur cherche
`/HostilePlanet/Equipment/Equip_HP_RepairTool` et ne retombe sur la classe C++ nue que si elle
n'existe pas. Si un réglage se révélait impossible à poser depuis le constructeur, il suffirait de
créer un Blueprint héritant de `HP_RepairTool` à ce chemin exact et d'y régler ce qui manque — sans
toucher au code.

## Journal

- 2026-08-08 — création. Écrit après un aller-retour : l'outil compilait et réparait mais restait
  invisible, on a d'abord conclu « il faut une coquille BP », puis les captures de `Equip_Chainsaw`
  ont montré que le BP ne faisait que remplir des propriétés — donc tout en C++.
