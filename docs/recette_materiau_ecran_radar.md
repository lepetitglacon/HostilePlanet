# Recette — le matériau d'écran du radar

> **Objectif** : donner au radar du scanner un matériau porteur, sans crasher le jeu.
> **Statut** : résolu — le radar utilise un matériau du jeu, aucune étape éditeur n'est requise.
> **Dernière mise à jour** : 2026-08-10

## La règle, et pourquoi elle a coûté quatre crashes

**Un mod Satisfactory ne crée pas de *master Material*. Il crée des *Material Instances* de
matériaux maîtres du jeu.**

| | Nouveau `Material` | `Material Instance` d'un matériau du jeu |
|---|---|---|
| Shaders | le mod doit livrer les siens | réutilise ceux du jeu |
| Dans le jeu empaqueté | **crash fatal** | marche par construction |

Ce qui s'est passé le 2026-08-10 : `M_HP_ScannerScreen`, un master Material créé dans l'éditeur,
a été correctement cuit — ses shaders étaient présents dans
`ShaderArchive-HostilePlanet-PCD3D_SM6`, drapeau « Used with Skeletal Mesh » compris. Et D3D12 a
refusé **tout** pipeline les utilisant, sur mesh à os comme sur mesh statique
(`error 80070057`), ce qu'Unreal traite comme une erreur fatale : le jeu se ferme sans dialogue.

Le réglage du matériau n'était pas en cause. C'était son **type**. La doc SML le dit d'ailleurs en
passant, dans [MainMaterials](sml-dev-docs/pages/Modeling/MainMaterials.md) : *« il est important
de réutiliser les matériaux, Satisfactory particulièrement »*.

> 💡 `Content/UI/M_HP_ScannerScreen.uasset` est conservé dans le dépôt comme trace de l'épisode.
> **Il n'est référencé par aucun code et ne doit pas l'être** : le remettre dans
> `QuadMaterialPaths` ramènerait le crash.

## Ce que le radar utilise aujourd'hui

Aucun asset du mod. Le quad porte `MI_BlueprintDesigner_Display_01`, un matériau du jeu, choisi
après comparaison en jeu des six candidats de `QuadMaterialPaths` — c'est le seul à rendre notre
image sans la délaver ni la traiter comme un masque à teinter.

`/radar mat 0` à `6` permet de refaire la comparaison à tout moment ; l'installation journalise
tous les paramètres du matériau retenu, avec leurs valeurs.

## Si tu veux reprendre la main sur le rendu

Rien ne l'exige — mais si le vert, l'émissivité ou les scanlines doivent être réglés finement,
c'est là qu'un asset du mod devient légitime, à condition que ce soit une **instance** :

### Étape 1 — Ouvrir l'éditeur

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/defense-v04 && ./build.sh && ./run-editor.sh
```

### Étape 2 — Créer l'instance

Dans le **Content Browser**, active **Settings → Show Engine Content** *et* **Show Plugin Content**,
puis navigue jusqu'à
`FactoryGame/Buildable/Factory/BlueprintDesigner/Material/MI_BlueprintDesigner_Display_01`.

Clic droit dessus → **Create Material Instance**. Range le résultat dans `HostilePlanet/UI/` et
nomme-le `MI_HP_ScannerScreen`.

**Résultat attendu** : un asset au nom en `MI_`, dont le panneau **Details** liste les paramètres
du parent avec une case à cocher devant chacun.

### Étape 3 — Régler

Coche les paramètres à surcharger et ajuste-les. Aucune compilation de shader n'a lieu : c'est ce
qui rend l'opération sûre.

**Save**, ferme l'éditeur.

### Étape 4 — Le brancher

Ajouter son chemin en tête de `QuadMaterialPaths`, dans
[HP_ScannerRadar.cpp](../Source/HostilePlanet/Private/Scanner/HP_ScannerRadar.cpp) :

```cpp
TEXT("/HostilePlanet/UI/MI_HP_ScannerScreen.MI_HP_ScannerScreen"),
```

puis `./build.sh && ./alpakit.sh`.

## Vérification

- [ ] En jeu, `/radar unlock`, puis sélectionner « Radar de menace » sur le scanner.
- [ ] Le cadran s'affiche sur tout l'écran de l'appareil.
- [ ] Aucune fermeture brutale du jeu — un crash ici veut dire qu'un master Material s'est glissé
      dans la liste.

## Journal

- 2026-08-10 — création (recette d'un master Material).
- 2026-08-10 — **réécrite** : ce master Material fait crasher le jeu quel que soit son réglage. La
  bonne pratique est l'instance d'un matériau du jeu ; le radar se passe désormais de tout asset.
