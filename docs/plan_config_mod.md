# Config unifiée du mod + écran de config dans le menu Satisfactory

> **Objectif** : sortir les réglages chiffrés du mod du code C++ vers une source unique, exposée au
> joueur dans le menu Mods de Satisfactory (et dans un fichier lisible sur disque).
> **Statut** : livré (29 réglages), en attente de validation en jeu
> **Dernière mise à jour** : 2026-08-09

## Contexte

Réponse courte aux deux questions : **oui** pour le fichier unique, **oui** pour l'écran in-game, et
c'est le **même travail** — SML fournit un système de configuration qui produit les deux à la fois
(un écran dans le menu Mods + un `.cfg` JSON sur disque). Le fichier n'est pas un format à inventer,
c'est la sérialisation de la config.

Le vrai travail n'est pas la plomberie SML (une petite journée), c'est le **tri** : décider quels
nombres deviennent des réglages joueur, lesquels restent du code, et qui fait autorité au runtime.
C'est ce que ce plan détaille avant d'écrire la moindre ligne.

État des lieux mesuré sur le worktree monté (`feat/v0.4-defense`) :

| Mesure | Valeur |
|---|---|
| `UPROPERTY(Edit*)` scalaires avec valeur par défaut | **140** |
| Catégories distinctes `HostilePlanet\|…` | **28** |
| Dont catégories `…\|Debug` (jamais destinées au joueur) | 14 propriétés |
| Porteurs principaux | 4 `AModSubsystem` (`Threat`, `Fauna`, `Nests`, `Integrity`) + composants + buildables |

Bonne nouvelle : le mod n'a quasiment pas de vrais « nombres magiques » perdus dans les `.cpp`. Les
réglages sont déjà **nommés, catégorisés et centralisés** sur leurs subsystems. Ce qui manque, c'est
uniquement la couche qui les alimente depuis l'extérieur.

**Hors périmètre** : les coûts de recette, temps de fabrication et stack sizes. Ils vivent dans les
`UFGRecipe` / `UFGItemDescriptor` du mod ; les exposer en config est un autre chantier (et un autre
risque : la recette est sauvegardée dans la partie).

## Décisions à prendre avant de coder

Ces quatre points conditionnent tout le reste. Tant qu'ils ne sont pas tranchés, coder revient à
devoir tout refaire.

### Décision 1 — Portée : réglage joueur ou réglage de partie ?

SML offre deux mécanismes **différents**, souvent confondus :

| | `UModConfiguration` | `USMLSessionSetting` |
|---|---|---|
| Où le joueur le voit | Menu **Mods** (liste des mods → bouton config) | Écran **Advanced Game Settings** de la partie |
| Portée | Par utilisateur, global à toutes les parties | Par **sauvegarde** |
| Persisté dans | `Configs/HostilePlanet.cfg` (JSON) | La sauvegarde |
| Multijoueur | Local à chaque machine, **pas** synchronisé | Répliqué, autorité serveur |
| Modifiable en cours de partie | Oui | Oui |
| Classe SML | `Configuration/ModConfiguration.h` | `SessionSettings/SessionSetting.h` |

**Tranché : `UModConfiguration`.** C'est le mécanisme documenté, il se déclare entièrement en C++, et
les réglages visés (budgets de perf, agressivité, distances) sont des préférences de joueur.

#### Et pour les serveurs ?

Deux questions différentes se cachent derrière « faire pour les serveurs ».

**Faire tourner le mod configuré sur un serveur dédié** : c'est déjà couvert, sans travail
supplémentaire. Le `.cfg` existe côté serveur comme côté client, et toute la logique du mod
(`AModSubsystem`, dégâts, assauts) s'exécute avec l'autorité — donc c'est le `.cfg` **du serveur** qui
gouverne la partie. Un admin le règle en éditant le fichier, ce qui est le mode d'emploi habituel
d'un serveur dédié.

**Que le client voie et change ces règles depuis l'UI, par sauvegarde** : là c'est l'autre mécanisme,
et c'est plus de travail — mais pas parce que la catégorisation serait plus fine. Parce que
`USMLSessionSetting` hérite de `UFGUserSetting : UPrimaryDataAsset` et est `NotBlueprintable` : le
module en attend des **instances** (des data assets), pas des classes. Autrement dit, chaque réglage
est un asset créé dans l'éditeur Unreal, avec son `ValueSelector` à configurer — exactement le type de
travail que ce projet cherche à éviter. En contrepartie SML fournit la réplication complète
(RPC serveur + multicast à la modification).

Ce qui est **partagé entre les deux chemins** : le tri A/B/C/D (étape 2) et la couche `ApplyConfig`
(étape 7). Faire la ModConfiguration maintenant ne gaspille donc rien : basculer un réglage vers les
SessionSettings plus tard ne réécrit que la déclaration du schéma et sa lecture, pas l'application.

> 💡 **Le solo lance bien un serveur.** Satisfactory en solo tourne en *listen server* : le joueur
> local est l'autorité. C'est pour ça que le comportement est identique en solo et sur dédié — dans
> les deux cas c'est la machine qui a l'autorité qui lit la config et fait tourner les subsystems.
> Le solo n'est donc pas un cas particulier à traiter, et les SessionSettings y seraient visibles et
> fonctionnels de la même façon.

### Décision 2 — Qui fait autorité au runtime ?

Aujourd'hui, la valeur vit dans le `UPROPERTY` du subsystem, et les commandes de chat l'écrivent
directement (`Fauna->FrameBudgetMs = Budget;` dans
[HP_FaunaCommand.cpp](../Source/HostilePlanet/Private/Fauna/HP_FaunaCommand.cpp)).

Modèle retenu — **la config est la valeur de départ, pas la vérité permanente** :

```
config SML (disque)  ──[au démarrage du monde]──>  UPROPERTY du subsystem  <──[commande de chat]
```

- Au chargement du monde, chaque subsystem lit la config et écrase ses `UPROPERTY`.
- Les commandes de chat continuent d'écrire dans les `UPROPERTY` : ce sont des **overrides runtime
  non persistés**, exactement ce qu'on veut pour du tuning (« les cheats d'abord »).
- Rien n'écrit en retour dans la config, sauf une commande explicite (`/hp config save`).

L'alternative — lire la config à chaque usage — est écartée : elle casserait toutes les commandes de
tuning existantes, qui sont la boucle de dev principale du projet.

> 💡 **Évolution possible : appliquer à chaud.** `UConfigProperty` expose un délégué
> `OnPropertyValueChanged`. S'y abonner permettrait de rejouer les `ApplyConfig()` dès qu'un curseur
> bouge, y compris en cours de partie — il faudrait alors retirer `bRequiresWorldReload`. C'est
> faisable pour **tous** les réglages actuels : les subsystems sont uniques, et les réglages par
> instance (nids, tourelles) ont chacun leur registre statique (`UHP_NestComponent::GetAll()`,
> `UHP_TurretComponent::GetAllTurrets()`) donc se reparcourent. Coût : un point d'entrée
> supplémentaire à tenir, et la certitude que chaque `ApplyConfig` est sûr à rejouer à chaud
> (celui de la tourelle devrait passer par `SetFireInterval()` pour réarmer son timer).
> Non fait : à décider si le rechargement de partie devient pénible à l'usage.

### Décision 3 — `UModConfiguration` en C++ ou en asset Blueprint ?

La doc SML ([Configuration.md](sml-dev-docs/pages/ModLoader/Configuration.md)) décrit uniquement le
chemin asset : créer un Blueprint qui hérite de `ModConfiguration`, remplir la `RootSection` à la
souris, puis clic droit → *Generate C++ Configuration Header* → *Regenerate Configuration Structs*.

Ce chemin a un coût réel ici : **la génération est à refaire à chaque ajout de réglage**, elle passe
par l'éditeur Unreal (donc un `build.sh` + ouverture d'éditeur à chaque fois, sans Live Coding sous
Linux), et le schéma devient un binaire `.uasset` illisible en diff.

Or `UModConfiguration` est `UCLASS(Abstract, Blueprintable)` : une sous-classe **C++ pure** est
légale, et `RootSection` est un `UPROPERTY(Instanced)` qu'on peut peupler dans le constructeur avec
`CreateDefaultSubobject`. Les widgets de l'écran in-game sont construits au runtime à partir de
l'arbre de valeurs, pas à partir de l'asset : ils devraient donc fonctionner à l'identique.

**Tranché : C++ pur.** Le POC (étape 3) est écrit et compile. Deux pièges rencontrés, tous deux
résolus sans ouvrir l'éditeur :

1. **L'Outer des sous-objets.** Un `UConfigProperty` doit être créé avec la **section** pour Outer,
   pas la configuration — sinon SML ne le ré-instancie pas quand il duplique l'arbre au démarrage.
   D'où la surcharge `ObjectInitializer.CreateDefaultSubobject(Outer, Name, …)`.
2. **Les classes C++ de config n'ont pas d'interface.** `UConfigProperty::CreateEditorWidget_Implementation`
   renvoie `NULL` : tout le rendu vit dans les Blueprints livrés par SML
   (`/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigProperty*`). Une `RootSection` peuplée de
   classes C++ nues **fonctionne côté données** (le `.cfg` se génère, `Read()` marche) mais l'écran
   du menu Mods reste vide, sans un warning. C'est ce que veut dire la doc SML par « Set the Root
   Section to *BP* Config Property Section » — sauf qu'on charge ces classes depuis le C++ avec
   `ConstructorHelpers::FClassFinder`, au lieu de les choisir à la souris.

Corollaire du point 2 : toute l'**apparence** se règle sur les classes intermédiaires
`UCP_Section` / `UCP_Float` (SML, `Configuration/Properties/WidgetExtension/`), dont héritent les
Blueprints. Elles sont en C++, donc typées et accessibles sans réflexion — c'est là que vivent
`WidgetType`, `MinValue`, `MaxValue`, `HasHeader`. Leurs défauts ne conviennent pas :

| Propriété | Défaut SML | Ce qu'on met | Pourquoi |
|---|---|---|---|
| `UCP_Section::WidgetType` | `CPS_Horizontal` | `CPS_Vertical` | sinon tous les réglages s'alignent sur **une seule ligne** avec une barre de défilement |
| `UCP_Float::WidgetType` | `CPF_Text` | `CPF_Spinbox` | la zone de texte libre ignore les bornes |
| `UCP_Float::MinValue` / `MaxValue` | 0 / 0 | par réglage | ce sont elles qui empêchent de saisir une valeur qui casse le jeu |
| `UCP_Section::HasHeader` | `false` | `true` | donne un titre à la section, indispensable dès qu'il y en a plusieurs |

### Décision 4 — Granularité : que voit le joueur ?

Exposer 140 curseurs est inutilisable. Le tri de l'étape 2 range chaque valeur dans une famille :

| Famille | Exemples | Destination |
|---|---|---|
| **A — Réglage joueur** | `AssaultCooldownSeconds`, `AttackDamage`, `MaxThreat`, `bVanillaSpawnEnabled` | Config in-game, visible |
| **B — Perf / machine** | `FrameBudgetMs`, `InstantiateDistance`, `SpawnsPerFrame`, `VisualCostMs` | Config in-game, section « Performance » |
| **C — Interne** | `RefreshTickInterval`, `CellsPerSecond`, `HysteresisFactor`, coûts mesurés | Reste en C++ (`UPROPERTY`), pas dans la config |
| **D — Debug** | tous les `GridDebug*`, `bDrawDebug`, `DebugMastHeight` | Reste en C++ + commandes de chat |

Ordre de grandeur visé : **20 à 30 réglages exposés**, pas 140.

## Prérequis

- [ ] Worktree voulu monté (`Mods/HostilePlanet` → le bon dossier de `hp-worktrees/`) — vérifier via
      le Worktree Manager, pas en devinant le chemin.
- [ ] SML ≥ 3.12 (déjà : [HostilePlanet.uplugin](../HostilePlanet.uplugin) épingle `^3.12.0`).
- [x] Décisions 1 à 3 tranchées ci-dessus. Décision 4 (le tri) à faire en étape 2.
- [x] Un `UGameInstanceModule` — c'est lui qui porte les configs. Il existait déjà, caché dans
      `UI/HP_RepairPromptHook.h` où il ne portait que le hook de widget ; il est désormais dans
      [HP_GameInstanceModule](../Source/HostilePlanet/Public/Core/HP_GameInstanceModule.h) et porte
      les deux.

## Ce qui est livré

Les sept étapes prévues sont faites (2026-08-09). Le mod expose **29 réglages** répartis en six
sections, tous déclarés en C++, sans aucun passage par l'éditeur Unreal.

| Section | Réglages | Appliqués par | Portée |
|---|---|---|---|
| Menace | 6 | `AHP_ThreatSubsystem::ApplyConfig` | subsystem, une fois |
| Faune | 6 | `AHP_FaunaDirector::ApplyConfig` | subsystem, une fois |
| Nids | 5 | `UHP_NestComponent::ApplyConfig` | **par nid**, à son BeginPlay |
| Tourelles | 3 | `UHP_TurretComponent::ApplyConfig` | **par tourelle**, avant `StartFiring()` |
| Maintenance | 2 | `UHP_RepairAgentComponent::ApplyConfig` | **par agent** |
| Performance | 6 | `AHP_FaunaDirector` (4) + `AHP_IntegritySubsystem` (2) | subsystems |

Le **schéma est l'inventaire** : le constructeur de
[HP_ModConfiguration.cpp](../Source/HostilePlanet/Private/Core/HP_ModConfiguration.cpp) liste chaque
réglage avec son défaut, ses bornes, son libellé et son infobulle. Pas de second document à tenir à
jour — un fichier séparé aurait divergé du code dès le premier ajout.

### Le tri : ce qui n'est PAS exposé, et pourquoi

Sur les 140 réglages scalaires du mod, 111 restent en C++. Les trois raisons, dans l'ordre
d'importance :

| Motif | Exemples | Nombre |
|---|---|---|
| **Debug** — outils de dev, sans intérêt pour un joueur | tous les `GridDebug*`, `bDrawDebug`, `DebugMastHeight`, la section `Bench` | ~20 |
| **Interne** — constantes de fonctionnement dont un mauvais réglage casse le système sans rien apporter | `RecomputeInterval`, `CellsPerSecond`, `HysteresisFactor`, `InstantiatedCostMs`, `VanillaCostMs` (coûts *mesurés*, pas choisis) | ~60 |
| **Contenu** — appartient aux assets, pas à une config | montage de la lunette (`Scope*`), meshes, `FeedTravel`, `MaxPitch`/`MinPitch` de la tourelle | ~30 |

Règle pour la suite : **un réglage n'entre dans la config que si un joueur peut décider quelque
chose avec.** « Combien d'assauts simultanés » : oui. « Période du tourniquet de la grille » : non.

### Ajouter un réglage plus tard

1. Ajouter le champ à la bonne struct miroir dans
   [HP_ModConfiguration.h](../Source/HostilePlanet/Public/Core/HP_ModConfiguration.h) — le nom du
   champ **est** la clé.
2. Ajouter l'appel `AddFloat` / `AddInt` / `AddBool` correspondant dans le constructeur, avec
   bornes, libellé et infobulle.
3. Le recopier dans le `ApplyConfig()` de la classe qui porte la valeur.
4. L'ajouter à `/hp config` ([HP_PingCommand.cpp](../Source/HostilePlanet/Private/Core/HP_PingCommand.cpp))
   pour qu'il soit observable.

Rien d'autre : le `.cfg` se met à jour tout seul au prochain lancement, en conservant les valeurs
déjà réglées par le joueur (`ReplaceConfigurationClass` fait une migration de schéma).

### `/hp config`

Affiche, section par section, la valeur de la config et la valeur **réellement en vigueur**, avec un
`<-- override` sur les lignes qui divergent. C'est le seul moyen rapide de distinguer « la config n'a
pas été lue » de « une commande de chat a écrasé la valeur ». Pour les nids et les tourelles, qui
sont des réglages par instance, la commande montre le premier exemplaire chargé.


## Vérification finale

Le mod est déjà packagé dans le jeu (ship du 2026-08-09) : il n'y a plus qu'à lancer et regarder.

**Où se trouve l'écran de config.** Depuis le **menu principal**, colonne de gauche, entrée
**« Mods »** (celle qui est entre *Serveurs dédiés* et *Crédits*) → sélectionner **Hostile Planet**
dans la liste → la config s'affiche dans le panneau du mod. Le même écran est accessible en cours de
partie par le menu pause → *Mods*.

⚠️ Ce n'est **pas** l'écran des réglages de *Nouvelle partie* : celui-là est celui des
[SessionSettings](#décision-1--portée--réglage-joueur-ou-réglage-de-partie-), et n'affichera jamais
qu'une catégorie `SML > Cheats > Force Allow Cheats` tant qu'aucun mod n'y déclare de setting.

- [x] `Configs/HostilePlanet.cfg` existe dans le dossier du jeu et contient la section `Threat`.
- [x] Le log confirme l'enregistrement, la lecture du fichier, et l'application au démarrage du monde :
      ```bash
      grep -aE "Registering configuration|Config appliquee" "/home/esteban/Games/Heroic/Prefixes/Satisfactory/pfx/drive_c/users/steamuser/AppData/Local/FactoryGame/Saved/Logs/FactoryGame.log"
      ```
- [ ] Menu principal → **Mods** → *Hostile Planet* : les **six sections** s'affichent l'une sous
      l'autre, chacune avec son titre, ses spinboxes bornées et ses infobulles.
- [ ] En partie, `/hp config` : deux colonnes identiques partout (aucun `<-- override`).
- [ ] Changer *Délai entre assauts* dans le menu, recharger la partie, `/hp config` : la nouvelle
      valeur apparaît dans les deux colonnes.
- [ ] Taper une commande de chat qui modifie un réglage (`/fauna budget 12`) puis `/hp config` : la
      ligne passe en jaune avec `<-- override`, et le `.cfg` n'a pas bougé.
- [ ] Éditer le `.cfg` à la main → relancer le jeu → la valeur est prise en compte.
- [ ] Bouton *Reset* du menu → retour aux valeurs du code.

## Pièges & précisions

- Si la config est introuvable à la **création d'une partie** → normal : ce n'est pas le bon écran.
  Les réglages de *Nouvelle partie* sont les SessionSettings du jeu ; une `ModConfiguration`
  s'affiche uniquement dans le menu **Mods** (widgets SML `Widget_ModList` → `Widget_Mod` →
  `Widget_ModConfig`). Avant de suspecter le code, vérifier le log : si
  `Registering configuration /Script/HostilePlanet.HP_ModConfiguration` y est, la config est bien
  chargée et c'est un problème de navigation, pas de plomberie.
- « J'ai monté *Menace maximale* à 1000 et la menace reste à 100 » → trois causes possibles, à
  écarter dans cet ordre avec `/hp config` :
  1. la valeur n'a pas été enregistrée (colonne *config* toujours à 100) ;
  2. la partie n'a pas été **rechargée** depuis le changement — la config est lue au démarrage du
     monde, pas en continu ;
  3. et surtout : **`MaxThreat` est un plafond, pas une valeur**. Le monter n'augmente rien tout
     seul. La menace ne grimpe que si le calcul automatique tourne (`bAutoCompute`, **OFF par
     défaut et persisté dans la sauvegarde** → `/threat auto on`) *et* si l'empreinte calculée
     dépasse réellement 100 (`/threat breakdown` donne le détail terme par terme).
- Le log du jeu n'est **pas** dans le dossier d'installation : le jeu tourne sous Proton, il écrit
  dans le préfixe →
  `/home/esteban/Games/Heroic/Prefixes/Satisfactory/pfx/drive_c/users/steamuser/AppData/Local/FactoryGame/Saved/Logs/FactoryGame.log`.
- Si UHT échoue sur `Class 'UHP_GameInstanceModule' shares engine name … with class …` → il existait
  déjà un `UGameInstanceModule` dans le mod, déclaré dans `UI/HP_RepairPromptHook.h` pour porter le
  hook de widget. **Il ne peut y en avoir qu'un** (SML ne retient qu'un module racine par type) : il
  a été déplacé dans `Core/HP_GameInstanceModule.*` et porte maintenant hook + config. Avant d'en
  créer un, chercher : `grep -rn "public UGameInstanceModule" Source/`.
- Si le mod apparaît dans le menu Mods avec son icône, ses auteurs et sa version mais **sans aucun
  réglage en dessous** → les propriétés ont été instanciées avec les classes **C++**.
  `UConfigProperty::CreateEditorWidget_Implementation` renvoie `NULL` ; seules les classes Blueprint
  de SML (`/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigProperty*`) savent produire un
  widget. Symptôme trompeur : le `.cfg` est correct et les valeurs sont bien lues — le problème est
  purement UI. Charger les classes BP avec `ConstructorHelpers::FClassFinder` et les passer à
  `CreateDefaultSubobject(Outer, Name, ClasseC++, ClasseBP, …)`.
- Si l'écran de config est vide alors que les classes BP sont bien utilisées → l'Outer des
  sous-objets est faux. Un `UConfigProperty` doit être créé avec la section pour Outer ; créé sur
  `this`, il n'est pas ré-instancié quand SML duplique la `RootSection` au démarrage
  (`URootConfigValueHolder::UpdateWrappedValue`).
- Si tous les réglages s'affichent **sur une seule ligne**, avec une barre de défilement
  horizontale sous eux → c'est le défaut de SML (`ECP_SectionWidgetType::CPS_Horizontal`). Mettre
  `CPS_Vertical` sur chaque section, y compris la racine, via la base `UCP_Section`.
- Un réglage numérique sans bornes utiles → `MinValue` / `MaxValue` vivent sur `UCP_Float` et valent
  0 par défaut ; et le widget par défaut (`CPF_Text`) ne les applique pas de toute façon. Passer en
  `CPF_Spinbox` **et** renseigner les bornes.
- **La struct miroir revient entièrement aux valeurs par défaut alors que le `.cfg` est correct**
  → les structs doivent être `USTRUCT(BlueprintType)` et leurs champs `UPROPERTY(BlueprintReadWrite)`.
  La réflexion de SML (`FReflectedObject::FindPropertyByName`, dans
  `Reflection/BlueprintReflectedObject.h`) ne retient que les propriétés portant `CPF_BlueprintVisible`,
  et refuse d'écrire dans une `CPF_BlueprintReadOnly`. Un `UPROPERTY()` nu est **invisible** pour elle :
  `FillConfigurationStruct` n'écrit rien, sans erreur ni warning, et le résultat est indiscernable
  d'un joueur qui n'aurait rien changé. C'est le piège le plus coûteux de tout ce chantier.
- Si **une seule** clé n'arrive pas dans la struct miroir → vérifier l'orthographe du nom de champ.
  `FillConfigStruct` travaille par réflexion sur le **nom** : une clé sans champ correspondant est
  ignorée en silence.
- Le `.cfg` est déjà présent dans le jeu après un simple `alpakit.sh`, avant même d'avoir lancé une
  partie : sa présence ne prouve donc pas que le mod a tourné. Ce qui prouve que la config est
  **lue**, c'est la ligne `Config appliquee : …` dans `FactoryGame.log`.
- Si le `.cfg` n'apparaît nulle part → chercher au bon endroit : `UConfigManager::GetConfigurationFolderPath()`
  vaut `FPaths::ProjectDir() + "Configs/"`, soit `<dossier Satisfactory>/FactoryGame/Configs/HostilePlanet.cfg`
  en jeu. Le nom du fichier est le **mod reference**, et il n'y a de sous-dossier que si `ConfigCategory`
  est renseigné.
- Si le jeu plante au chargement d'une sauvegarde après branchement de la config → ne jamais lire le
  `UConfigManager` depuis `PostLoadGame` : c'est un `UGameInstanceSubsystem`, et `PostLoadGame`
  s'exécute dans `InitGameState`, monde non démarré. Appliquer au `BeginPlay` du subsystem.
- Deux situations à ne pas confondre quand « la config ne change rien » :
  - **Partie déjà en cours** (on change au menu pause, ou on alt-tab depuis une session lancée) →
    normal, et même verrouillé : `bRequiresWorldReload = true` grise les réglages depuis le menu
    pause. La config est lue une seule fois, au `BeginPlay` (décision 2).
  - **Menu principal, puis on charge une sauvegarde** → là, la valeur **doit** s'appliquer : le
    `BeginPlay` des subsystems se rejoue à chaque chargement de monde. Si ce n'est pas le cas,
    c'est un bug : `/hp config` tranche en une ligne — colonne *config* fausse = la valeur n'a pas
    été enregistrée ; colonnes divergentes = `ApplyConfig` n'a pas tourné ou a été écrasé.
- Ne pas exposer les `GridDebug*` ni `bDrawDebug` : ce sont des outils de dev, ils encombreraient
  l'écran et n'ont pas de sens pour un joueur.
- En multijoueur, une `ModConfiguration` est locale à chaque machine et **non répliquée** : deux
  joueurs peuvent avoir deux valeurs différentes, et seule celle de l'autorité compte pour la
  logique serveur. C'est la raison d'être des SessionSettings (décision 1).
- Le module `DeveloperSettings` est déjà en dépendance dans
  [HostilePlanet.Build.cs](../Source/HostilePlanet/HostilePlanet.Build.cs) : un `UDeveloperSettings`
  avec `Config=Game` donnerait un `.ini` unique en quelques minutes, mais **sans écran in-game** et
  sans bouton de réinitialisation. Approche écartée : elle répond à la première moitié de la demande
  seulement.

## Références

- [Configuration.md](sml-dev-docs/pages/ModLoader/Configuration.md) — la page officielle SML (chemin
  asset + API du `ConfigManager`).
- `Mods/SML/Source/SML/Public/Configuration/` — `ModConfiguration.h`, `ConfigManager.h`,
  `Properties/*.h` : la vérité sur les types disponibles.
- `Mods/SML/Source/SML/Public/SessionSettings/SessionSetting.h` — l'autre mécanisme (par sauvegarde).
- `Mods/SML/Source/SML/Public/Module/GameInstanceModule.h` — le champ `ModConfigurations`.
- [HP_GameWorldModule.cpp](../Source/HostilePlanet/Private/Core/HP_GameWorldModule.cpp) — le modèle de
  module racine natif déjà en place dans le mod.

## Journal

- 2026-08-09 — création : état des lieux (140 tunables / 28 catégories), 4 décisions préalables,
  9 étapes, POC vertical avant migration.
- 2026-08-09 — décisions 1 et 3 tranchées (ModConfiguration + C++ pur), réponse « et pour les
  serveurs ? » ajoutée en décision 1 ; POC de l'étape 3 écrit, compilé et shippé ; étapes
  renumérotées (9 → 7) ; 4 pièges ajoutés dont le conflit de nom du `UGameInstanceModule`.
- 2026-08-09 — POC validé par le log en jeu (enregistrement + lecture du `.cfg` + `ApplyConfig` au
  BeginPlay) ; ajout de la navigation exacte vers l'écran (menu **Mods**, pas l'écran de création de
  partie) et du chemin du log sous Proton.
- 2026-08-09 — écran vide dans le menu Mods : les classes C++ de config n'ont pas de widget. Passage
  aux classes Blueprint de SML chargées par `FClassFinder`. Décision 3 et Pièges mis à jour.
- 2026-08-09 — réglages affichés sur une seule ligne : l'apparence se pilote par les bases C++
  `UCP_Section` / `UCP_Float` (pas de réflexion nécessaire, contrairement à ce que disait la
  version précédente de ce doc). Sections passées en `CPS_Vertical` avec en-tête, floats en
  `CPF_Spinbox` borné.
- 2026-08-09 — bug : le `.cfg` portait bien `MaxThreat: 1000` mais `ApplyConfig` recevait 100. Cause :
  les structs miroir étaient en `UPROPERTY()` nu, or la réflexion de SML exige `BlueprintReadWrite`
  (+ `USTRUCT(BlueprintType)`). Corrigé sur les 34 champs, piège documenté.
- 2026-08-09 — clarification du piège « la config ne change rien » (partie en cours vs chargement
  après changement au menu principal) et note sur l'application à chaud via
  `OnPropertyValueChanged`, non faite.
- 2026-08-09 — migration complète : 29 réglages en 6 sections, `ApplyConfig()` sur les 6 classes
  porteuses, commande `/hp config`. La section « Étapes » devient « Ce qui est livré » (le schéma
  C++ tient lieu d'inventaire, `docs/inventaire_config.md` abandonné pour éviter un doublon qui
  diverge). Ajout du piège « MaxThreat est un plafond, pas une valeur ».
