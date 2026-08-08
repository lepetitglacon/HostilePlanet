# Guide de développement — Hostile Planet

Environnement, boucles de test et méthode de dev du mod.
Pour la **vision gameplay**, voir le [README](README.md).

> 📚 **Doc SML en local** : la doc officielle « Development » de Satisfactory Modding est copiée
> hors-ligne en Markdown dans [`docs/sml-dev-docs/`](docs/sml-dev-docs/INDEX.md) (115 pages : setup
> Linux, APIs ModLoader, sous-systèmes du jeu, C++, Blueprints). **Point d'entrée :**
> [`docs/sml-dev-docs/INDEX.md`](docs/sml-dev-docs/INDEX.md). Y aller directement pour toute question
> d'API SML ou de moteur au lieu de deviner. Re-sync amont : `docs/sml-dev-docs/_regen/sync.sh`.

---

## 🥇 Règle d'or : suivre la doc officielle — C++ pour la LOGIQUE, Blueprint là où la doc le fait

La boussole, c'est la **doc officielle SML**. On ne cherche **pas** à tout faire en C++ « par
principe ». Là où la doc passe par un **Blueprint / l'éditeur** (coquille de buildable, mesh assigné
via `FGColoredInstancedMeshProxy`, matériau, Blueprint de créature héritant d'un `Char_*`…), **on le
fait en Blueprint** — se contorsionner en C++ pour éviter un Blueprint que la doc recommande, c'est
justement ce qui a rendu la tourelle invisible.

**Le C++ reste privilégié pour la LOGIQUE et le gameplay** (systèmes, commandes, composants, visée,
économie…). Pour ça, les trois raisons tiennent toujours :

1. **Pas de rebuild de l'éditeur pour la logique.** Sur Linux il n'y a **pas de Live Coding**
   (techno Windows-only). Un changement de logique en `.cpp` = `alpakit.sh` + relancer le jeu, sans
   ouvrir l'éditeur. Un changement *dans* l'éditeur, lui, coûte fermer → rebuild → rouvrir.
2. **Compréhensible sans apprendre UE5.** La logique est lisible dans les `.cpp`, pas éparpillée dans
   des graphes Blueprint opaques.
3. **Lisible par un LLM.** Un assistant lit/écrit les `.cpp` ; il ne « voit » pas ce qui est câblé
   dans un Blueprint (binaire).

**⚠️ Toute manip Blueprint / éditeur = une RECETTE pas-à-pas.** Le dev débute en UE5 et n'est pas à
l'aise avec les Blueprints. Donc dès qu'une étape se fait dans l'éditeur, elle doit être écrite **clic
par clic** : nom exact du panneau/menu/onglet, **chemin complet** des assets (`/HostilePlanet/…`), ce
qu'on doit **voir** pour confirmer, quoi faire si l'écran diffère, et comment **vérifier en jeu** à la
fin. Jamais de raccourci du type « configure le Behavior Tree » : inexploitable.

**En pratique — le partage typique C++ / Blueprint :**
- **Assets visuels en Blueprint/éditeur** : coquille de buildable, meshes et leur placement, matériaux,
  coquille de créature (mesh + anims + IA hérités d'un `Char_*` du jeu). C'est ce que la doc fait.
- **Logique en C++** : la coquille BP hérite d'une **classe C++** qui porte tout le comportement ; le
  C++ retrouve les composants placés dans le BP (par nom/tag) et les pilote. Cf. `HP_SpawnCommand` qui
  attache `UHP_CreatureComponent` au runner ; cf. la tourelle (visée yaw/pitch dans `UHP_TurretComponent`).
- **Valeurs réglables** → `UPROPERTY(EditAnywhere)` en C++, modifiables aussi bien en BP qu'à chaud.

> Corollaire boucle de dev : un changement de **logique** ne touche jamais l'éditeur (`alpakit.sh` +
> relancer). Un changement d'**asset** (mesh, matériau, câblage BP) passe par l'éditeur (`build.sh`
> éditeur fermé → `run-editor.sh`), et se documente en recette.

---

## Philosophie : les cheats d'abord

Avant d'implémenter un système de gameplay, on crée une **commande de cheat** qui le pilote ou
l'observe. On prouve qu'un élément fonctionne **isolément** avant de le brancher à la logique
automatique.

> Exemple : avant que le Threat Level monte tout seul avec l'usine, on veut `/threat set 50` pour
> forcer une valeur. Avant que les nids attaquent seuls, on veut `/nest spawn` et `/nest attack`.

Chaque item de la roadmap gameplay arrive **avec sa/ses commande(s) de cheat**.

---

## Commandes de chat

Enregistrées dans [`HP_GameWorldModule.cpp`](Source/HostilePlanet/Private/HP_GameWorldModule.cpp)
(module racine, tableau `mChatCommands`). Chaque commande est une sous-classe de
`AChatCommandInstance` (SML).

| Commande | État | Rôle |
|---|---|---|
| `/hp` | ✅ | ping — prouve que le mod est chargé |
| `/spawn hog [n]` | ✅ | spawn `n` hogs du jeu autour du joueur |
| `/spawn runner [n]` | ✅ | spawn `n` `Char_HP_Runner` (créature custom) + composant C++ `UHP_CreatureComponent` (plus rapide/gros) |
| `/panel [on\|off]` | ✅ | panneau de dev à onglets : le HUD, mais cliquable — raccourci **F7** (voir ci-dessous) |

> ⚠️ Cette table est en retard sur le code — elle ne liste pas `/threat`, `/nest`, `/siege`, `/dmg`,
> `/turret`, `/repair`, `/hud`, `/wave`, `/fauna`, `/hist`. La liste qui fait foi reste le tableau
> `mChatCommands` dans `HP_GameWorldModule.cpp`.

### `/panel` — le panneau de dev

Une fenêtre à onglets, en **Slate pur** (zéro asset, zéro passage éditeur), qui donne à chaque
système un onglet avec du texte qui défile, des **interrupteurs** et des **boutons qui lancent ses
commandes**.

**Interrupteurs vs boutons** — les leviers on/off (`fauna window`, `nest director`, `threat auto`…)
sont rendus comme des **switches** qui affichent `ON`/`OFF`, pas comme deux boutons. Un switch
**lit l'état réel du système** à chaque frame (`FHP_PanelSwitch::IsOn`), il ne mémorise rien au
clic. Trois conséquences : il ne peut pas mentir, il ne bouge pas si la commande a échoué, et
`/hp off` tapé au chat éteint les six switches de la faune d'un coup. Les boutons restent pour les
actions ponctuelles (`nest attack`, `fauna sweep`).

- Le texte d'un onglet vient de la **section de HUD debug qui porte la même clé** : un système déjà
  branché sur `FHP_DebugHud::RegisterSection(TEXT("threat"), ...)` remplit son onglet gratuitement.
- Un onglet vide veut dire « ce système n'expose pas encore de section HUD » — les boutons marchent
  quand même, leurs réponses partent dans le chat.
- Pour ajouter un onglet depuis un système : `FHP_DevPanel::RegisterTab(...)` dans son `BeginPlay`
  (voir l'en-tête de [`HP_DevPanel.h`](Source/HostilePlanet/Public/UI/HP_DevPanel.h)).

À l'ouverture le curseur est libéré (`FInputModeGameAndUI`) : on peut cliquer les boutons **sans
cesser de bouger ni de viser**, ce qui permet de viser un bâtiment puis de cliquer « Réparer ».

**Raccourci : F7** (bascule), câblé dans
[`HP_ChatInputProcessor.cpp`](Source/HostilePlanet/Private/Chat/HP_ChatInputProcessor.cpp) —
le même capteur clavier Slate que l'historique du chat, seul endroit du mod qui voit les touches
avant les widgets. La touche est **consommée**, donc le jeu ne la reçoit jamais : aucun conflit
possible avec un bind de Satisfactory, et pour en changer il n'y a qu'une ligne à modifier
(`HP_PanelToggleKey()`). F7 ne déclenche rien pendant une saisie de texte. Échap et `/panel`
ferment aussi.

Le panneau s'ancre **en haut à gauche, sous la barre de ressources** — au même endroit et avec la
même translucidité (alpha 0.55) que `/hud`. Les deux se **superposent** donc si on les affiche
ensemble : l'onglet « HUD » permet de couper l'un des deux sans quitter le panneau.

La table type→classe est remplie **en C++** dans le constructeur de
[`HP_SpawnCommand`](Source/HostilePlanet/Private/HP_SpawnCommand.cpp) (`ConstructorHelpers::FClassFinder`).

### Cheats à construire (suit la roadmap du README)
- [ ] `/threat get` / `/threat set <n>` — lire / forcer le Threat Level
- [ ] `/nest spawn` / `/nest attack` / `/nest kill` — piloter un nid à la main
- [ ] `/phase <1-5>` — forcer une phase de partie
- [ ] `/give` munitions / tourelles — tester l'économie de guerre

---

## Boucle de dev

### Cas normal : changement de CODE → pas d'éditeur

```
édite le .cpp (Rider)  →  alpakit.sh  →  relance le jeu  →  teste la commande
```

Vrai pour **tout code C++**, y compris une nouvelle classe, **tant qu'elle est utilisée en code**
(pas attachée à la main dans l'éditeur). `alpakit.sh` compile la DLL Win64 + cook + copie dans le
jeu, cook headless → **l'éditeur GUI n'est pas nécessaire**.

⚠️ **Ferme le jeu** avant `alpakit.sh` (la DLL du mod est verrouillée tant que le jeu tourne).

### Cas asset : Blueprint / mesh / matériau → éditeur requis

Uniquement pour créer/éditer un **asset**. Si l'asset doit référencer une **nouvelle classe C++**,
il faut d'abord que l'éditeur la connaisse : `build.sh` (éditeur fermé) puis `run-editor.sh`.
On garde ces cas au minimum (cf. règle d'or).

---

## Scripts (dans ce dossier) & run configs Rider

| Script | = bouton Alpakit | Rôle |
|---|---|---|
| [`alpakit.sh`](alpakit.sh) | **Dev** (client) | build HostilePlanet Win64 + **copie dans le jeu** → itération/test |
| [`alpakit-server.sh`](alpakit-server.sh) | Dev (serveur) | build serveur Linux (+ copie si `SERVER_PATH` défini) |
| [`alpakit-release.sh`](alpakit-release.sh) | **Release** | build toutes cibles + archive `.smod` → publication (lent) |
| [`build.sh`](build.sh) | — | recompile le module pour l'**éditeur** (target `FactoryEditor`) — éditeur fermé |
| [`run-editor.sh`](run-editor.sh) | — | lance l'éditeur |

Run configs Rider équivalentes (menu déroulant en haut à droite) : **Alpakit: Client Dev / Server Dev
/ Release** (dans `.idea/…/runConfigurations/`, locales, non commitées).

---

## Installation / environnement (cette machine)

| Élément | Chemin / valeur |
|---|---|
| Moteur | `/home/esteban/SatisfactoryModding/UnrealEngine` — CSS **UE 5.6.1** |
| Projet | `/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject` |
| Ce mod | `Mods/HostilePlanet/` (dépôt git séparé `lepetitglacon/HostilePlanet`) |
| Cross-compile Win64 | MSVC via Wine — `UE_WINE_MSVC=/home/esteban/SatisfactoryModding/msvc` (exporté dans `~/.profile`) |
| Mod manager | **ficsit-cli** `~/.local/bin/ficsit` — a installé **SML 3.12.0** dans le jeu |
| Jeu réel | `/home/esteban/Games/Heroic/Satisfactory` — build **EGS**, lancé via **Heroic/Proton** (`GE-Proton11-3`), AppName **CrabEA** |
| Lancer le jeu | `flatpak run com.heroicgameslauncher.hgl heroic://launch/CrabEA` (raccourci `.desktop` « Satisfactory (Heroic) ») |
| Saves | prefix Proton : `…/Prefixes/Satisfactory/pfx/drive_c/users/steamuser/AppData/Local/FactoryGame/Saved/SaveGames/` |
| IDE | **Rider** (ouvrir le `.uproject`) |
| GPU | RTX 4060 (8 Go), driver NVIDIA **595.84**, session **X11** |
| Doc officielle | <https://docs.ficsit.app/satisfactory-modding/latest/> |

**Rappel important** : les meshes du jeu (hog, etc.) sont des **placeholders** dans les outils de
modding (les vrais assets de Coffee Stain ne sont pas distribués → cube dans l'éditeur, correct
en jeu). On ne peut donc **pas** reskiner un mesh du jeu ; un modèle custom = mesh + squelette +
animations **from scratch** dans Blender (gros chantier, à part).

---

## Dépannage Linux / Proton (GPU)

Le driver NVIDIA doit être **cohérent** entre kernel et userspace, sinon tout rendu GPU casse.

- **Éditeur** crash `VK_ERROR_DEVICE_LOST` au démarrage
  → kernel (`cat /sys/module/nvidia/version`) doit == userspace
  (`ls -l /usr/lib/x86_64-linux-gnu/libGLX_nvidia.so.0`). Mismatch (souvent après
  `unattended-upgrades`) = tout casse → réaligner + reboot. Peut aussi être **intermittent** sous
  forte charge VRAM (8 Go) → fermer jeu/Blender avant de lancer l'éditeur, relancer.
- **Jeu (Heroic Flatpak)** écran blanc / `LogD3D12RHI: GPU timeout`
  → l'extension Flatpak `org.freedesktop.Platform.GL.nvidia-<ver>` doit **matcher le driver hôte**
  (`flatpak list | grep nvidia`). Après une màj driver : `flatpak update`.
- Warnings **Wwise** « Linux not found » et erreurs **DLSS/Streamline** sous Proton = **cosmétiques**.
