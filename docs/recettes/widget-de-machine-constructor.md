# Recette — UI de la tourelle façon **Constructor**

But : reproduire le **look du constructor** (slot d'entrée, slot de sortie, barre centrale, énergie,
bouton On/Off) pour la tourelle, sans dessiner les slots à la main — on réutilise les **briques du
jeu**. Recette clic par clic, zéro connaissance d'UE5 supposée.

> **Pourquoi pas le vrai `Widget_Manufacturing` ?** Ce widget du jeu ne marche que sur un
> `AFGBuildableManufacturer` : son graphe caste l'objet interagi en *Manufacturer* (recette,
> progression). Notre tourelle est une `AFGBuildableFactory` (pas de recette : elle consomme au tir,
> pas sur un cycle de craft). On **copie donc son look** dans un widget custom, en réutilisant ses
> sous-widgets (`Widget_ManufacturingIOSlot`).

> **Le C++ fournit déjà tout** (lisible en Blueprint depuis la tourelle) :
> `AmmoInventory`, `CasingInventory` (les inventaires pour les slots), `GetAmmoCount()`,
> `GetCasingCount()`, `IsPowered()`, `GetReloadFraction()` (0→1, la barre), et `SetIsProductionPaused()`
> / `IsProductionPaused()` (hérités — le bouton On/Off).

---

## Prérequis

1. C++ à jour **compilé pour l'éditeur** : Worktree Manager (http://localhost:7799), worktree
   `turrets`, bouton **Build** (éditeur fermé). Attendre « éditeur à jour ».
2. Ouvrir l'éditeur Unreal (**Ouvrir l'éditeur**).
3. Content Browser → **Settings** (coin haut-droit) → activer **Show Plugin Content** et
   **Show Engine Content**.

---

## Étape 0 — Le bon bloc de slot : `Widget_Inventory` (grille du coffre)

⚠️ **Ne pas utiliser `Widget_ManufacturingIOSlot`** : c'est un slot d'affichage de *coût de recette*
(sa fonction `SetupInventory(isOutput)` lit une recette, pas ton inventaire — aucun pin inventaire).

Le bon bloc, c'est la grille du **coffre** : **`Widget_Inventory`**. `Widget_Storage` (l'UI du coffre)
caste l'objet en storage, récupère son inventaire et le passe à une grille `Widget_Inventory` via sa
fonction **`Init`**. On copie exactement ça. `Init` prend :

- **Component** (`FGInventoryComponent`) ← notre inventaire,
- **bAllowDeletion** (bool) → **false** (pas de suppression d'items),
- (colonnes / verrou éventuels : valeurs par défaut).

---

## Étape 1 — Créer le widget

1. Content Browser → dossier `HostilePlanet Content/Buildables/Turret/` → clic droit → **Blueprint Class**.
2. « Pick Parent Class » → **All Classes** → cherche **Widget_UseableBase** → **Select**.
   (Base des UI d'interaction de machine ; hérite de `FGInteractWidget`.)
3. Nomme-le **`Widget_TurretUI`**. Double-clique pour l'ouvrir (onglet **Designer**).

---

## Étape 2 — Le cadre fenêtre (look Satisfactory)

1. Panneau **Palette** (gauche) → cherche **Widget_Window_DarkMode** → glisse-le sur le Canvas.
2. Sélectionne-le → **Details** (droite) → champ **mTitleText** → écris `Tourelle`.
3. Dans la **Hierarchy** (haut-gauche), il a un slot **Window Body** : c'est là qu'on met le contenu.

> ℹ️ Voile gris qui masque tout dans l'éditeur ? Normal. Ouvre `Widget_Window_DarkMode`, sélectionne
> `mLoadingBg`, mets **Render Opacity = 0** (ça n'affecte pas le jeu). Cf. recette précédente.

---

## Étape 3 — La disposition « constructor » (3 colonnes + bas)

On imite la structure : **entrée à gauche · centre · sortie à droite**, puis **énergie + On/Off** en bas.

1. Dans le **Window Body**, glisse un **Vertical Box** (ce sera tout le contenu). Renomme-le `Root_VBox`.
2. Dans `Root_VBox`, glisse un **Horizontal Box**. Renomme-le `Row_Main`. (La rangée slots + centre.)
3. Dans `Row_Main`, glisse **3 Vertical Box** côte à côte : `Col_Input`, `Col_Center`, `Col_Output`.
4. Sous `Row_Main` (toujours dans `Root_VBox`), glisse un **Vertical Box** `Col_Bottom` (énergie + bouton).

---

## Étape 4 — Le centre : barre de recharge + libellés

1. Dans `Col_Input` : glisse un **Text Block**, texte `Munitions`. (Titre de colonne.)
2. Dans `Col_Output` : glisse un **Text Block**, texte `Douilles`.
3. Dans `Col_Center` :
   - un **Text Block** `Txt_Ammo` (comptes munitions),
   - une **Progress Bar** → renomme **`Bar_Reload`** (la barre de recharge),
   - un **Text Block** `Txt_Casings` (comptes douilles).

---

## Étape 5 — Poser les grilles d'inventaire (les vraies briques du jeu)

1. Palette → cherche **`Widget_Inventory`** (celui **sans** « Slot »).
2. Glisse-en un dans `Col_Input`, sous le titre. Renomme-le **`Slot_Ammo`**.
3. Glisse-en un dans `Col_Output`, sous le titre. Renomme-le **`Slot_Casings`**.
4. Pour **chacun**, en haut du panneau **Details**, coche **Is Variable** (sinon inaccessible au Graph).

---

## Étape 6 — Récupérer la tourelle (cast, une fois)

1. Onglet **Graph** (haut-droit).
2. Sur **Event Construct** (sinon clic droit → Add Event → Construct) : tire un fil → **Cast to
   BP_Turret** (ou `AHP_BuildableTurret` si tu n'as pas encore de coquille BP).
   - Entrée **Object** du cast : clic droit → **Get M Interact Object**.
3. Sortie **As BP Turret** → **Promote to variable** → nomme-la **`Turret`**.

---

## Étape 7 — Alimenter les slots (au Construct, après le cast)

Toujours dans **Event Construct**, à la suite du `SET Turret` :

1. **Get `Slot_Ammo`** → tire un fil → **Init** (fonction de `Widget_Inventory`, cf. étape 0).
   - **Component** ← `Turret` → **Get Ammo Inventory** (`Turret.AmmoInventory`).
   - **bAllowDeletion** ← décoché (false).
2. **Get `Slot_Casings`** → **Init**.
   - **Component** ← `Turret` → **Get Casing Inventory** (`Turret.CasingInventory`).
   - **bAllowDeletion** ← décoché (false).
3. Chaîne l'exécution : `SET Turret` → `Init (Ammo)` → `Init (Casings)`. **Compile**.

> Si `Init` montre d'autres pins (ex. `Max Columns`, `Is Locked`), laisse-les par défaut : seul
> **Component** est indispensable.

> Les deux inventaires sont exposés `BlueprintReadOnly` sur la tourelle (`AmmoInventory`,
> `CasingInventory`), verrouillés chacun sur un item au BeginPlay. Les slots gèrent le drag & drop réel,
> exactement comme un constructor : tu poses des munitions à la main, tu prends les douilles, ou tu
> branches un tapis (les connecteurs `Input0`/`Output0` pointent sur ces mêmes inventaires).

---

## Étape 8 — Lier la barre de recharge et les textes (bindings)

### `Bar_Reload` (barre centrale)
1. Designer → clique `Bar_Reload` → Details → section **Progress** → champ **Percent** → **Bind** →
   **Create Binding**. Le Return Node sort un **float**.
2. **Get `Turret`** → **Get Reload Fraction** → relie sa sortie au **Return Value**. **Compile**.
   (0 = vient de tirer, 1 = prêt. La barre se remplit sur `FireInterval`.)

### `Txt_Ammo` et `Txt_Casings`
1. `Txt_Ammo` → Details → **Text** → **Bind** → **Create Binding**.
2. **Get `Turret`** → **Get Ammo Count** → **Format Text** `Munitions : {n}` → **Return Value**.
3. Idem `Txt_Casings` : **Get Casing Count** → **Format Text** `Douilles : {n}` → Return.

> **Si « Accessed None » / toujours 0** : le binding tourne avant que `Turret` soit rempli. Repli du
> doc officiel : dans la fonction de binding, refais **Get M Interact Object → Cast to BP_Turret →
> Get…** au lieu d'utiliser la variable `Turret`.

---

## Étape 9 — Le bas : énergie + bouton On/Off

### Ligne énergie
1. Dans `Col_Bottom` : glisse un **Text Block** `Txt_Power`.
2. Bind son **Text** → **Get `Turret`** → **Is Powered** (booléen) → nœud **Select** :
   **True = "En ligne"**, **False = "HORS TENSION"** → Return.

### Bouton On/Off
1. Dans `Col_Bottom` : glisse un **Button** `Btn_Power`, avec un **Text Block** dedans (`Marche/Arrêt`).
2. Sélectionne `Btn_Power` → Details (bas) → événement **On Clicked** → **+**. Ça t'emmène au Graph.
3. Dans l'événement **On Clicked** :
   - **Get `Turret`** → **Is Production Paused** (booléen).
   - Tire-le dans un nœud **NOT** (booléen inversé).
   - **Get `Turret`** → **Set Is Production Paused**, et branche le **NOT** sur son entrée.
   - (Résultat : chaque clic bascule pause ↔ marche.) **Compile**.

> `Set/Is Production Paused` sont hérités de `AFGBuildableFactory` et `BlueprintCallable`. Notre C++
> gate le tir sur `IsProductionPaused()` → en pause, la tourelle ne tire plus (et ne consomme plus).

---

## Étape 10 — Rendre le widget interactif

1. `Widget_TurretUI` → bouton **Class Defaults** (haut) :
   - **Block Movement** = ✅ (capte les touches, ex. Échap).
   - **Block Mouse Look** = ✅ (affiche le curseur, réagit aux clics).
2. **Compile + Save**.

---

## Étape 11 — Brancher l'UI sur la **classe de base** (toutes les tourelles d'un coup)

On pose le widget sur la base, pas sur une variante : toutes les coquilles enfants en hériteront.

1. Ouvre **`BP_Turret`** (ta coquille) → **Class Defaults**.
   - **Is Useable** = ✅
   - **Interact Widget Class** = `Widget_TurretUI`.
2. **Compile + Save**.

> Toute future variante `BP_Turret_Sniper`, `BP_Turret_Gatling`… héritant de `AHP_BuildableTurret`
> ouvrira **le même** `Widget_TurretUI` sans rien reconfigurer : le widget lit `GetAmmoCount()` etc.
> sur la base, donc il marche pour tous les modèles.

---

## Étape 12 — Test

Ferme l'éditeur → Manager **Ship** → jeu. Vise la tourelle, appuie **E** :

- les deux slots affichent munitions / douilles, manipulables au drag & drop (ou via tapis) ;
- charge avec `/turret ammo 100` et regarde `Munitions` bouger ;
- déclenche un ennemi → la **barre de recharge** pulse à chaque tir, les douilles montent ;
- clique **Marche/Arrêt** → le tir s'arrête/reprend ;
- débranche l'électricité → « HORS TENSION » et le tir cesse.

---

## Ensuite (itérations)

- **Look plus fidèle** : encadrer les slots, régler tailles/paddings, réutiliser les styles du jeu
  (`Widget_Window_DarkMode` fournit déjà le fond). On ajuste dans le Designer.
- **Plus de slots** : `Resize(n)` sur l'inventaire côté C++ + un `Widget_ManufacturingIOSlot` par index.
- **Stats** : si tu veux plus tard afficher cible/kills au centre, `Kills` est déjà exposé sur le
  composant ; on ajoutera un getter relais comme `GetReloadFraction`.
