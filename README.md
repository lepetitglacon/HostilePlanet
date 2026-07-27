# Hostile Planet

Un mod pour [Satisfactory](https://www.satisfactorygame.com/), construit avec le
[Satisfactory Mod Loader (SML)](https://docs.ficsit.app/satisfactory-modding/latest/index.html).

- **Mod reference** : `HostilePlanet`
- **Type** : Blueprint + C++ (GameFeature)
- **Dépendance** : SML `^3.12.0`
- **Version du jeu** : `>=491125`

## Développement

Ce dépôt contient **uniquement le mod** (`HostilePlanet`). Il se place dans le starter
project SML sous `Mods/GameFeatures/HostilePlanet/`.

```
Mods/
└── GameFeatures/
    └── HostilePlanet/   ← ce dépôt
```

### Mise en place
1. Avoir un environnement de modding Satisfactory fonctionnel (moteur CSS + SML + Wwise).
2. Cloner ce dépôt dans `SatisfactoryModLoader/Mods/GameFeatures/HostilePlanet`.
3. Ouvrir `FactoryGame.uproject` dans l'éditeur Unreal, le module se compile automatiquement.

### Packaging
Via le panneau **Alpakit** de l'éditeur (bouton *Alpakit!*), qui produit le `.smod`
installable par le Satisfactory Mod Manager.

## Structure
- `Source/HostilePlanet/` — module C++ (`.Build.cs`, `Public/`, `Private/`)
- `Content/` — assets Blueprint (dont le `GameFeatureData`)
- `Config/` — configuration du plugin
- `Resources/Icon128.png` — icône du mod

## Note git-lfs
Les assets Unreal (`*.uasset`, `*.umap`, …) sont suivis via **git-lfs** (voir `.gitattributes`).
Après clonage : `git lfs install` puis `git lfs pull` si nécessaire.

## Licence
À définir.
