# Recette — la coquille `Equip_HP_RepairTool` (donner un corps à l'outil)

But : rendre l'outil de réparation (#45) **visible dans la main**. Le C++ (`AHP_RepairTool`) garde
tout le comportement — slot, socket, animation de bras, entrée, visée, coût en kits, réparation. Le
Blueprint n'apporte qu'une chose : **le mesh**, et son entrée dans la table des matériaux première
personne. Recette clic par clic — aucune connaissance d'UE5 supposée.

> **Pourquoi le Blueprint, après avoir essayé le C++ deux fois.** Un `UStaticMeshComponent` créé dans
> le constructeur de l'équipement ne s'affiche **ni en première ni en troisième personne**, et
> n'émet aucun message : l'outil s'équipe, l'icône est là, le clic répare, la main est vide. C'est le
> même mur que la tourelle invisible. Chaque équipement du jeu monte son visuel dans un Blueprint —
> `Equip_Chainsaw` = un root venu du C++, plus un `Chainsaw_skl` **ajouté dans le BP**. On copie
> cette structure au lieu de la contourner.
>
> ⚠️ **Et non, tu ne verras pas la clé dans le viewport.** Tous les assets du jeu présents dans le
> starter project sont des **placeholders** : un cube blanc, sans géométrie. La doc officielle le dit
> — « le contenu de l'asset n'a aucune importance, seuls comptent son nom, son chemin et son type »
> ([ReuseGameFiles.md](sml-dev-docs/pages/ReuseGameFiles.md)). La vraie clé n'existe que dans le jeu
> installé et n'est résolue qu'au lancement. Le viewport ne sert donc **pas** à placer l'objet :
> l'ajustement du Transform se fait en jeu, par essais successifs.

## Ce que le C++ pose déjà (ne pas y retoucher dans le BP)

| Propriété | Valeur | Pourquoi |
|---|---|---|
| `M Equipment Slot` | `Arms` | le slot « tenu en main » (`ES_HANDS` n'existe pas) |
| `M Default Equipment Actions` | `Primary Fire` | sans ça le clic n'arrive jamais jusqu'à l'outil |
| `M Needs Default Equipment Mapping Context` | ✅ | c'est lui qui route l'entrée — **c'est ce qui a fait marcher le clic** |
| `M Attach Socket` | `hand_lSocket` | relevé sur `Equip_Chainsaw` |
| `M Arm Animation` | `AE Resource Collector` | gabarit du pic à roche : outil métallique à une main |

Si l'une de ces valeurs est vide dans ton BP, c'est que le C++ compilé pour l'éditeur n'est pas à
jour → refaire le Build (prérequis 1).

---

## Prérequis (une fois)

1. Build **éditeur** de `integrity-v03` : Worktree Manager (http://localhost:7799), bouton **Build**,
   éditeur fermé. Attendre « éditeur à jour ».
2. Ouvrir l'éditeur : bouton **Ouvrir l'éditeur** (ou `run-editor.sh`).
3. **Content Browser** (en bas) → **Settings** (roue dentée, coin haut-droit) → cocher **Show Plugin
   Content** et **Show Engine Content**, sinon ni le dossier du mod ni le contenu du jeu n'apparaissent.

---

## Étape 1 — Créer la coquille

1. Dans le panneau de gauche du **Content Browser**, ouvrir **HostilePlanet Content** (la racine
   `/HostilePlanet`).
2. Clic droit dans la zone vide de droite → **New Folder**, la nommer exactement **`Equipment`**.
3. Double-cliquer pour entrer dedans.
4. Clic droit dans la zone vide → **Blueprint Class**.
5. Dans la fenêtre, cliquer **All Classes** (en bas), taper `HP_RepairTool`, sélectionner
   **HP_RepairTool**, cliquer **Select**.
6. Nommer l'asset exactement **`Equip_HP_RepairTool`** — le C++ le cherche à ce chemin précis
   (`/HostilePlanet/Equipment/Equip_HP_RepairTool`). Un autre nom = outil toujours invisible.

**Résultat attendu** : un asset bleu `Equip_HP_RepairTool` dans `HostilePlanet Content/Equipment`.

---

## Étape 2 — Ajouter le mesh

1. **Double-cliquer** sur `Equip_HP_RepairTool`.
2. Panneau **Components** (haut à gauche) : il doit contenir **ToolRoot**, suivi de *Edit in C++*.
   C'est le point d'accroche fourni par le C++, et c'est **lui** qui est attaché à `hand_lSocket`.
   **Si tu vois `DefaultSceneRoot` à la place**, le build éditeur date d'avant l'ajout de `ToolRoot` :
   refaire le Build (prérequis 1) et rouvrir. Un `DefaultSceneRoot` est un root improvisé par
   l'éditeur, pas celui que la classe de base manipule.
3. Cliquer **ToolRoot** pour le sélectionner (le nouveau composant deviendra son enfant).
4. Cliquer **+ Add** (en haut du panneau Components), taper `Static Mesh`, choisir **Static Mesh**.
5. Renommer le composant en **`ToolMesh`** (clic droit dessus → **Rename**, ou F2). Retenir ce nom :
   il sert de clé à l'étape 4.
6. Vérifier dans **Components** que `ToolMesh` est bien **décalé sous** `ToolRoot` — donc son enfant.
   S'il est au même niveau, le glisser-déposer sur `ToolRoot`.

**Résultat attendu** :

```
Equip_HP_RepairTool (Self)
└─ ToolRoot                ← Edit in C++
   └─ ToolMesh
```

---

## Étape 3 — Choisir le mesh

1. `ToolMesh` sélectionné, panneau **Details** (à droite), section **Static Mesh** : cliquer le menu
   déroulant et chercher **`SM_Trinket_Wrench_01`** (la seule vraie clé à molette du contenu vanilla,
   dans `Equipment/Trinkets/Trinkets/`).
2. Section **Collision** : mettre **Collision Presets** sur **NoCollision**. Un objet tenu en main ne
   doit rien heurter.
3. Laisser **Transform** entièrement neutre pour ce premier essai : Location et Rotation à zéro,
   **Scale à `1 / 1 / 1`**. On calera à l'étape 6, en jeu.

**Résultat attendu** : le Viewport affiche un **cube blanc**. C'est correct — c'est le placeholder du
starter project, pas la clé (voir l'encadré en tête de recette). Le seul indicateur qui compte ici,
c'est que le champ **Static Mesh** affiche bien `SM_Trinket_Wrench_01`.

---

## Étape 4 — Déclarer le matériau première personne

Sans ça, le mesh peut ne pas apparaître en vue subjective, ou se décaler quand tu changes le FOV dans
les options (c'est la projection Panini, cf.
[PaniniProjection.md](sml-dev-docs/pages/Modeling/PaniniProjection.md)).

1. Barre d'outils du haut → **Class Defaults**.
2. Dans la recherche du panneau **Details**, taper `First Person`.
3. À côté de **M Component Name To First Person Materials**, cliquer **`+`**.
4. Dans la case de gauche (la clé), saisir exactement **`ToolMesh`** — le nom donné à l'étape 2.
5. Déplier l'entrée, cliquer le **`+`** de son tableau **First Person Materials**, et choisir
   **`MI_Rockpick_01_1p`** (le matériau 1P du pic à roche — un outil métallique, même registre que
   notre clé).

**Résultat attendu** : une ligne `ToolMesh` → `MI_Rockpick_01_1p`.

> 💡 Sur la tronçonneuse cette table compte 15 entrées, une par slot de matériau de son mesh. La clé
> n'en a qu'un : **une entrée suffit**.

---

## Étape 5 — Compiler, sauvegarder, voir en jeu

1. **Compile**, puis **Save** (barre d'outils du haut).
2. Fermer l'éditeur Unreal.
3. `./alpakit.sh` depuis le worktree, jeu fermé.
4. En jeu : `/repair kit 20`, fabriquer l'outil à un atelier d'équipement, l'équiper.

**Résultat attendu** : la clé apparaît dans la main gauche. Clic gauche sur un bâtiment abîmé à moins
de 6 m → il repasse à 100 %, les kits descendent.

---

## Étape 6 — Caler la taille et l'orientation (en jeu, par essais)

Le viewport de l'éditeur montrant un cube blanc, c'est le jeu qui sert de référence visuelle. La
boucle : régler le **Transform** de `ToolMesh` (étape 3) → **Compile** → **Save** → Ship → regarder.

Repères pour converger vite :

- La clé est une babiole prévue pour pendre à une ceinture : si elle est **invisible ou minuscule**,
  monter **Scale** par paliers — `4`, puis `10`, puis `20`. Ne pas tâtonner au dixième.
- Si elle est **énorme et masque l'écran**, redescendre de moitié.
- Une fois la taille bonne, corriger **Rotation** pour que le manche pointe vers le bas de l'écran,
  puis **Location** pour la sortir de la paume.

> 💡 Chaque essai coûte un Ship. Autant changer **une seule** des trois valeurs à la fois, en
> commençant par Scale : tant que la taille est fausse, l'orientation ne se juge pas.

---

## Si ça ne marche pas

- **Toujours les mains vides** → le C++ n'a pas trouvé la coquille. Vérifier le chemin exact
  `/HostilePlanet/Equipment/Equip_HP_RepairTool`, puis re-shipper : le chemin est résolu au démarrage
  du mod, pas au moment où tu équipes.
- **Cube blanc dans le viewport de l'éditeur** → normal, c'est le placeholder. Ce n'est un problème
  que si ça se voit **en jeu** : là, ce serait le signe que le chemin du mesh est faux.
- **Rien en jeu alors que le BP est bien nommé** → relire les lignes `[HP][diag]` du log (voir plus
  bas). Elles disent si l'acteur est accroché à quelque chose et où il se trouve.
- **Visible mais mal orienté, minuscule ou dans le sol** → étape 6, en jeu.
- **Visible mais se décale quand tu changes le FOV** → étape 4 manquante ou mauvais matériau.

Le diagnostic temporaire posé dans `AHP_RepairTool::Equip` écrit deux lignes à chaque équipement :

```bash
grep "\[HP\]\[diag\]" "/home/esteban/Games/Heroic/Prefixes/Satisfactory/pfx/drive_c/users/steamuser/AppData/Local/FactoryGame/Saved/Logs/FactoryGame.log"
```

À supprimer (avec la surcharge de `Equip`) une fois l'outil visible.

---

## Journal

- 2026-08-08 — création après trois constats en jeu : l'outil s'équipe, le clic répare
  (`mNeedsDefaultEquipmentMappingContext` était la cause), mais le mesh créé en C++ n'apparaît **ni
  en 1ʳᵉ ni en 3ᵉ personne**. Le mesh est donc retiré du C++ et confié au BP, comme le fait chaque
  équipement du jeu.
