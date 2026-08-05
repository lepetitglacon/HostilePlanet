# Guide UI — widgets d'interaction façon Satisfactory

Référence pour construire des interfaces de machine (la fenêtre qui s'ouvre quand on appuie sur **E**
sur un bâtiment) qui ressemblent aux vraies UI du jeu — constructor, coffre, etc.

> **Pourquoi ce doc existe.** Nos premières recettes (`recette_widget_tourelle.md`,
> `recette_widget_tourelle_constructor.md`) **devinaient** comment réutiliser la grille d'inventaire du
> jeu. Résultat en jeu : panneau qui chevauche son titre, slots magenta ✕, textes non liés. En
> disséquant le vrai `Widget_Storage` (l'UI du coffre, même famille visuelle que le constructor) on
> comprend **pourquoi**, et **comment faire correctement**. Principe du projet :
> [ReuseGameFiles](sml-dev-docs/pages/ReuseGameFiles.md) — on copie le jeu, on ne devine pas.

---

## 1. La chaîne de classes d'une UI d'interaction

```
FGInteractWidget                 (classe C++ du jeu : porte le champ mInteractObject)
   └─ Widget_UseableBase         (base fournie au starter project — hérite de FGInteractWidget)
        └─ Widget_TurretUI       (NOTRE widget)
```

- `mInteractObject` (hérité de `FGInteractWidget`) = l'objet visé par le joueur. C'est un `Object`
  générique ; on le **caste** vers notre buildable pour lire ses champs.
- Doc officielle correspondante :
  [SimpleInteraction.md](sml-dev-docs/pages/BeginnersGuide/SimpleMod/machines/SimpleInteraction.md).
- On branche l'UI sur le bâtiment via `Is Useable = ✅` + `Interact Widget Class = Widget_TurretUI`
  (Class Defaults du BP_Turret).
- Pour capter clavier + souris : `Block Movement = ✅` et `Block Mouse Look = ✅` (Class Defaults du
  widget). **Sans ça, le prompt du monde (« Appuyez sur F/E… ») reste affiché et la modale ne capture
  rien** — c'est un des symptômes qu'on a vus.

---

## 2. Le cadre fenêtre — `Widget_Window_DarkMode`

- Fournit le look « fenêtre grise Satisfactory » (bordure, barre de titre, bouton ✕).
- `mTitleText` (Details) = le titre affiché.
- Slot nommé **Window Body** = là où on met notre contenu.
- Bouton ✕ : pour fermer toute la modale (pas juste la fenêtre), binder `OnEscapePressed` du widget
  d'interaction sur l'évènement `OnClose` du WindowDark.
- **Voile gris dans l'éditeur** (masque le preview) : ouvrir `Widget_Window_DarkMode`, sélectionner
  `mLoadingBg`, mettre **Render Opacity = 0**. N'affecte pas le jeu. (Alternative propre : le faire en
  `Pre Construct` via `Set Render Opacity`, cf. doc officielle.)

---

## 3. Anatomie du vrai `Widget_Storage` (référence disséquée)

C'est le modèle à copier pour « ressembler à une machine ». Observé dans l'éditeur (Content Browser →
`FactoryGame Content/…/InGame/`, *Show Engine/Plugin Content* activé).

### 3.1 Hiérarchie (Designer)

```
[Widget_Storage]
└─ WidgetWindowDarkMode
   └─ WindowBody  ─────────────────────► ne contient PAS des boîtes brutes, mais UN panneau :
      └─ StoragePanel                     (un widget conteneur dédié)
         ├─ mBG                           ← IMAGE de fond du panneau (le "corps" de la fenêtre)
         ├─ mInventoryVertBox             ← Vertical Box : la colonne principale
         │  ├─ InventoryScrollbox         ← ScrollBox (défilement si beaucoup de slots)
         │  │  └─ mScrollableContent
         │  │     └─ mInventory           ← ⭐ LE Widget_Inventory (la grille de slots)
         │  └─ mSortbuttonHbox            ← Horizontal Box : bouton de tri
         │     └─ mSortButton
         │        ├─ mLeftSlot
         │        └─ [SortButtonBackground]
         ├─ mGrabAllButton
         ├─ [TakeAllLabel]
         ├─ mDumpAllButton
         ├─ [StoreAllLabel]
         ├─ mTakeAllButtonHint  (mRightSlot / mLeftSlot)     ← rappels de touche
         ├─ mStoreAllButtonHint (mRightSlot / mLeftSlot)
         └─ [HighlightBorder]
   InventorySlot                          ← au niveau racine, hors fenêtre (template de slot)
```

**Leçons de layout (la cause du panneau écrasé chez nous) :**

1. Le Window Body ne reçoit **pas** un Vertical Box nu : il reçoit un **panneau avec un fond
   (`mBG`)**. C'est ce fond qui donne le corps de la fenêtre et une **taille** au contenu. Sans un
   élément qui impose une taille, notre Vertical Box s'écrasait à sa hauteur minimale et remontait sur
   le titre.
2. La grille `mInventory` est encadrée : **ScrollBox → dans un Vertical Box → dans le panneau**. Elle
   n'est jamais posée « à nu » dans le Window Body.
3. Les libellés et boutons sont des enfants du **même panneau**, positionnés autour de la grille.

### 3.2 Graphe (Event Graph)

```
Event Pre Construct ──► Parent: Pre Construct        (garde "Is Design Time")
Event Construct     ──► Parent: Construct
Event Init          ──► Parent: Init                 ⭐ ICI se fait l'alimentation de l'inventaire
Event Destruct      ──► Parent: Destruct
CustomEvent DumpAllToStorage
CustomEvent GrabAllFromStorage
```

**⭐ Découverte capitale.** Le graphe de `Widget_Storage` **n'alimente PAS `mInventory` lui-même**.
Il n'y a aucun `mInventory → Init(...)` visible. Tout passe par **`Event Init → Parent: Init`** : c'est
la **classe parente** de `Widget_Storage` (probablement C++) qui :

- caste `mInteractObject` en storage,
- récupère son `FGInventoryComponent`,
- le passe à `mInventory`.

**Conséquence directe pour nous.** Nos recettes appelaient un `Init(Component, …)` à la main sur
`Widget_Inventory` dans `Event Construct` — une fonction **devinée**, appelée **au mauvais moment**
(Construct, pas Init). C'est pour ça que la grille rendait un slot placeholder magenta au lieu du
contenu. Il faut soit trouver la **vraie** fonction publique de `Widget_Inventory` qui reçoit un
inventaire, soit reproduire le mécanisme du parent. → voir §5 « Ce qu'il reste à confirmer ».

---

## 4. Transposition pour la tourelle (ce qu'on sait déjà)

Le C++ (`AHP_BuildableTurret`) expose déjà tout le nécessaire, lisible en Blueprint :

| Donnée UI            | Source C++                                             |
|----------------------|-------------------------------------------------------|
| Slot munitions       | `AmmoInventory` (`FGInventoryComponent`, 1 slot)      |
| Slot douilles        | `CasingInventory` (`FGInventoryComponent`, 1 slot)    |
| Compte munitions     | `GetAmmoCount()`                                       |
| Compte douilles      | `GetCasingCount()`                                     |
| Barre de recharge    | `GetReloadFraction()` (0→1)                            |
| État électrique      | `IsPowered()`                                          |
| Bouton On/Off        | `Set/Is Production Paused` (hérités, BlueprintCallable)|

**Différence avec le coffre :** on a **2 inventaires d'1 slot** (entrée/sortie), pas une grande grille.
Donc pas besoin de ScrollBox ni des boutons Grab/Dump/Sort. On garde du layout de `Widget_Storage`
uniquement : **un panneau avec fond (`mBG`) qui impose une taille**, et **les grilles encadrées, jamais
à nu**. Look visé : bande horizontale *slot entrée · infos centre (barre + compteurs) · slot sortie*,
énergie + On/Off en bas.

### Pièges confirmés par le screenshot (à corriger dans la recette finale)

- **Fenêtre sans taille** → contenu écrasé qui chevauche le titre. Fix : un conteneur qui impose une
  taille (à l'image de `mBG` + panneau chez le jeu ; ou un **Size Box** de largeur fixe).
- **Texte central « Bloc de texte »** = Text Block non bindé.
- **Slots magenta ✕ des DEUX côtés + « 215 » identique** alors que « Douilles : 0 » → les deux grilles
  sont vraisemblablement `Init` sur le **même** inventaire (copier-coller `AmmoInventory`), et l'`Init`
  deviné ne peuple pas la grille.
- **Prompt « Appuyez sur F » encore visible** → `Block Movement` / `Block Mouse Look` non cochés.

---

## 5. Ce qu'il reste à confirmer dans l'éditeur

Pour écrire la recette finale sans deviner, il manque **deux inspections** (rien à modifier) :

1. **Parent class de `Widget_Storage`** — coin haut-droit du Graph / Class Settings : « Parent
   class : ___ ». Dit où vit le `Init` qui alimente l'inventaire (probablement un widget C++ type
   `FGStorage…`).
2. **`Widget_Inventory` lui-même** — l'ouvrir et noter :
   - sa **Parent class** ;
   - toute **fonction publique** qui reçoit un `FGInventoryComponent` (le vrai point d'entrée : `Init`,
     `SetInventory`, `CreateInventory`… + l'ordre de ses paramètres) ;
   - comment il décide du **nombre de colonnes / de sa taille** (pour caler nos slots d'1 case).

Avec ça, la recette finale devient mécanique : reproduire le panneau (fond + tailles) + appeler la
bonne fonction d'init au bon endroit, sur `AmmoInventory` d'un côté et `CasingInventory` de l'autre.
