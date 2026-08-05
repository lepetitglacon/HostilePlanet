# Hostile Planet

> Un mod pour [Satisfactory](https://www.satisfactorygame.com/) où **le monde réagit à ton industrialisation**.
> La faune n'attaque pas parce qu'un minuteur l'a décidé — elle réagit parce que ton usine est
> devenue une menace pour la planète.

---

## Philosophie

Ce mod s'inspire des attaques de biters de **Factorio**, mais **ne cherche pas à les copier**.
Satisfactory est plus immersif, en 3D, avec une progression plus lente : des vagues d'attaques trop
fréquentes deviendraient vite pénibles et casseraient le rythme du jeu.

L'objectif est différent :

> **Faire évoluer le monde pour qu'il réagisse à l'industrialisation du joueur.**
> La guerre est une *conséquence de la pollution industrielle*, pas une mécanique permanente.

Ce n'est pas un tower defense. C'est une **guerre écologique**.

- **Au début** : le monde est sauvage, les créatures sont neutres — comme le Satisfactory actuel.
- **Puis l'usine grandit** : plus tu consommes d'énergie, produis, construis et exploites, plus tu
  génères un **Threat Level**.
- Les créatures finissent par considérer l'usine comme une menace.

---

## Le Threat Level

Un niveau de menace global, calculé à partir de l'empreinte industrielle du joueur :

```
Threat = Production
       + Consommation électrique
       + Nombre de bâtiments
       + Pollution
       + Temps de jeu
```

- **Il augmente** avec l'activité industrielle.
- **Il diminue** si l'usine s'arrête ou si certains bâtiments sont détruits.

Le Threat module l'intensité, la fréquence et la spécialisation des attaques.

---

## Les nids (le cœur du système)

Plutôt que des **vagues périodiques** artificielles, les attaques émergent de **nids** :

- Chaque nid **accumule des ressources** au fil du temps.
- Quand il estime avoir assez de force, il lance une **attaque ciblée**.
- Plus les infrastructures du joueur sont **proches** ou **perturbent son territoire**, plus cette
  décision arrive **vite**.
- **Détruire un nid** réduit durablement la pression dans une région ; en laisser plusieurs prospérer
  crée naturellement des offensives plus importantes.

Ce modèle rend les attaques moins mécaniques et donne un **vrai choix stratégique** :

1. investir dans des défenses,
2. partir en expédition pour éliminer des nids,
3. ou accepter un niveau de menace plus élevé.

Il s'intègre aussi bien mieux à l'exploration propre à Satisfactory qu'un simple minuteur de vagues.

### Pourquoi pas du spawn aléatoire ?

Le spawn aléatoire transforme les ennemis en simple **taxe** : le joueur ne comprend pas pourquoi
il est attaqué, ne peut pas agir sur la cause et ne peut pas planifier. Ça marche pour un survival,
pas pour un jeu d'automatisation où le plaisir vient de **comprendre les systèmes**. On finit par
« toutes les X minutes, une vague arrive » et le joueur construit juste plus de tourelles.

Les nids physiques inversent ça : l'industrie devient un moyen de produire des armes pour
**conquérir le monde**, pas seulement défendre son usine.

### Les nids évoluent

Les nids ne sont pas figés :

```
Petit nid  →  Moyen nid  →  Grand nid  →  Ruche
```

Chaque évolution :

- augmente le **rayon d'influence** ;
- génère **plus de mobs** ;
- **essaime** de nouveaux petits nids ;
- débloque de **nouveaux types d'ennemis**.

Un nid proche ne peut donc pas être ignoré éternellement.

### Les attaques ont une origine visible

Au lieu d'une « vague qui apparaît », le nid **détecte** (pollution, bâtiments proches) puis
**envoie un groupe** — que le joueur peut **voir sortir physiquement du nid** et suivre jusqu'à son
origine. Ça change tout dans la perception : l'attaque a une cause, et une adresse.

### La menace par nid

En plus du Threat global, chaque nid a son **niveau de menace local** :

| Niveau | Ce que le nid envoie |
|---|---|
| 1 | Scouts |
| 2 | Petites vagues |
| 3 | Créatures spécialisées |
| 4 | Créatures volantes |
| 5 | Raid massif |

Cette montée est **visible dans le monde** : végétation alien, spores, matière organique,
tentacules, bâtiments infectés. Le joueur *voit* qu'il faut agir avant que ça n'arrive.

---

## Exploration & structures aliens

Le monde contient plusieurs catégories de structures, du camp facile au donjon de fin de partie :

| Catégorie | Contenu | Récompense |
|---|---|---|
| **Petits nids** | Faciles, produisent les créatures de base | Sécuriser la zone |
| **Ruches** | Plusieurs entrées, défenses naturelles, mini-boss | Ressources aliens |
| **Structures alien** | Très rares, ne produisent pas forcément de mobs : laboratoire, usine biologique, tour de communication, portail — chacune avec sa mécanique propre | Technologies |
| **Forteresses** | Immenses donjons multi-salles, boss final | Loot majeur |

### Les boss vivent dans des structures

Pas de boss posé « au milieu de la map » : ils sont au fond d'une structure à traverser —
une vraie **expédition**.

```
Entrée → Salle 1 → Salle 2 → Générateur → Boss
```

### La boucle de progression

Les deux piliers (factory et exploration) se nourrissent mutuellement :

```
Construire l'usine → produire de meilleures armes → détruire des nids
      ↑                                                    │
      └── usine plus grande ← nouvelles technos ← ressources rares
                    (et les nouveaux nids deviennent plus dangereux)
```

### Le spawn : approche hybride

- **~95 % des ennemis** proviennent de nids, ruches ou structures aliens ; les raids **sortent
  réellement** de ces nids et se déplacent jusqu'à la base.
- Les **boss** vivent dans des structures uniques à explorer.
- Quelques **créatures errantes** (faune, prédateurs, patrouilles) existent sans nid, pour que
  l'exploration reste vivante même dans une zone nettoyée.
- Des **événements exceptionnels** (migration, météorite alien, éruption biologique…) peuvent
  ponctuellement faire apparaître des ennemis hors nid, pour renouveler le gameplay sans casser
  la cohérence.

### Ce qu'on évite

- Des ennemis qui apparaissent **derrière le joueur**.
- Des vagues « magiques » **sans origine**.
- Des nids qui **réapparaissent au même endroit** juste après leur destruction.
- Une difficulté qui se résume à des **sacs à PV**.

---

## Les phases de la partie

| Phase | Nom | Ce qui se passe |
|---|---|---|
| **1** | Exploration | Aucune attaque. Le joueur découvre la map. Comme actuellement. |
| **2** | Harcèlement | Quelques scouts (ex. 2 chiens, 1 crabe, 1 sanglier) attaquent une petite structure extérieure. *« Il faudrait peut-être protéger mes mineurs. »* → découverte des tourelles. |
| **3** | Colonisation | Les colonies proches deviennent hostiles. Des groupes (~10 mobs, plusieurs directions) **priorisent les générateurs**. Le joueur construit murs et tours. |
| **4** | Guerre | Les créatures **se spécialisent** (voir rôles ci-dessous). Il faut mixer les défenses. |
| **5** | Cataclysme | La planète répond : énormes essaims, **boss**, attaques coordonnées. |

---

## Les biomes = des factions

Chaque biome a sa propre faune, donc ses propres menaces. Les attaques dépendent du **biome**, du
**niveau industriel** et de la **distance**.

| Biome | Faction |
|---|---|
| Grass Fields | Animaux faibles |
| Rocky Desert | Créatures rapides |
| Northern Forest | Insectes |
| Swamp | Créatures toxiques |
| Dune Desert | Monstres géants |
| Red Jungle | Très agressifs |

---

## Les ennemis — des rôles, pas juste plus de PV

L'idée n'est pas d'augmenter bêtement les points de vie, mais de créer des **rôles** qui forcent à
diversifier les défenses.

| Rôle | Comportement |
|---|---|
| **Scout** | PV faible, très rapide |
| **Tank** | Très lent, ~10× PV |
| **Runner** | Extrêmement rapide |
| **Flying** | Ignore / contourne les murs |
| **Burrower** | Passe sous les murs, apparaît derrière les défenses |
| **Acid** | Détruit les bâtiments |
| **EMP** | Neutralise / désactive les tours |
| **Bomber (Suicide)** | Explose au contact |
| **Healer** | Soigne les autres créatures |
| **Commander** | Buffe le groupe |

Certains mobs sont **résistants à certains types d'attaque** → chaque défense a ses forces et faiblesses.

---

## Économie de guerre

Une véritable **nouvelle chaîne industrielle**, avec sa propre logistique (chaque tourelle consomme une
munition différente).

```
Iron → Steel → Gun Barrel → Turret
Copper → Powder → Ammo
```

Puis montée en gamme des munitions :

- Explosive Ammo
- Incendiary
- Armor Piercing
- EMP
- Missiles
- Laser Cells
- Plasma
- …

### La tourelle est un bâtiment de production, pas une déco

C'est le point de bascule du design : une tourelle n'est **pas** un mur qui tire gratuitement, c'est
une **machine d'usine** (au sens Satisfactory) — dérivée de la même base que le Constructor. Elle a
donc, nativement :

- une **entrée** : un tapis lui amène des **munitions** (son stock interne se vide à chaque tir) ;
- une **sortie** : elle recrache les **douilles vides** sur un autre tapis ;
- une **consommation d'énergie** : plus de munition ou plus de courant ⇒ plus de tir.

Une tourelle sans alimentation n'est donc pas un bâtiment « posé une fois pour toutes » mais un poste
qu'il faut **brancher à la chaîne logistique** — exactement la tension qu'on veut : défendre coûte de
la production, et sous pression (Threat élevé) la conso de munitions explose.

### La boucle des douilles : rien ne se perd

Les douilles éjectées ne sont pas un déchet, ce sont **80 % d'une munition neuve**. On les renvoie
dans un Constructor (ou une machine dédiée) pour les **recycler** :

```
Douille vide + Poudre  →  Munition        (recyclage : récupère la douille, recoûte juste la charge)
```

Conséquence voulue :

- **Boucle quasi fermée** en régime calme : on ne rachète que la poudre, pas l'enveloppe métallique.
- **Fuite sous le feu** : une partie des douilles tombe *hors du tapis* / part avec les cadavres (ou
  le recyclage a un rendement < 100 %), donc une défense intense **consomme du métal net** et force à
  garder une production de munitions vive. C'est le robinet économique de la difficulté.
- Montée en gamme naturelle : chaque type de munition (Explosive, Incendiary, AP…) a **sa** douille et
  **son** recyclage, donc sa propre sous-chaîne logistique.

```
                 ┌───────────────── tapis munitions ─────────────────┐
   Poudre ─▶ [ Constructor: recyclage ] ─▶ Munition ─▶ [ TOURELLE ] ─▶ tir
                 ▲                                          │
                 └────────────── tapis douilles ◀───────────┘  (avec pertes)
```

> **État d'implémentation.** La tourelle est déjà un bâtiment de production (entrée munitions / sortie
> douilles, consommation à chaque tir). Restent à finaliser : le branchement des connecteurs de tapis
> (position à ajuster en jeu), la conso d'énergie, et l'équilibrage du rendement de recyclage.

---

## Les bâtiments

### Tourelles (progression)
Mitrailleuse → Canon → Lance-flammes → Laser → Missiles → Artillerie → Railgun

### Supports
- Radar / Détecteur
- Mur / Mur renforcé / Porte
- Projecteur
- Réparateur automatique
- Bouclier énergétique
- Stock de munitions
- Convoyeur de munitions

---

## Nom du mod

Le nom évoque la **réaction du monde**, pas le tower defense : **Hostile Planet**.

<details>
<summary>Autres pistes de noms envisagées</summary>

**Immersifs** : Planetary Resistance, Industrial Reckoning, Nature Strikes Back, The Awakening,
Planet Under Siege, Adaptive Wildlife, Planetfall Defense
**Style Satisfactory** : Hostile Expansion, Factory Under Siege, FICSIT Defense Initiative,
FICSIT War Protocol, Planet Defense Program
**Marquants** : Planetfall, Overrun, Extinction Protocol, War for Massage-2(A-B)b, Siege
</details>

---

## État du projet

🚧 **Concept / pré-production.** Ce README décrit la vision. L'implémentation démarre.

### Roadmap indicative
- [ ] Système de **Threat Level** (calcul + persistance)
- [ ] Système de **nids** (accumulation, décision d'attaque, destruction)
  - [ ] Brique technique : **nid buildable** réutilisant `AFGCreatureSpawner` — plan dans
        [docs/nid-buildable-spawner.md](docs/nid-buildable-spawner.md)
  - [ ] Évolution des nids (petit → moyen → grand → ruche) + menace locale par nid
- [ ] **Exploration** : ruches, structures alien, forteresses, boss dans des structures
- [ ] Ciblage IA (priorité générateurs / structures)
- [ ] Première tourelle + première munition (chaîne `Iron → … → Turret`)
- [ ] 2-3 rôles d'ennemis (Scout, Tank, Flying)
- [ ] Phases 1→3
- [ ] Factions par biome
- [ ] Boss / phase Cataclysme

---

## Développement

> 🛠️ **Tout le guide dev est dans [DEV.md](DEV.md)** : règle d'or **code-first** (le max en C++,
> le min en Blueprint, pour éviter les rebuilds éditeur), boucle de dev, commandes de cheat,
> détails complets de l'installation (moteur, msvc-wine, ficsit-cli, jeu Heroic/Proton) et
> dépannage GPU Linux/Proton.

- **Mod reference** : `HostilePlanet`
- **Type** : Blueprint + C++ (GameFeature)
- **Dépendance** : SML `^3.12.0` — **Version du jeu** : `>=491125`

Ce dépôt contient **uniquement le mod**. Il se place dans le starter project SML sous
`Mods/HostilePlanet/`.

### Mise en place
1. Environnement de modding Satisfactory fonctionnel (moteur CSS + SML + Wwise).
2. Cloner ce dépôt dans `SatisfactoryModLoader/Mods/HostilePlanet`.
3. Ouvrir `FactoryGame.uproject` dans l'éditeur Unreal → le module se compile automatiquement.
   (Sur Linux, pour un simple changement de code : `alpakit.sh`, sans ouvrir l'éditeur — voir
   [DEV.md](DEV.md).)

### Packaging
Via le panneau **Alpakit** de l'éditeur (bouton *Alpakit!*) → produit le `.smod` installable par le
Satisfactory Mod Manager.

### Structure
- `Source/HostilePlanet/` — module C++ (`.Build.cs`, `Public/`, `Private/`)
- `Content/` — assets Blueprint (dont le `GameFeatureData`)
- `Config/` — configuration du plugin
- `Resources/Icon128.png` — icône du mod
- `docs/` — documentation et outils du mod :
  [`Mob_Hierarchy_Guide.md`](docs/Mob_Hierarchy_Guide.md) (hiérarchie des créatures du jeu),
  [`blender_satisfactory_mob.py`](docs/blender_satisfactory_mob.py) (générateur de quadrupède riggé
  pour UE5, à lancer dans Blender)
- `*.sh` — scripts de build / packaging / éditeur (détaillés dans [DEV.md](DEV.md))

> ℹ️ Tout ce qui concerne le mod (code, docs, scripts, assets) vit **dans ce dossier**. On ne
> modifie jamais les fichiers du starter project (`Source/FactoryGame/`, `Content/FactoryGame/`) :
> ce sont des références en lecture seule dont on hérite.

## Licence
À définir.
