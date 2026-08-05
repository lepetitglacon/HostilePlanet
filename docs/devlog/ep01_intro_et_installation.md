# Devlog #1 — « Je code un mod Satisfactory… sur Linux »

**Format :** ~10–12 min · devlog YouTube (voix off + capture écran + gameplay)
**Objectif de l'épisode :** poser le projet (Hostile Planet), poser la contrainte (Linux), et montrer
l'installation complète de l'environnement de modding jusqu'au premier mod qui répond en jeu.
**Payoff final (obligatoire) :** taper `/hp` dans le chat du jeu et voir le mod répondre.

> Conventions du script : **[VO]** = ce que je dis · **[ÉCRAN]** = ce qu'on voit · **[NOTE]** = note
> de tournage/montage. Les timecodes sont des cibles, pas une contrainte.

---

## 0. Cold open — 0:00 → 0:25

**[ÉCRAN]** Plan de gameplay : une usine qui tourne, convoyeurs, fumée. Puis coupe sèche → un groupe
de bestioles qui charge une rangée de mineurs. Musique qui s'arrête net.

**[VO]**
> Dans Satisfactory, tu peux raser une planète entière, pomper son pétrole, la couvrir de béton…
> et il ne se passe **rien**. Les bestioles t'ignorent. Le monde ne réagit pas.
> Alors j'ai décidé de coder un mod pour que la planète, elle, réagisse.
> Ah, et je fais ça sous **Linux**. Ce qui, spoiler, va être la moitié du problème.

**[ÉCRAN]** Titre : **HOSTILE PLANET — Devlog #1**

**[NOTE]** Le cold open se monte en dernier, une fois qu'on a du gameplay d'attaque à montrer. Si le
mod n'a pas encore d'attaque filmable, faire le plan « bestioles qui chargent » avec `/spawn runner 10`
et courir vers les mineurs — c'est honnête tant que je ne prétends pas que c'est le système final.

---

## 1. Qui je suis / d'où je pars — 0:25 → 1:30

**[VO] Points à couvrir :**
- Je suis dev, mais **pas** dev de jeux : Unreal Engine, je débute complètement.
- J'ai ~X centaines d'heures sur Satisfactory. C'est le jeu qui me fait rester debout à 2h du matin
  pour « juste rebrancher un convoyeur ».
- Ce que ce devlog est : un journal de bord, avec les erreurs dedans. Pas un tuto propre où tout
  marche du premier coup.
- Ce que ce devlog n'est pas : une promesse de release. Le mod peut mourir. On verra.

**[NOTE]** Ne pas survendre. Le contrat avec le spectateur d'un devlog, c'est l'honnêteté, pas la
performance. Vérifier le nombre d'heures Satisfactory avant d'enregistrer.

---

## 2. Le pitch du mod — 1:30 → 4:00

C'est **le** morceau de l'épisode. Si les gens décrochent, c'est ici. Rythmer avec des visuels.

### 2.1 Le constat

**[VO]**
> Dans Factorio, quand tu pollues, les biters viennent te chercher. Ta pollution, c'est littéralement
> un nuage sur la carte, et ce nuage réveille des nids. C'est génial parce que **l'attaque est une
> conséquence de ce que tu as construit.**
> Dans Satisfactory, la faune est décorative. Tu construis une méga-usine à 500 mégawatts, et le
> sanglier d'à côté continue de brouter.

**[ÉCRAN]** Split screen : carte de pollution Factorio (image libre / capture perso) ↔ une usine
Satisfactory + un hog parfaitement indifférent à 10 mètres.

### 2.2 Ce que je ne veux PAS faire

**[VO]**
> Attention, mon but ce n'est **pas** de copier-coller Factorio dans Satisfactory. Satisfactory est
> en 3D, plus lent, plus immersif — des vagues d'ennemis toutes les 5 minutes, ça deviendrait
> insupportable et ça casserait le rythme du jeu. Ce n'est pas un tower defense.
> C'est une **guerre écologique**.

### 2.3 Les trois idées à faire passer

Une idée = un visuel simple. Ne pas dérouler toute la doc du mod, garder du contenu pour les
prochains épisodes.

1. **Le Threat Level.** Un chiffre global, calculé à partir de ton empreinte industrielle :
   production, consommation électrique, nombre de bâtiments, pollution, temps de jeu. Il monte quand
   l'usine tourne, il redescend si elle s'arrête ou si on te détruit des trucs.
   **[ÉCRAN]** Animation simple : une jauge qui monte pendant qu'on voit l'usine grandir en timelapse.

2. **Les nids, pas les vagues.** Pas de minuteur. Chaque nid accumule des ressources dans son coin, et
   quand il s'estime assez fort, il décide d'attaquer — et il attaque **ce qui le dérange**, c'est-à-dire
   ce que t'as construit près de chez lui. Détruire un nid calme durablement une région.
   → Ça crée un vrai choix : je me défends, je pars en expédition, ou j'assume le risque.
   **[ÉCRAN]** Schéma dessiné à la main / Figma : nid → jauge de ressources → flèche vers l'usine.

3. **Cinq phases.** Exploration (rien ne bouge, comme aujourd'hui) → Harcèlement (2 chiens qui
   viennent casser un mineur isolé, histoire que tu découvres les tourelles) → Colonisation → Guerre
   (les créatures se spécialisent) → Cataclysme (essaims, boss).
   **[ÉCRAN]** Le tableau des 5 phases, animé ligne par ligne.

**[VO] Punchline de fin de section :**
> L'idée en une phrase : **tu ne subis pas des vagues, tu récoltes ce que tu as semé.**

**[NOTE]** Mentionner en une ligne que les biomes deviennent des factions (désert = créatures
rapides, forêt = insectes…) et **s'arrêter là** — c'est le teaser d'un futur épisode.

---

## 3. « Pourquoi Linux ? » — 4:00 → 5:15

**[VO]**
> Deuxième truc que je dois avouer : je développe ça sous Linux. Et le modding Satisfactory est
> pensé pour Windows. Unreal, Visual Studio, Live Coding, les outils de build — tout l'écosystème
> suppose Windows.

**Points à couvrir :**
- Pourquoi quand même : c'est ma machine de tous les jours, je bosse mieux dessus, et… honnêtement,
  par curiosité. Est-ce que c'est faisable ? (Réponse : oui, mais.)
- Le vrai coût, en une phrase choc : **le jeu tourne sous Proton, et le mod doit être compilé pour
  Windows — depuis Linux.** On cross-compile du Win64 avec MSVC lancé dans Wine.
- L'autre coût, celui qui fait le plus mal : **pas de Live Coding sous Linux.** Sur Windows, tu
  changes ton C++ et tu recompiles à chaud, éditeur ouvert. Ici : rebuild + relancer. Ça a
  complètement changé ma façon de coder le mod — j'y reviens dans l'épisode.

**[ÉCRAN]** Montrer `neofetch`/`fastfetch` (distro, RTX 4060, X11), puis le jeu qui se lance depuis
Heroic — bien insister visuellement sur « c'est un jeu Windows qui tourne là ».

**[NOTE]** Ne pas partir en guerre de chapelle Linux/Windows dans les commentaires. Le ton, c'est
« contrainte auto-imposée assumée », pas « Windows c'est nul ».

---

## 4. L'installation — 5:15 → 9:30

Le cœur utile de l'épisode. Rythme rapide, beaucoup de timelapse, la voix off explique **pourquoi**
chaque brique existe plutôt que de lire les commandes. Les commandes exactes vont en description.

**[VO] Accroche de section :**
> Bon. Avant d'écrire une seule ligne du mod, il faut monter l'atelier. Six briques. Je vous montre
> l'ordre, parce que si tu les fais dans le désordre, tu vas passer une soirée à comprendre pourquoi.

### Brique 1 — Le moteur (Unreal Engine, version Coffee Stain)

**[VO]**
> Satisfactory ne tourne pas sur l'Unreal Engine standard : Coffee Stain a son propre fork, avec ses
> modifs. Donc on ne télécharge pas Unreal depuis l'Epic Games Launcher — on **clone le fork CSS
> depuis GitHub, et on le compile soi-même**. Ici c'est de l'UE 5.6.1.

**[ÉCRAN]** Le repo GitHub → lier son compte Epic à GitHub (**c'est le prérequis que tout le monde
rate**) → `Setup.sh`, `GenerateProjectFiles.sh`, build.
**[NOTE]** Timelapse de la compilation avec le temps réel affiché en incrustation. C'est LE moment
« va boire un café » de l'installation — le dire.

### Brique 2 — Le starter project (SML)

**[VO]**
> Deuxième brique : le **SatisfactoryModLoader**, ou SML. C'est à la fois le chargeur de mods et un
> projet Unreal prêt à l'emploi, avec les headers du jeu dedans. C'est ce qui me permet d'écrire du
> code qui parle aux classes de Satisfactory — les bâtiments, les créatures, le chat.
> Important : ce projet **n'est pas mon mod**. C'est l'atelier. Mon mod, c'est un dossier dedans,
> avec son propre dépôt git.

**[ÉCRAN]** Ouvrir l'arborescence : `Source/FactoryGame/` (lecture seule, les headers du jeu) vs
`Mods/HostilePlanet/` (mon code à moi).

### Brique 3 — La cross-compilation Windows (la brique bizarre)

**[VO]**
> Là c'est la partie qui n'existe pas dans les tutos Windows. Mon jeu est un binaire Windows qui
> tourne sous Proton. Donc mon mod doit être une **DLL Windows**. Sauf que je suis sous Linux.
> Solution : on installe le compilateur de Microsoft, MSVC, et on le fait tourner **dans Wine**. Unreal
> sait s'en servir si on lui donne le chemin dans une variable d'environnement.

**[ÉCRAN]** Montrer `UE_WINE_MSVC` dans `~/.profile`, puis un build qui produit un `.dll`.
**[NOTE]** Punchline possible : « du compilateur Microsoft, émulé sous Linux, pour modder un jeu
suédois. On est bien. » — et enchaîner vite, ne pas s'appesantir.

### Brique 4 — L'IDE

**[VO]** Rider, on ouvre le `.uproject`, ça marche. Section courte, 20 secondes.

### Brique 5 — Le jeu + le mod loader côté joueur

**[VO]**
> Il me faut aussi le **vrai jeu** pour tester. Chez moi c'est la version Epic, lancée par Heroic avec
> Proton. Et dans ce jeu, il faut installer SML côté joueur — ça se fait avec **ficsit-cli**, le
> gestionnaire de mods en ligne de commande.

**[ÉCRAN]** `ficsit` en action, puis le menu principal de Satisfactory avec le badge « modded ».
**[NOTE]** C'est le premier vrai jalon visuel de l'épisode : le jeu démarre en mode moddé. Marquer
le coup (petit son, petit texte à l'écran).

### Brique 6 — Alpakit, le bouton qui envoie tout dans le jeu

**[VO]**
> Dernière brique : **Alpakit**. C'est le plugin qui compile mon mod, cuit les assets, et les copie
> directement dans le dossier du jeu. C'est ma boucle de dev : je modifie mon code, je lance Alpakit,
> je relance le jeu, je teste. Et j'insiste sur un détail qui m'a coûté du temps : **il faut fermer le
> jeu avant**, sinon la DLL est verrouillée et le build échoue.

**[ÉCRAN]** Le script/bouton qui tourne, avec le log qui défile.

---

## 5. Le premier truc qui marche — 9:30 → 10:30

**[VO]**
> Bon. Après tout ça… je n'ai toujours rien codé. Alors le tout premier morceau de code du mod, c'est
> volontairement le plus bête possible : une commande de chat qui répond « pong ».
> Parce que tant que je n'ai pas vu **mon** code s'exécuter dans **le vrai jeu**, tout le reste, c'est
> de la théorie.

**[ÉCRAN]** Le fichier C++ de la commande, court, à l'écran quelques secondes. Puis Alpakit. Puis le
jeu qui se lance. Puis : on ouvre le chat, on tape `/hp`, **le mod répond.**

**[NOTE]** C'est LE plan de l'épisode. Ne pas le bâcler : zoom sur le chat, silence juste avant,
musique qui repart après. C'est la récompense de 10 minutes d'installation.

**[VO] Enchaîner tout de suite sur la méthode :**
> Et ce petit `/hp`, c'est en fait toute ma méthode de travail : **les cheats d'abord**. Chaque
> système du mod arrivera avec sa commande de triche pour le piloter à la main — `/threat set 50`,
> `/spawn runner`, `/nest attack`. Je prouve que le morceau marche tout seul avant de le brancher
> à la logique automatique. Ça évite de débugger trois systèmes en même temps.

---

## 6. Outro & teaser — 10:30 → 11:15

**[VO]**
> Voilà, l'atelier est monté. Prochain épisode : on rentre dans le vif — **les créatures**. Comment
> Satisfactory range ses bestioles, comment on en spawn à volonté, et pourquoi mes modèles custom
> ressemblent pour l'instant à des cubes.
>
> Le mod est open source, le lien est en description — le code, la doc, et même mes notes de galère.
> Si l'idée vous plaît, dites-moi en commentaire **ce que vous voudriez voir attaquer votre usine.**
> J'ai des idées, mais j'ai clairement pas les meilleures.

**[NOTE]** Un seul call to action. La question ouverte en commentaire vaut mieux qu'un « likez et
abonnez-vous ».

---

## Annexe A — Plan de tournage (les captures à faire)

À filmer avant montage, dans cet ordre :

- [ ] Gameplay : usine qui tourne (drone/plans larges) — pour le cold open et la section Threat.
- [ ] Gameplay : `/spawn runner 10` + course vers les mineurs — plan « attaque ».
- [ ] Hog qui broute à côté d'une méga-usine — plan « le monde s'en fout ».
- [ ] Timelapse de la compilation du moteur (avec chrono à l'écran).
- [ ] Arborescence du projet : `Source/FactoryGame/` vs `Mods/HostilePlanet/`.
- [ ] `UE_WINE_MSVC` dans `~/.profile` + un build qui sort une DLL.
- [ ] `ficsit` en ligne de commande + menu principal moddé.
- [ ] Alpakit qui tourne (log qui défile).
- [ ] **Le plan `/hp` dans le chat** — en refaire 3 prises, c'est le plan clé.
- [ ] `fastfetch` (specs machine).

## Annexe B — À mettre en description

- Lien du dépôt du mod + du starter project SML.
- Doc officielle du modding : <https://docs.ficsit.app/satisfactory-modding/latest/>
- La liste ordonnée des commandes d'installation (copiable), avec la mention explicite :
  **lier son compte Epic à GitHub avant de cloner le fork du moteur.**
- Config machine + version du driver GPU.

## Annexe C — Réserve (si l'épisode est trop court)

Trois anecdotes utilisables, chacune ~45 s. À garder sous le coude pour les prochains épisodes
si ce n'est pas nécessaire ici :

1. **Le driver NVIDIA désaligné.** L'éditeur crashe au démarrage avec `VK_ERROR_DEVICE_LOST` ; j'ai
   cherché des heures du côté des options de rendu. En vrai, une mise à jour automatique avait
   désynchronisé le driver côté kernel et côté userspace. Morale : sur Linux, quand *tout* le rendu
   casse d'un coup, suspecter le driver avant de suspecter son propre code.
2. **Les meshes du jeu sont des placeholders.** Les vrais assets de Coffee Stain ne sont pas
   distribués avec les outils de modding : dans l'éditeur, le sanglier est un cube. Ça marche
   correctement en jeu, mais ça veut dire qu'on ne peut pas « reskinner » une créature du jeu — un
   modèle custom, c'est mesh + squelette + animations from scratch dans Blender.
3. **Le gestionnaire de worktrees.** Je me suis fait un petit dashboard maison pour bosser sur
   plusieurs features en parallèle sans mélanger les builds. Sujet d'épisode à part entière.
