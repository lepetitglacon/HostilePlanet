# Recette — la coquille `Equip_HP_RepairTool` (rendre l'outil visible en main)

But : donner un **corps visible** à l'outil de réparation (#45). Le C++ (`AHP_RepairTool`) garde
toute la logique — visée, coût en kits, réparation, RPC serveur. Le Blueprint ne porte que le
**visuel** : le mesh, le socket où il s'accroche à la main, et les matériaux première personne.
Recette clic par clic — aucune connaissance d'UE5 supposée.

> **Pourquoi un Blueprint ici, alors qu'on écrit tout en C++ ?** Parce que `AFGEquipment`, la classe
> de base du jeu, **ne contient aucun mesh** : chaque équipement de Satisfactory est un Blueprint
> (`Equip_Chainsaw`, `Equip_PortableMinerDispenser`…). Deux réglages indispensables ne vivent nulle
> part ailleurs que dans l'éditeur :
>
> 1. **`mAttachSocket`** — le nom du socket, sur le squelette du personnage, où l'objet s'accroche.
>    Ce nom est dans un asset de squelette ; il n'apparaît dans aucun header.
> 2. **la table `Component Name → First Person Materials`** — sans elle, un mesh n'est pas rendu
>    correctement dans la vue première personne (cf.
>    [PaniniProjection.md](sml-dev-docs/pages/Modeling/PaniniProjection.md)).
>
> C'est exactement le piège de la tourelle invisible : se contorsionner en C++ pour éviter un
> Blueprint que le jeu lui-même utilise partout.

> **Ce que le BP ne fait PAS.** Il ne décide d'aucun comportement : ni portée, ni prix, ni ce qui est
> réparable. Tout ça reste dans `AHP_RepairTool` et se change par un simple Ship.

---

## Le contrat, en une table

| Le BP fournit | Le C++ attend |
|---|---|
| le mesh posé sur le composant hérité **`ToolMesh`** (taille et orientation réglées à l'œil) | rien — il ne lit pas le mesh, il s'en sert juste pour exister |
| **Attach Socket** = le socket de main du personnage | l'acteur s'y accroche automatiquement à l'équipement |
| une entrée **`ToolMesh` → matériau 1P** dans la table des matériaux première personne | le rendu en vue subjective |

Le C++ crée déjà le composant `ToolMesh` et y met la clé à molette vanilla. **Le BP ne crée aucun
composant : il configure celui dont il hérite.** C'est important — la table des matériaux est indexée
par *nom de composant*, et ce nom doit rester `ToolMesh`.

---

## Prérequis (une fois)

1. Le C++ à jour compilé **pour l'éditeur** : Worktree Manager (http://localhost:7799), ligne
   `integrity-v03`, bouton **Build**, éditeur fermé. Attendre « éditeur à jour ».
2. Ouvrir l'éditeur Unreal : bouton **Ouvrir l'éditeur** (ou `run-editor.sh`).
3. En bas de l'écran, la fenêtre **Content Browser**. Cliquer **Settings** (roue dentée, coin
   haut-droit du Content Browser) → cocher **Show Plugin Content** et **Show Engine Content**, sinon
   ni le dossier du mod ni le contenu du jeu n'apparaissent.

---

## Étape 1 — Relever les réglages sur un équipement vanilla

On ne devine pas le nom du socket : on le lit sur un équipement du jeu qui marche.

1. Dans la barre de recherche du **Content Browser**, taper `Equip_Chainsaw`.
   L'asset est à `Content/FactoryGame/Equipment/Chainsaw/Equip_Chainsaw`.
2. **Double-cliquer** dessus. Une fenêtre de Blueprint s'ouvre.
3. Dans la barre d'outils du haut, cliquer **Class Defaults**.
4. Le panneau **Details** (à droite) affiche les propriétés. Dans sa barre de recherche, taper
   `Attach`.
   **À relever n°1** : la valeur du champ **Attach Socket**. Noter le texte exact, majuscules
   comprises.
5. Vider la recherche, taper `First Person`.
   **À relever n°2** : le contenu de **Component Name To First Person Materials**. Déplier l'entrée :
   noter le **nom du composant** (clé) et le **matériau** listé dessous (son nom complet).
6. Fermer la fenêtre **sans rien sauvegarder**. Si l'éditeur propose *Save selected assets*, répondre
   **non** — c'est un asset du jeu, on le lit, on ne le touche pas.

**Résultat attendu** : deux informations écrites quelque part — un nom de socket, et un nom de
matériau première personne.

> 💡 Si **Component Name To First Person Materials** est vide sur la tronçonneuse, essayer
> `Equip_PortableMinerDispenser` ou `BP_ResourceScanner` : tous les équipements n'utilisent pas le
> même mécanisme, et il en faut un qui le renseigne.

---

## Étape 2 — Créer la coquille

1. Dans le **Content Browser**, panneau de gauche, ouvrir le dossier du mod : **HostilePlanet
   Content** (c'est le dossier racine `/HostilePlanet`).
2. Clic droit dans la zone de droite (vide) → **New Folder**. La nommer exactement **`Equipment`**.
3. Double-cliquer pour entrer dedans.
4. Clic droit dans la zone vide → **Blueprint Class**.
5. Dans la fenêtre qui s'ouvre, ignorer les classes courantes proposées : cliquer **All Classes** en
   bas, puis taper `HP_RepairTool` dans la recherche.
6. Sélectionner **HP_RepairTool** et cliquer **Select**.
7. Nommer l'asset exactement **`Equip_HP_RepairTool`** — pas d'autre nom, le C++ le cherche à ce
   chemin précis (`/HostilePlanet/Equipment/Equip_HP_RepairTool`).

**Résultat attendu** : un nouvel asset bleu `Equip_HP_RepairTool` dans
`HostilePlanet Content/Equipment`.

---

## Étape 3 — Régler le mesh hérité

1. **Double-cliquer** sur `Equip_HP_RepairTool` pour l'ouvrir.
2. Panneau **Components**, en haut à gauche : une entrée **ToolMesh** apparaît, écrite en italique ou
   suivie de *(Inherited)*. C'est le composant créé par le C++.
   **Si `ToolMesh` n'apparaît pas** : le C++ compilé pour l'éditeur n'est pas à jour → refaire le
   Build du prérequis 1, éditeur fermé.
3. Cliquer **ToolMesh**. Le panneau **Details** (à droite) montre ses propriétés.
4. Section **Static Mesh** : le champ doit déjà contenir `SM_Trinket_Wrench_01`. S'il est vide,
   cliquer la flèche du menu déroulant et le chercher par son nom.
5. Section **Transform** : c'est ici qu'on cale l'objet dans la main. Valeurs de départ —
   **Scale** `4.0 / 4.0 / 4.0`, **Location** et **Rotation** à zéro. On les corrigera après le
   premier essai en jeu ; il n'y a pas de valeur juste connue d'avance.

**Résultat attendu** : dans le **Viewport** (onglet du milieu), la clé à molette est visible.

---

## Étape 4 — Poser le socket d'attache

1. Dans la barre d'outils du haut, cliquer **Class Defaults**.
2. Dans la recherche du panneau **Details**, taper `Attach`.
3. Dans le champ **Attach Socket**, saisir **le nom relevé à l'étape 1**, à l'identique.

**Résultat attendu** : le champ n'est plus vide. Rien ne change visuellement dans l'éditeur — c'est
en jeu que ça se voit.

---

## Étape 5 — Déclarer le matériau première personne

1. Toujours dans **Class Defaults**, chercher `First Person` dans le panneau **Details**.
2. À côté de **Component Name To First Person Materials**, cliquer le **`+`** pour ajouter une
   entrée.
3. Dans la case de gauche (la clé), saisir exactement **`ToolMesh`**.
4. Déplier l'entrée, cliquer le **`+`** de son tableau **First Person Materials**, et choisir dans le
   menu déroulant le matériau relevé à l'étape 1.

**Résultat attendu** : une ligne `ToolMesh` → un matériau.

> 💡 Si aucun matériau 1P n'a pu être relevé à l'étape 1, sauter cette étape et tester quand même :
> l'outil sera peut-être visible mais se décalera quand tu changeras le FOV dans les options. C'est
> le symptôme décrit par la doc Panini, et c'est réparable après coup.

---

## Étape 6 — Sauvegarder et voir en jeu

1. Dans la fenêtre du Blueprint, cliquer **Compile** (barre d'outils du haut), puis **Save**.
2. Fermer l'éditeur Unreal.
3. Shipper : `./alpakit.sh` depuis le worktree, jeu fermé.
4. En jeu : `/repair kit 20`, fabriquer l'outil à un atelier d'équipement, l'équiper.

**Résultat attendu** : la clé apparaît dans la main. Clic gauche sur un bâtiment abîmé à moins de
6 m → il repasse à 100 % et les kits descendent.

---

## Si ça ne marche pas

- **Toujours les mains vides** → le descripteur n'a pas trouvé la coquille. Le chemin doit être
  exactement `/HostilePlanet/Equipment/Equip_HP_RepairTool`. Vérifier le nom du dossier et de
  l'asset, puis re-shipper (le chemin est résolu au démarrage, pas à l'équipement).
- **L'outil apparaît mais flotte à côté de la main, ou dans le sol** → le socket est le bon, le
  Transform ne l'est pas. Corriger Location/Rotation à l'étape 3, Compile, Save, re-ship.
- **L'outil apparaît mais traverse tout / bouge quand on change le FOV** → l'étape 5 manque ou pointe
  un matériau sans Panini.
- **L'outil est visible pour les autres joueurs mais pas pour toi** (ou l'inverse) → c'est la
  distinction première/troisième personne : l'étape 5 ne concerne que la vue subjective.

---

## Journal

- 2026-08-08 — création, après constat en jeu : l'outil s'équipe et fonctionne, mais les mains
  restent vides. Cause : `AFGEquipment` ne fournit aucun mesh et deux réglages n'existent que dans
  l'éditeur.
