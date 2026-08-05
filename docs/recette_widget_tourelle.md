# Recette — interface (widget) de la tourelle

But : une fenêtre qui s'ouvre en appuyant sur **E** sur la tourelle, et qui affiche son contenu.
Basé sur le doc officiel `sml-dev-docs/pages/BeginnersGuide/SimpleMod/machines/SimpleInteraction.md`.

On le fait en **2 paliers** (les cheats d'abord) :
- **Palier 1** (cette recette) : la fenêtre s'ouvre et **affiche** munitions / douilles / état électrique, en direct.
- **Palier 2** (plus tard, itératif) : les vrais **slots drag & drop** comme un coffre. Le widget de
  grille du jeu n'est pas documenté et se règle en itérant dans l'éditeur — on s'y attaque quand le
  palier 1 marche.

Le C++ fournit déjà tout ce qu'il faut (lisible en Blueprint depuis la tourelle) :
`GetAmmoCount()`, `GetCasingCount()`, `IsPowered()`.

---

## Prérequis

Le C++ à jour compilé pour l'éditeur (Manager → **Build**), puis éditeur ouvert.

---

## Étape 1 — Créer le widget

1. Content Browser → dossier `HostilePlanet Content/Buildables/Turret/` → clic droit → **Blueprint Class**.
2. « Pick Parent Class » → **All Classes** → cherche **Widget_UseableBase** → Select. (C'est la base
   des UI d'interaction de machine ; elle hérite de `FGInteractWidget`.)
3. Nomme-le `Widget_TurretUI`. Double-clique pour l'ouvrir (onglet **Designer**).

---

## Étape 2 — Le cadre fenêtre (look Satisfactory)

1. Dans le panneau **Palette** (gauche), cherche **Widget_Window_DarkMode**. Glisse-le sur le Canvas
   au centre. (C'est la fenêtre grise du jeu.)
2. Sélectionne-le → panneau **Details** (droite) → champ **mTitleText** → écris `Tourelle de defense`.
3. Dans la **Hierarchy** (haut-gauche), le `Widget_Window_DarkMode` a un slot nommé **Window Body** :
   c'est là qu'on met notre contenu.

> ℹ️ Si tout est masqué par un voile gris dans l'éditeur, c'est normal (voir la section « UI is hidden »
> du doc officiel : ouvrir `Widget_Window_DarkMode`, mettre `mLoadingBg > Render Opacity` à 0). Ça
> n'affecte pas le jeu.

---

## Étape 3 — Les textes

1. Palette → glisse un **Vertical Box** dans le **Window Body**.
2. Dedans, glisse **3 Text Block** (l'un sous l'autre). Renomme-les `Txt_Ammo`, `Txt_Casings`, `Txt_Power`.

---

## Étape 4 — Récupérer la tourelle (cast)

1. Onglet **Graph** (haut-droit).
2. Le nœud **Event Construct** existe déjà (sinon clic droit → Add Event → Construct).
3. Depuis **Event Construct** : tire un fil → **Cast to BP_Turret**.
   - En entrée **Object** du cast : clic droit → **Get M Interact Object** (le champ hérité qui contient
     l'objet visé — ici notre tourelle).
4. Depuis la sortie **As BP Turret** du cast : **Promote to variable**, nomme-la `Turret`. (On la
   réutilisera dans les bindings.)

> C'est exactement ce que dit le doc : `mInteractObject` est l'objet interagi, on le caste vers notre
> buildable pour lire ses champs.

---

## Étape 5 — Lier les textes (bindings live)

L'info vient de la variable **`Turret`** (le cast fait à l'étape 4) : dans chaque fonction de binding
on récupère `Turret`, on appelle le getter dessus, et comme un binding de texte doit renvoyer du
**Text**, on passe par un nœud **Format Text** (qui convertit le nombre en texte).

### Détail complet pour `Txt_Ammo` (répète pour les 2 autres)

1. Designer → clique `Txt_Ammo` → Details → section **Content** → champ **Text** → **Bind** →
   **Create Binding**. Ça crée une fonction et t'emmène dans le Graph : tu vois un **Return Node**
   avec une sortie **Return Value** de type **Text** (rose).
2. Panneau **My Blueprint** (gauche) → **Variables** → glisse **`Turret`** dans le graphe → **Get Turret**.
3. Tire un fil depuis la sortie de `Turret` → cherche **Get Ammo Count** → clique. Il sort un **entier**.
4. Clic droit dans le vide → **Format Text**. Dans son champ **Format**, tape `Munitions : {n}` → un
   pin **n** apparaît.
5. Relie **Ammo Count (entier)** → pin **n** : UE insère tout seul une conversion entier→texte (nœud gris).
6. Relie la sortie **Result (Text)** du Format Text → **Return Value** du Return Node. **Compile**.

### Les deux autres
- **Txt_Casings** : `Get Turret` → **Get Casing Count** → Format Text `Douilles : {n}` → Return.
- **Txt_Power** : `Get Turret` → **Is Powered** (booléen) → nœud **Select** (cherche « Select ») :
  brancher le booléen sur l'index, **True = "En ligne"**, **False = "HORS TENSION"** → Return Value.

> **Si tu vois "Accessed None" ou toujours 0** : le binding tourne avant que `Turret` soit rempli.
> Repli robuste — fais le cast DANS la fonction de binding au lieu d'utiliser la variable :
> **Get M Interact Object** → **Cast to BP_Turret** → **Get Ammo Count** (au lieu du `Get Turret`).
> Autre repli du doc officiel : appeler `SetText(...)` sur **Event Tick** avec la même valeur.

---

## Étape 6 — Capter les entrées + rendre interactif

1. Dans `Widget_TurretUI` → **Class Settings / Class Defaults** (bouton en haut) :
   - **Block Movement** = ✅ (le widget capte les touches, ex. Échap pour fermer).
   - **Block Mouse Look** = ✅ (affiche le curseur, réagit aux clics).
2. Ouvre **BP_Turret** → **Class Defaults** :
   - **Is Useable** = ✅
   - **Interact Widget Class** = `Widget_TurretUI`.
3. **Compile + Save** les deux Blueprints.

---

## Étape 7 — Test

Ferme l'éditeur → Manager **Ship** → jeu. Vise la tourelle, appuie **E** : la fenêtre s'ouvre et
affiche munitions / douilles / état. Charge avec `/turret ammo 100`, ou branche un tapis de cartouches,
et regarde les compteurs bouger. Branche/débranche l'électricité → l'état passe « En ligne » / « HORS TENSION »
et le tir s'arrête sans courant.

---

## Palier 2 — slots drag & drop (comme un coffre)

On réutilise le widget-grille d'inventaire du jeu **`Widget_Inventory`**. Les deux inventaires sont déjà
exposés sur la tourelle : `AmmoInventory` (entrée) et `CasingInventory` (sortie), BlueprintReadOnly.

> ⚠️ Partie non documentée : il faut **trouver la fonction** de `Widget_Inventory` qui reçoit un
> inventaire. C'est l'étape 2 ci-dessous. Une fois ce nom connu, le reste est mécanique.

### Étape 1 — Poser les grilles

1. Ouvre `Widget_TurretUI` (Designer). Dans le **Window Body** (ton Vertical Box), ajoute 2 labels
   Text « Munitions » et « Douilles », et sous chacun glisse un **Widget_Inventory** (Palette →
   cherche `Widget_Inventory`). Renomme-les `Inv_Ammo` et `Inv_Casings`.
2. Coche pour chacun **Is Variable** (case en haut du panneau Details, à côté du nom) — sinon tu ne
   pourras pas le référencer dans le Graph.

### Étape 2 — Trouver comment on lui passe un inventaire (inspection)

1. Content Browser → `FactoryGame Content/Interface/UI/InGame/` → double-clique **Widget_Inventory**.
2. Onglet **Graph** → panneau **My Blueprint** (gauche). Repère, et **note-moi** :
   - la **Parent Class** (en haut à droite, « Parent class: … ») ;
   - dans **Functions** et **Variables**, tout ce qui contient *Inventory* / *Create* / *Set* / *Init*
     (ex. une fonction `CreateInventory`, `SetInventoryComponent`, ou une variable de type
     `FGInventoryComponent`).
3. Ferme **sans rien modifier**. Donne-moi ces noms → je te donne le câblage exact de l'étape 3.

### Étape 3 — Câbler (une fois le nom connu)

Dans `Widget_TurretUI`, onglet Graph, sur **Event Construct** (après ton `Cast to BP_Turret`) :
- `Get Inv_Ammo` → appelle la fonction trouvée (ex. `Create Inventory`) → en paramètre inventaire,
  branche `Turret → Ammo Inventory`.
- `Get Inv_Casings` → même fonction → `Turret → Casing Inventory`.

Compile + Save → Ship. Tu dois voir deux grilles remplies, manipulables au drag & drop.

> Si `Widget_Inventory` n'expose **aucune** fonction publique d'init (tout est privé/auto sur
> l'inventaire du joueur), on bascule sur le plan B : construire une petite grille avec le slot
> unitaire du jeu (`Widget_InventorySlot` + `Widget_InventorySlot_DropArea`) — je te ferai la recette
> à partir de ce que tu auras vu.
