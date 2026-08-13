# Recettes — ce que la doc officielle SML ne dit pas

Ce dossier existe pour une raison précise : la [doc SML](../sml-dev-docs/INDEX.md) couvre le
démarrage et quelques cas d'école, mais **rien** sur les véhicules, les équipements réellement
visibles, les créatures, les matériaux, ou les widgets de machine. Chaque recette ici est **payée en
jeu** — elle décrit ce qui marche, ce qui plante, et le symptôme exact qui trahit chaque piège.

**Public visé : un humain OU un agent qui n'a jamais ouvert ce projet.** On ne suppose rien.

## Je veux…

| … faire ça | Recette | Statut |
|---|---|---|
| **un poste que le joueur occupe** (tourelle habitée, machine qu'on manœuvre) — *il ne se déplace pas* | [poste-de-tir-sans-vehicule.md](poste-de-tir-sans-vehicule.md) | livré #86 |
| **un vrai véhicule** (ça roule) | [vehicule-pilotable.md](vehicule-pilotable.md) | ⚠️ abandonné en C++ pur — lire l'encadré |
| **un objet tenu en main** (arme, outil, gadget) qui soit *visible* | [equipement-tenu-en-main.md](equipement-tenu-en-main.md) | validé #45 |
| **un bâtiment** qui produit / travaille seul | skill `satisfactory-buildable-cpp` | — |
| **habiller un bâtiment C++** de meshes et de pièces mobiles | [coquille-blueprint-d-un-buildable.md](coquille-blueprint-d-un-buildable.md) | validé (tourelle) |
| **une créature** custom | [creature-custom.md](creature-custom.md) + [reference-hierarchie-des-creatures.md](reference-hierarchie-des-creatures.md) | validé (scorpion) |
| **importer un mesh Blender** dans UE5 | [import-blender-ue5-arme.md](import-blender-ue5-arme.md) | validé (fusil) |
| … et son **squelette + animations** | [import-blender-ue5-katana.md](import-blender-ue5-katana.md) | validé (katana) |
| **un matériau** (écran, surface custom) sans crasher | [materiaux-et-material-instances.md](materiaux-et-material-instances.md) | validé (radar) |
| **une interface de machine** (fenêtre au E) | [widgets-ui-de-machine.md](widgets-ui-de-machine.md) → [lecture seule](widget-de-machine-lecture-seule.md), [type constructor](widget-de-machine-constructor.md) | validé (tourelle) |
| **une visée à la lunette** en première personne | [visee-scope-premiere-personne.md](visee-scope-premiere-personne.md) | validé (fusil) |
| **faire parler ADO** (voix TTS + popup) | [voix-et-messages-ado.md](voix-et-messages-ado.md) — voir aussi le skill `satisfactory-ado-message` | validé |

## Les règles de la maison

Elles valent pour **toutes** les recettes. La plupart ont coûté au moins une journée.

1. **On copie le jeu, on ne devine pas.** Chemin d'asset, catégorie, icône, matériau : on les relève
   dans un asset vanilla équivalent avant de les écrire. Un chemin faux ne produit aucune erreur —
   juste une vignette vide ou un objet invisible.
2. **`ConstructorHelpers` uniquement dans un constructeur.** Ailleurs, ça compile et ça plante au
   chargement. Le résultat se garde dans un `UPROPERTY()` pour servir plus tard.
3. **Une chaîne complète ou rien** : `Schematic → Recipe → Descriptor → l'objet`. Il manque un
   maillon = l'objet existe et reste introuvable.
4. **Ce qui est `protected` se remplit en héritant.** `mRecipes` de `UFGUnlockRecipe`, les champs des
   descriptors : on sous-classe et on renseigne au constructeur. `AddRecipe()` n'existe pas en
   Shipping (`WITH_EDITORONLY_DATA`) — l'appeler ne compile que dans l'éditeur.
5. **`mHologramClass` et la catégorie de menu sont obligatoires.** Sans hologramme : crash au clic
   dans le menu. Sans catégorie : l'objet n'a nulle part où s'afficher.
6. **Un milestone a DEUX icônes** : `mSmallSchematicIcon` (texture) *et* `mSchematicIcon` (le
   `FSlateBrush`). Sans la seconde, le milestone s'affiche **vide** dans le HUB — ni unlocks, ni
   coût, ni le moindre avertissement.
7. **`./build.sh` vert ne prouve pas que le ship passe.** Le build éditeur est clang/Linux, le ship
   est MSVC en warnings-as-errors. Piège récurrent : une locale ou un paramètre nommé comme un
   membre hérité (`Owner`, `InputComponent`) → C4458, `ExitCode=6`.
8. **Avant d'hériter d'une grosse classe du jeu, vérifier qu'on peut la DÉBOGUER.** Les `.cpp` de
   `Source/FactoryGame/Private/` sont des **stubs** : constructeurs réels, corps de fonction vides.
   Un système dont le comportement n'est ni lisible ni copiable depuis un asset se paie très cher —
   c'est ce qui a fait abandonner le chemin véhicule. Décomposer le besoin d'abord : souvent, trois
   quarts de ce qu'on croyait devoir hériter est gratuit ailleurs.
9. **Le mesh provisoire est assumé.** Aucun passage par Blender tant que le comportement n'est pas
   bon — sinon on règle des proportions sur un objet dont on ignore encore s'il est amusant.

## Écrire une nouvelle recette

Une recette entre ici quand elle est **transversale** (elle resservira pour un autre objet) et
**payée** (elle a tourné en jeu). Les plans de conception et le suivi restent ailleurs :
`docs/plan_*.md` pour la conception, les **issues GitHub** pour l'avancement.

Le gabarit, tenu par [vehicule-pilotable.md](vehicule-pilotable.md) :

1. **Objectif / statut / ce que ça remplace** en tête — le lecteur doit savoir en 10 s si c'est pour
   lui et si c'est fiable.
2. **Quand prendre ce chemin plutôt qu'un autre** — un tableau de décision.
3. **Ce que le jeu donne gratuitement**, et qu'il ne faut donc pas réécrire.
4. **Les étapes**, avec le code minimal qui marche.
5. **Les pièges**, chacun avec son *symptôme exact* — c'est la partie qui a le plus de valeur, parce
   que c'est celle qu'on ne peut pas déduire.
6. **Vérifier en jeu** : une liste numérotée, observable, sans ambiguïté.
7. **Pour aller plus loin** : les headers du jeu à lire, et l'implémentation de référence.
