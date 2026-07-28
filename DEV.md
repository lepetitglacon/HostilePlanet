# Guide de développement — Hostile Planet

Environnement, boucles de test et méthode de dev du mod.
Pour la **vision gameplay**, voir le [README](README.md).

---

## 🥇 Règle d'or : le MAXIMUM en code, le MINIMUM en Blueprint

Tout ce qui peut être fait en **C++** doit l'être. On ne touche au Blueprint / à l'éditeur que
lorsque c'est **strictement inévitable** (créer un asset : mesh, matériau, un Blueprint de créature
qui hérite d'un asset du jeu).

**Pourquoi :**

1. **Pas de rebuild de l'éditeur.** Sur Linux il n'y a **pas de Live Coding** (techno Windows-only).
   Une nouvelle classe qu'on doit manipuler *dans l'éditeur* (ex : attacher un composant à un BP à la
   souris) oblige à : fermer l'éditeur → rebuild → rouvrir. Lent. En attachant tout **en code**
   (`NewObject` + `RegisterComponent`, `CreateDefaultSubobject`…), on saute complètement cette étape.
2. **Compréhensible sans apprendre UE5.** La logique est lisible dans les `.cpp`, pas éparpillée dans
   des graphes Blueprint opaques. On suit le flux en lisant le code.
3. **Lisible par un LLM.** Un assistant peut lire/écrire les `.cpp` et savoir exactement ce qui se
   passe. Il ne peut pas « voir » ce qui est câblé dans un Blueprint (données binaires) → tout ce qui
   est en BP est invisible pour lui.

**En pratique :**
- Un Blueprint de créature ne sert que de **coquille** (mesh + anims + IA hérités d'un `Char_*` du jeu).
  Toute sa logique vit dans un **composant C++** attaché **en code** au spawn (voir `HP_SpawnCommand`
  qui attache `UHP_CreatureComponent` au runner).
- On évite les nouveaux assets Blueprint tant qu'un `Char_*` du jeu peut servir de parent.
- Les valeurs réglables → `UPROPERTY(EditAnywhere)` en C++ (modifiables sans recompiler si besoin),
  pas des variables Blueprint.

> Corollaire boucle de dev : tant qu'on reste en code, **on ne touche jamais l'éditeur** —
> juste `alpakit.sh` puis relancer le jeu.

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
