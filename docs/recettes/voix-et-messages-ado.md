# Recette — Voix d'ADO (contrepartie masculine d'ADA)

> **Objectif** : produire les répliques vocales d'ADO et les faire parler en jeu, de la génération TTS jusqu'au message affiché dans le HUD.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-08

## Cible de cette première passe

Une seule réplique, de bout en bout, pour valider toute la chaîne :

> **ADO_Intro** — « Hello, my name is ADO, Autonomous Defense Orchestrator. I'll need a little setup
> before I can be operational. »

Elle se déclenche **5 secondes après le début d'une partie**, avec le logo d'ADO dans la popup et la
voix. Tant qu'elle ne marche pas, inutile d'en générer trente : les étapes 1 à 20 se suivent avec
cette seule ligne, puis on rejoue les étapes 5 à 13 pour les suivantes.

Worktree visé : `integrity-v03` (celui qui est monté sur `Mods/HostilePlanet` au moment de l'écriture).

## Contexte

ADA n'est pas doublée par une actrice : ses répliques sont générées par l'API **Google Cloud
Text-to-Speech**, voicebank `en-US-Wavenet-C`, pitch `-1.2`, avec un modulateur et un chorus légers
par-dessus. C'est écrit dans la doc de modding officielle
([AdaMessages.md:100](sml-dev-docs/pages/Satisfactory/AdaMessages.md)).

ADO étant présenté comme la contrepartie d'ADA, on veut qu'il sonne comme **le même système avec une
autre voix**, pas comme un personnage venu d'un autre jeu. D'où le choix de rester sur le même moteur
avec une voicebank masculine de la même famille.

Le pipeline moteur est indépendant du choix de voix : Satisfactory passe par **Wwise**, et une
réplique parlée est un data asset **`UFGMessage`** qui pointe vers un Audiokinetic Event.

Hors périmètre : le doublage d'autres personnages, les bruitages de créatures/bâtiments (ceux-là
demandent en plus de l'atténuation 3D, voir [Audio.md](sml-dev-docs/pages/Satisfactory/Audio.md)).

## Décisions

| Choix | Retenu | Alternative écartée |
|---|---|---|
| Moteur TTS | Google Cloud TTS, `en-US-Wavenet-D` (masculin grave) | Kokoro / Chatterbox en local : très bonne qualité, gratuit et hors-ligne, mais timbre visiblement étranger à l'univers du jeu à côté d'ADA |
| Pitch | `-1.2` comme ADA, à réajuster à l'oreille | pitch neutre : ADO sonne alors moins « système » |
| Post-traitement | modulateur + chorus légers | traitement radio lourd : ADA en a très peu, en rajouter casse la parenté |

**Voix arrêtée le 2026-08-08 : `en-US-Wavenet-D`.** C'est le défaut du script
[tts_ado.sh](tts_ado.sh) ; toutes les répliques d'ADO sortent de cette voix, y compris celles
regénérées plus tard — changer de voix en cours de route casserait la continuité du personnage.
`en-US-Wavenet-B` (plus claire) et `en-US-Neural2-D` restent les repli si le rendu déçoit à l'usage.

> 💡 **Licences** — le mod est distribué publiquement, donc ça compte. L'audio produit par Google
> Cloud TTS est utilisable dans un produit distribué (c'est ce que fait Coffee Stain). Kokoro
> (Apache 2.0) et Chatterbox (MIT) le permettent aussi. À éviter : les voix Piper dérivées de MLS
> (certaines en CC BY-SA, virale), le clonage de la voix d'une personne réelle, et surtout la
> réutilisation des `.wem` d'ADA extraits du jeu — c'est de la redistribution d'assets Coffee Stain.

## Prérequis

État réel de la machine, vérifié le 2026-08-08 :

| Prérequis | État | Si absent |
|---|---|---|
| Worktree monté sur la bonne branche | `Mods/HostilePlanet` → `hp-worktrees/integrity-v03` | `curl -s localhost:7799/api/state \| jq` (manager à lancer) |
| `wine` | ✅ wine-10.0 | — |
| Wwise Authoring | ✅ `~/.cache/wwise-cli/wwise/2023.1.14.8770/Authoring/x64/Release/bin/Wwise.exe` | `wwise-cli download`, voir [LinuxSetup.md](sml-dev-docs/pages/Linux/LinuxSetup.md) |
| Projet Wwise du starter | ✅ `SatisfactoryModLoader_WwiseProject/` | idem |
| `curl` + `python3` (tout ce qu'il faut pour appeler l'API) | ✅ | — |
| `aplay` (écoute des WAV) | ✅ | — |
| `ffmpeg` (post-traitement, **étape 6 seulement**) | ❌ absent | `sudo apt install ffmpeg` — non bloquant pour la première passe |
| API Cloud Text-to-Speech activée | ✅ sur le projet `trusty-spanner-466414-f9` (« n8n project »), vérifié le 2026-08-08 | — |
| Facturation | ✅ essai gratuit, 263 € de crédit jusqu'au 07/11/2026 | — |
| Clé API pour appeler le TTS | ❌ à créer | étape 3 |

Le quota gratuit Google est de 1 M de caractères/mois en WaveNet : la totalité des répliques d'ADO
tient très largement dedans, la carte bancaire n'est demandée que pour ouvrir le compte.

## Étapes

### Étape 1 — Écrire les répliques dans un fichier source versionné

Le texte envoyé au TTS n'est pas toujours le texte affiché en sous-titre (voir étape 2). Il faut donc
garder les deux, sous git, sinon impossible de régénérer une réplique cohérente dans six mois.

Créer [docs/voix_ado.tsv](voix_ado.tsv) avec trois colonnes séparées par des tabulations :
identifiant, texte parlé (celui donné au TTS), texte affiché (le sous-titre).

```
ADO_Intro	Hello, my name is Ado, Autonomous Defense Orchestrator. I'll need a little setup before I can be operational.	Hello, my name is ADO, Autonomous Defense Orchestrator. I'll need a little setup before I can be operational.
ADO_Siege_Incoming	Warning. Hostile signatures converging on your fixit facility.	Warning. Hostile signatures converging on your FICSIT facility.
ADO_Threat_Rising	Threat level rising. Recommend immediate defensive posture.	Threat level rising. Recommend immediate defensive posture.
```

Pour la première passe, ne garder que la ligne `ADO_Intro`.

**Résultat attendu** : un fichier TSV, une ligne par réplique, sans ligne vide finale.

> 💡 Convention de nommage : `ADO_<Système>_<Événement>`. Elle se propage jusqu'au nom du WAV, de
> l'Event Wwise et du data asset — garder le même identifiant partout évite de tenir une table de
> correspondance.

### Étape 2 — Adapter la prononciation des noms propres

Le TTS bute sur les noms inventés. La doc officielle donne l'exemple : écrire **`fixit`** pour que
« FICSIT » se prononce correctement, tout en affichant « FICSIT » en sous-titre.

Passer les répliques en revue et corriger dans la colonne « texte parlé » uniquement. Cas attendus
sur HostilePlanet : `FICSIT` → `fixit`, et le nom **ADO**.

ADA se prononce comme un prénom, pas épelée. ADO doit suivre la même règle, d'où `Ado` en colonne 2
et `ADO` en colonne 3. Si le TTS sort « ah-dou », essayer `Aydo` ; s'il faut au contraire l'épeler,
`A.D.O.`. C'est le seul point à trancher à l'oreille sur cette réplique.

**Résultat attendu** : colonne 2 et colonne 3 divergent sur les noms propres, et seulement là.

### Étape 3 — Obtenir une clé API pour le TTS

État constaté le 2026-08-08 dans la console (compte `estebangagneur03@gmail.com`) :

| Projet | ID | API Text-to-Speech | Facturation |
|---|---|---|---|
| **n8n project** | `trusty-spanner-466414-f9` | ✅ **activée** | ✅ essai gratuit, 263 € de crédit, jusqu'au 07/11/2026 |
| My First Project | `project-3b375b57-b454-4039-9d9` | ❌ | ❌ aucun compte de facturation |
| Zombie3D | `zombie3d` | ❌ | ❌ |

C'est donc **`n8n project`** qu'on utilise. Le nom ne colle pas au sujet, mais c'est le seul projet
avec une facturation active, et le TTS restera de toute façon dans le quota gratuit.

**Pas besoin de créer une application, ni un compte de service, ni un fichier JSON.** L'API TTS
accepte une simple clé API :

1. Aller sur **APIs & Services → Credentials** :
   `https://console.cloud.google.com/apis/credentials?project=trusty-spanner-466414-f9`
2. Bouton **`+ Create credentials`** en haut → **`API key`**.
3. La clé s'affiche dans une popup. Cliquer **`Edit API key`** (ou `Restrict key`), puis dans
   **API restrictions**, choisir `Restrict key` et cocher **Cloud Text-to-Speech API** uniquement.
   Sauvegarder. Sans cette restriction, la clé donne accès à toutes les API du projet.
4. Copier la clé dans le terminal — **jamais dans le dépôt**, jamais dans un fichier versionné :

```bash
export GOOGLE_TTS_KEY='colle_ta_cle_ici'
```

Vérifier qu'elle marche en listant les voix anglaises disponibles :

```bash
curl -s "https://texttospeech.googleapis.com/v1/voices?languageCode=en-US&key=$GOOGLE_TTS_KEY" | python3 -c "import sys,json;[print(v['name'], v['ssmlGender']) for v in json.load(sys.stdin)['voices']]" | sort
```

**Résultat attendu** : une liste de plusieurs centaines de lignes, dont `en-US-Wavenet-D MALE`. Si la
réponse contient `API_KEY_SERVICE_BLOCKED`, la restriction de l'étape 3.3 ne couvre pas le TTS ; si
elle contient `PERMISSION_DENIED`, l'API n'est pas activée sur le projet de la clé.

> 💡 **Tout faire depuis le navigateur, sans clé** : la console a un Cloud Shell (icône terminal en
> haut à droite) où `gcloud` est déjà authentifié. Un
> `curl -H "Authorization: Bearer $(gcloud auth print-access-token)"` sur le même endpoint marche
> sans clé API, et le menu `⋮ → Download` de Cloud Shell rapatrie le WAV. Pratique pour un essai,
> pénible pour générer 30 répliques — d'où la clé API pour le travail en local.

> 💡 **Repli si tu ne veux pas ouvrir de compte tout de suite** : générer la réplique sur
> [ttsfree.com](https://ttsfree.com/text-to-speech/) (voix `en-US-Standard-C`, la cousine sans
> WaveNet de la voix d'ADA ; choisir une voix masculine `en-US-Standard-B` ou `-D` pour ADO), coller
> la colonne 2 du TSV, télécharger le MP3, puis le convertir au format attendu par Wwise — `ffmpeg`
> n'étant pas installé, GStreamer fait le travail :
>
> ```bash
> mkdir -p /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs/voix_ado_wav && gst-launch-1.0 filesrc location=$HOME/Téléchargements/ado_intro.mp3 ! decodebin ! audioconvert ! audioresample ! audio/x-raw,format=S16LE,channels=1,rate=48000 ! wavenc ! filesink location=/home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs/voix_ado_wav/ADO_Intro.wav
> ```
>
> Le rendu est audiblement moins bon que WaveNet : bon pour valider la plomberie, à regénérer
> proprement ensuite. Dans ce cas, sauter les étapes 4 à 6 et reprendre à l'étape 7.

### Étape 4 — Choisir la famille de voix

Le paramètre qui décide du réalisme n'est pas un « modèle » à part : c'est le **nom de la voix**,
dont le préfixe désigne la famille. Toutes sortent du même endpoint `text:synthesize`.

| Famille | Exemple de nom | Rendu | `pitch` accepté | Coût |
|---|---|---|---|---|
| Standard | `en-US-Standard-D` | robotique, daté | oui | le moins cher, 4 M caractères/mois offerts |
| **WaveNet** | **`en-US-Wavenet-D`** | naturel — **c'est la famille d'ADA** | **oui** | 1 M caractères/mois offerts |
| Neural2 | `en-US-Neural2-D` | un cran au-dessus de WaveNet | oui | ≈ WaveNet |
| Studio / Chirp 3 HD | `en-US-Chirp3-HD-*` | le plus humain aujourd'hui, intonation vivante | **non** | plus cher, quota gratuit plus petit |

Pour ADO, **WaveNet reste le bon choix**, pour deux raisons :

- c'est ce que Coffee Stain utilise pour ADA ; une voix Chirp 3 HD sonnerait *plus* humaine
  qu'ADA, ce qui est exactement le contraire de l'effet voulu — ADO est un système, pas un acteur ;
- Chirp 3 HD n'accepte pas le paramètre `pitch`, or c'est lui qui donne le `-1.2` d'ADA.

Le tarif et les quotas exacts par famille sont dans l'onglet `Pricing` de la page produit de l'API.

**Les voix masculines en-US, famille par famille** (une voix = un timbre, la lettre n'a pas d'autre
sens ; `A`…`J` désignent le même locuteur d'une famille à l'autre) :

| Famille | Voix masculines | Remarque |
|---|---|---|
| Standard | `en-US-Standard-A`, `-B`, `-D`, `-I`, `-J` | robotique, à éviter sauf effet voulu |
| **WaveNet** | **`en-US-Wavenet-A`, `-B`, `-D`, `-I`, `-J`** | famille d'ADA — `-D` est la plus grave, `-B` la plus claire |
| Neural2 | `en-US-Neural2-A`, `-D`, `-I`, `-J` | même timbre que WaveNet en mieux articulé |
| Studio | `en-US-Studio-Q` | voix de narration, quota gratuit plus petit |
| News | `en-US-News-N` | ton présentateur radio |
| Casual / Polyglot | `en-US-Casual-K`, `en-US-Polyglot-1` | ton décontracté, peu « système » |
| Chirp 3 HD | noms propres : `en-US-Chirp3-HD-Charon`, `-Achird`, `-Algenib`… | ni SSML, ni `pitch`, ni vitesse |

La liste qui fait foi est celle du projet, pas celle-ci — pour n'afficher que les voix masculines :

```bash
curl -s "https://texttospeech.googleapis.com/v1/voices?languageCode=en-US&key=$GOOGLE_TTS_KEY" | python3 -c "import sys,json;[print(v['name']) for v in json.load(sys.stdin)['voices'] if v['ssmlGender']=='MALE']" | sort
```

**Rien à faire à cette étape : la voix est arrêtée, c'est `en-US-Wavenet-D`** (décision du
2026-08-08, voir `Décisions`). C'est déjà le défaut du script [docs/tts_ado.sh](tts_ado.sh), donc
l'étape 5 s'exécute telle quelle.

Pour réécouter des candidates avant de revenir sur ce choix — et seulement dans ce cas :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && for v in en-US-Wavenet-D en-US-Wavenet-B en-US-Neural2-D; do VOICE=$v ./tts_ado.sh "essai_$v" "Hello, my name is Ado, Autonomous Defense Orchestrator. I'll need a little setup before I can be operational."; done
```

```bash
for f in /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs/voix_ado_raw/essai_*.wav; do echo "$f"; aplay -q "$f"; done
```

> 💡 Les fichiers `essai_*.wav` sont des brouillons : ne pas les importer dans Wwise, et les
> supprimer avant l'étape 8 pour ne pas les glisser par mégarde dans le dossier virtuel du mod.

### Étape 5 — Générer toutes les répliques

Le script [docs/tts_ado.sh](tts_ado.sh) fait le travail : il lit le TSV, appelle l'API pour chaque
ligne et écrit les WAV dans `docs/voix_ado_raw/`. Il ne dépend que de `curl` et `python3`, et lit la
clé dans `GOOGLE_TTS_KEY` — elle n'est écrite nulle part dans le dépôt.

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && ./tts_ado.sh
```

Trois usages, selon le besoin :

| Commande | Effet |
|---|---|
| `./tts_ado.sh` | toutes les répliques du TSV |
| `./tts_ado.sh ADO_Intro` | seulement celle-là (c'est le cas de la première passe) |
| `./tts_ado.sh essai "Hello there."` | un texte libre, sans toucher au TSV |

La voix se change sans éditer le script : `VOICE=en-US-Neural2-D ./tts_ado.sh ADO_Intro`.

**Résultat attendu** : un dossier `docs/voix_ado_raw/` contenant un WAV par ligne du TSV, une ligne
imprimée par fichier.

### Étape 6 — Appliquer le modulateur et le chorus *(facultatif à la première passe)*

Le traitement d'ADA est léger. Rester discret : un chorus court et une très légère modulation
suffisent à donner le côté « voix de système ».

`ffmpeg` n'est pas installé sur cette machine. Deux options :

```bash
sudo apt install ffmpeg
```

…ou sauter le traitement pour cette première passe — la sortie de Google TTS est déjà en mono
48 kHz 16 bits, donc directement importable dans Wwise :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && mkdir -p voix_ado_wav && cp voix_ado_raw/*.wav voix_ado_wav/ && echo "copie brute, sans traitement"
```

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && mkdir -p voix_ado_wav && for f in voix_ado_raw/*.wav; do ffmpeg -y -loglevel error -i "$f" -af "chorus=0.6:0.9:50:0.4:0.25:2,tremolo=f=6:d=0.08,alimiter=limit=0.95" -ar 48000 -ac 1 -sample_fmt s16 "voix_ado_wav/$(basename "$f")"; done && echo "traitement terminé"
```

Comparer avant/après sur une réplique :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && aplay voix_ado_raw/ADO_Siege_Incoming.wav && aplay voix_ado_wav/ADO_Siege_Incoming.wav
```

**Résultat attendu** : `voix_ado_wav/` contient les mêmes fichiers, en **mono, 48 kHz, 16 bits** —
le format que Wwise attend en source. La différence à l'oreille doit être subtile ; si l'effet
s'entend nettement, baisser `d=0.08` à `d=0.04` dans `tremolo`.

> 💡 Si l'oreille hésite, c'est bon signe : sur ADA le traitement représente environ 10 % du rendu,
> le reste c'est la voicebank.

### Étape 7 — Ouvrir Wwise Authoring

Wwise Authoring est une application Windows ; sur cette machine elle tourne sous Wine.

```bash
wine ~/.cache/wwise-cli/wwise/2023.1.14.8770/Authoring/x64/Release/bin/Wwise.exe
```

Au démarrage, ouvrir le projet existant
`/home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/SatisfactoryModLoader_WwiseProject.wproj`.

Si une fenêtre annonce `No valid license key found. Wwise will run in Trial mode.`, cliquer `Close`
en bas à droite — c'est normal et sans conséquence à ce volume.

**Résultat attendu** : la fenêtre principale de Wwise s'ouvre, avec le panneau **Project Explorer** à
gauche. Si Wine plante au lancement, voir Pièges.

### Étape 8 — Importer les WAV dans Wwise

En haut, menu `Layout -> Designer`. Dans le **Project Explorer** (à gauche), sélectionner l'onglet
**Audio**.

Déplier `Actor-Mixer Hierarchy -> Default Work Unit`. Clic droit sur `Default Work Unit`, puis
`New Child -> Virtual Folder`, et la nommer **`HostilePlanet`** (le mod reference — c'est la
convention de la doc officielle, et ça évite les collisions avec d'autres mods).

Glisser-déposer le contenu de `docs/voix_ado_wav/` dans ce dossier virtuel. La fenêtre
`Audio File Importer` s'ouvre : vérifier que le mode d'import est **`Create New Objects`** et que la
destination est bien `HostilePlanet`, puis cliquer `Import`.

**Résultat attendu** : sous `Actor-Mixer Hierarchy -> Default Work Unit -> HostilePlanet`, un objet
Sound par réplique, nommé comme le WAV. Double-cliquer l'un d'eux et appuyer sur la barre d'espace
doit le jouer.

### Étape 9 — Créer un Event Play par réplique

Toujours dans l'onglet **Audio** du Project Explorer, clic droit sur une réplique →
`New Event -> Play`.

Répéter pour chaque réplique.

Vérifier ensuite dans l'onglet **Events** du Project Explorer : on doit voir un `Play_ADO_...` par
réplique. Double-cliquer l'un d'eux et noter, dans le panneau central :

- l'**Event ID** (à comparer avec Unreal à l'étape 13) ;
- la case **Inclusion** cochée ;
- la cible pointant bien sur la bonne réplique.

**Résultat attendu** : autant d'Events `Play_ADO_*` que de répliques, tous avec Inclusion cochée.

### Étape 10 — Créer le Soundbank du mod

Menu `Layouts -> SoundBanks`. Dans le Project Explorer, onglet **SoundBanks**.

Clic droit sur `Default Work Unit` → `New Child -> SoundBank`, la nommer
**`HostilePlanet_Soundbank`**.

Double-cliquer le Soundbank : il s'ouvre dans une fenêtre séparée. Laisser cette fenêtre ouverte,
revenir à la fenêtre principale, aller dans l'onglet **Events** du Project Explorer, et glisser le
dossier virtuel `HostilePlanet` dans la fenêtre du Soundbank.

Dans la fenêtre du Soundbank, onglet `Edit` : vérifier que tous les Events y figurent.

**Résultat attendu** : l'onglet `Edit` liste tous les `Play_ADO_*`.

### Étape 11 — Rendre le projet Wwise lisible par l'éditeur Linux

**À faire une seule fois, avant la première génération.** Le projet Wwise du starter est réglé pour
Windows uniquement, sur les deux points que l'intégration Unreal exige. Tant qu'ils ne sont pas
corrigés, les banques se génèrent très bien mais Unreal ne voit rien et `Play Event` reste muet.

**11.1 — Métadonnées JSON, et leur contenu.** Le projet ne produit que du **XML**
(`SoundbanksInfo.xml`), or l'intégration Unreal ne lit que le **JSON**. Et le JSON par défaut ne
suffit pas : l'intégration exige quatre informations optionnelles, sans lesquelles elle rejette la
plateforme entière (`Requires "Object GUID" Metadata`, etc.) et le **cook échoue**.

Menu **`Project` → `Project Settings...`** → onglet **`SoundBanks`**. Cocher les cinq cases :

| Case dans Wwise | Propriété dans le `.wproj` | Sans elle |
|---|---|---|
| `Generate JSON metadata` | `GenerateSoundBankJSON` | Unreal ne voit aucune métadonnée |
| `Print Object GUID` | `SoundBankGeneratePrintGUID` | `Requires "Object GUID" Metadata` |
| `Print Object Path` | `SoundBankGeneratePrintPath` | `Requires "Object Path" Metadata` |
| `Max attenuation` | `SoundBankGenerateMaxAttenuationInfo` | `Requires "Max Attenuation" Metadata` |
| `Estimated duration` | `SoundBankGenerateEstimatedDuration` | `Requires "Estimated Duration" Metadata` |

Vérification depuis un terminal — les cinq doivent être à `True` :

```bash
python3 -c "
import re
t = open('/home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/SatisfactoryModLoader_WwiseProject.wproj').read()
for n in ('GenerateSoundBankJSON','SoundBankGeneratePrintGUID','SoundBankGeneratePrintPath','SoundBankGenerateMaxAttenuationInfo','SoundBankGenerateEstimatedDuration'):
    print(n, set(re.findall(r'<Property Name=\"'+n+r'\" Type=\"bool\">\s*<ValueList>\s*<Value>([^<]*)', t)))
"
```

**11.2 — Plateforme Linux.** L'éditeur tourne sous Linux : la base de données Wwise d'Unreal cherche
un dossier `GeneratedSoundBanks/Linux/`, et le projet ne déclare que `Windows`. Dans le log de
l'éditeur, ça donne `Could not find platform Linux in Generated Directory`.

Menu **`Project` → `Platform Manager...`** → bouton **`Add...`** → choisir **`Linux`** dans la liste
des plateformes de base, laisser le nom `Linux` → `OK`, puis `OK` pour fermer le manager.

Revenir dans `Project Settings → SoundBanks` : le sélecteur de plateforme en haut de la fenêtre
propose maintenant `Linux`. **Cocher `Generate JSON metadata` pour Linux aussi** — le réglage est
par plateforme.

Enfin **sauvegarder le projet Wwise** (`Ctrl+S`, ou `File → Save Project`) : tant que ce n'est pas
fait, les réglages ne vivent qu'en mémoire et la prochaine génération repart en XML seul.

**Résultat attendu**, vérifiable depuis un terminal :

```bash
grep -c "<Platform Name=\"Linux\"" /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/SatisfactoryModLoader_WwiseProject.wproj
```

Doit renvoyer `1` (et non `0`). Les valeurs de `GenerateSoundBankJSON` doivent être passées à
`True` :

```bash
grep -A 2 "GenerateSoundBankJSON" /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/SatisfactoryModLoader_WwiseProject.wproj | grep "<Value>"
```

> ⚠️ **On ne peut pas se contenter de « je testerai en jeu ».** Les banques du `.pak` sont bien
> celles de `Windows` (le jeu tourne sous Proton), mais c'est la base de données **de la plateforme
> de l'éditeur** qui remplit l'asset Audiokinetic Event à sa création (étape 13). Sans plateforme
> `Linux`, cet asset se crée **vide**, et un asset vide ne joue rien — ni dans l'éditeur, ni en jeu.
>
> Si `Linux` n'apparaît pas dans le Platform Manager, il reste à saisir les champs à la main dans le
> Details de l'asset (`Wwise Short ID` = `761241311`, `Wwise Name` = `Play_ADO_Intro`) — à condition
> qu'ils soient éditables dans cette version de l'intégration, ce qui n'a pas été vérifié ici.

### Étape 12 — Générer les Soundbanks

**En ligne de commande, sans ouvrir Wwise** — `WwiseConsole` tourne sous wine comme l'application
graphique, lit les réglages de l'étape 11 et génère toutes les plateformes :

```bash
cd /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject && wine ~/.cache/wwise-cli/wwise/2023.1.14.8770/Authoring/x64/Release/bin/WwiseConsole.exe generate-soundbank SatisfactoryModLoader_WwiseProject.wproj
```

La sortie se termine par `Process completed successfully.` Les lignes `err:winediag:ntlm_check_version`
au début sont du bruit wine, sans conséquence.

C'est la méthode à privilégier une fois les réglages faits : elle évite le cycle
« ouvrir Wwise sous wine → cliquer → fermer » à chaque nouvelle réplique.

**Depuis l'interface**, si Wwise est déjà ouvert : Project Explorer, onglet **SoundBanks**, clic
droit sur le dossier de plus haut niveau → `Generate SoundBank(s) for all platforms`.

**Résultat attendu** : une fenêtre de log sans erreur bloquante, et des fichiers frais dans
`SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/Windows/`, **dont des `.json`** :

```bash
ls -la --time-style=+%H:%M /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/Windows/
```

On doit y voir `HostilePlanet_Soundbank.bnk`, `Init.bnk`, et surtout `SoundbanksInfo.json`,
`ProjectInfo.json`, `PlatformInfo.json`, `PluginInfo.json` avec l'horodatage de maintenant. S'il n'y
a que des `.xml`, l'étape 11.1 n'a pas pris — refaire le réglage puis regénérer.

Il doit exister **un dossier par plateforme**, `Windows/` et `Linux/`, chacun avec ses `.json` :

```bash
ls /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/
```

Sans le dossier `Linux/`, l'éditeur restera muet (étape 11.2), même si le mod, lui, fonctionnera en
jeu.

Le contenu de la banque se vérifie sans ouvrir Unreal — l'Event et son média doivent y figurer :

```bash
python3 -c "
import json
d = json.load(open('/home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/Windows/SoundbanksInfo.json'))
root = d.get('SoundBanksInfo', d)
for b in root.get('SoundBanks', []):
    print(b.get('ShortName'), '->', [e.get('Name') for e in b.get('Events', [])], '| medias:', len(b.get('Media', [])))
"
```

**Résultat attendu** : `HostilePlanet_Soundbank -> ['Play_ADO_Intro'] | medias: 1`.

Wwise peut ensuite être fermé.

### Étape 13 — Créer les Audiokinetic Events dans Unreal

Ouvrir l'éditeur Unreal (via le Worktree Manager, bouton **Build** puis **Ouvrir l'éditeur**).

> ⚠️ Ne pas utiliser le Wwise Browser pour créer ces assets : il les range dans les mauvais dossiers
> de projet. La doc officielle le déconseille explicitement.

Dans le **Content Browser**, naviguer vers `HostilePlanet Content -> Audio` (créer le dossier `Audio`
par clic droit → `New Folder` s'il n'existe pas).

Clic droit dans la zone vide du Content Browser → `Audiokinetic -> Audiokinetic Event`.

Nommer le nouvel asset **exactement** comme l'Event Wwise, ici `Play_ADO_Intro`. C'est ce nom
identique qui permet à Unreal de remplir automatiquement les champs — en interrogeant la base de
données Wwise, celle qui a besoin de l'étape 11.2.

Ouvrir l'asset et vérifier dans le panneau **Details** :

- **Wwise Short ID** correspond à l'Event ID noté à l'étape 9 (`761241311` pour `Play_ADO_Intro`) ;
- **Wwise Name** correspond au nom de l'Event.

Répéter pour chaque réplique.

**Vérification hors éditeur — c'est celle qui compte.** Un asset créé pendant que la base de données
Wwise était en panne se crée quand même, mais **vide** : aucun ID, donc rien à jouer, en jeu comme
dans l'éditeur. Le fichier fait alors ~1,4 Ko et ne contient pas l'ID :

```bash
python3 -c "
import pathlib, struct
p = pathlib.Path('/home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/Content/Audio/Play_ADO_Intro.uasset')
print('ShortId 761241311 present :', struct.pack('<I', 761241311) in p.read_bytes())
"
```

**Résultat attendu** : `True`. Si c'est `False`, l'asset est une coquille vide — faire l'étape 11.2
(plateforme Linux), **supprimer l'asset et le recréer** pour qu'Unreal le remplisse, puis refaire
cette vérification.

L'écoute dans l'éditeur (clic droit → `Play Event`) est un bonus : elle demande en plus les banques
de la plateforme Linux. Un `True` ci-dessus suffit pour la suite, le jeu étant servi par les banques
`Windows`.

### Étape 14 — Importer le logo d'ADO

Dans le Content Browser, créer le dossier `Narrative` : clic droit dans l'arborescence sur
`HostilePlanet Content` → `New Folder` → le nommer `Narrative`.

Glisser le fichier image du logo (PNG avec transparence de préférence) dans ce dossier. Unreal crée
un asset Texture2D. Le renommer **`T_ADO_Logo`**.

> ❓ **À confirmer** : où est le fichier du logo sur le disque ? Rien trouvé sous `assets/`,
> `~/Images` ni `~/Téléchargements`. Hypothèse retenue : il est ailleurs et se glisse à la main dans
> le Content Browser. Format idéal : PNG carré, 512×512, fond transparent.

Double-cliquer la texture et régler dans le panneau **Details** :

- **Compression Settings** : `UserInterface2D (RGBA)`
- **Texture Group** : `UI`
- **sRGB** : coché

Sauvegarder (`Ctrl+S`).

**Résultat attendu** : la vignette du logo s'affiche dans le Content Browser, fond transparent visible
en damier dans la fenêtre de la texture.

### Étape 15 — Créer le matériau du logo

`UFGMessageSender::mLogoMaterial` attend un **matériau**, pas une texture
([FGMessageSender.h](../../../Source/FactoryGame/Public/UI/Message/FGMessageSender.h)). Le jeu utilise
`MI_UI_ADALogo_Standard`, une instance du matériau `MM_UI_ADALogo` qui expose un paramètre de texture
`AdaLogoTexture`. On refait la même chose avec notre texture : on hérite du rendu d'ADA (le halo, la
bulle) en ne changeant que l'image.

Le matériau parent appartient au **contenu du jeu**, pas à celui du mod. Son chemin exact :

```
Content ▸ FactoryGame ▸ Interface ▸ UI ▸ Message ▸ MM_UI_ADALogo
```

Attention au piège de la recherche : la barre de recherche du Content Browser ne fouille que le
dossier sélectionné. En restant sur `HostilePlanet Content`, taper `MM_UI_ADALogo` ne renvoie rien
et laisse croire que l'asset n'existe pas. Sélectionner la racine **`Content`** dans l'arborescence
de gauche avant de chercher.

**Méthode A — depuis le matériau (la plus sûre).** Naviguer jusqu'au dossier ci-dessus, clic droit
sur `MM_UI_ADALogo` → **`Create Material Instance`**. Unreal crée `MM_UI_ADALogo_Inst` **à côté du
matériau, dans le contenu du jeu** : le déplacer aussitôt par glisser-déposer vers
`HostilePlanet Content ▸ Narrative` (choisir `Move Here`), puis `F2` pour le renommer
**`MI_ADO_Logo`**. Rien ne doit rester dans `Content/FactoryGame` — on n'y écrit jamais.

**Méthode B — depuis l'instance.** Dans `HostilePlanet Content ▸ Narrative`, clic droit →
`Materials` → `Material Instance`, le nommer **`MI_ADO_Logo`**, puis double-cliquer. Dans le panneau
**Details**, section `General`, champ **Parent** : soit dérouler la liste et taper `MM_UI_ADALogo`,
soit — plus fiable — sélectionner d'abord `MM_UI_ADALogo` dans le Content Browser puis cliquer la
petite **flèche ←** à droite du champ (`Use Selected Asset from Content Browser`).

Dans les deux cas, la liste des paramètres apparaît une fois le parent en place. Dans la section
**Texture Parameter Values** :

- cocher la case à gauche de **`AdaLogoTexture`** (c'est la case qui active la surcharge) ;
- dans le champ à droite, choisir `T_ADO_Logo`.

Le matériau compose **deux** textures. `SppechBubbleTexture` (la faute de frappe est dans le jeu)
reste sur la bulle de dialogue d'ADA, qui se dessine **par-dessus** le logo — en jeu, ça donne une
pastille parasite au centre du logo d'ADO.

Deux traitements possibles, dans le **même** Material Instance — surtout pas un second :

- **La supprimer** : section **Scalar Parameter Values**, cocher **`BubbleStaticScale`** et le mettre
  à `0`. L'aperçu en haut à gauche se met à jour en direct. Si la pastille résiste, essayer
  **`BigCircleAlpha`** à `0`, puis **`TransitionAlpha`**.
- **La remplacer par la sienne** : importer l'image comme à l'étape 14 (nom `T_ADO_Bubble`,
  Compression `UserInterface2D (RGBA)`, Texture Group `UI`, `sRGB` coché), puis cocher
  **`SppechBubbleTexture`** et la désigner. Laisser les scalaires tranquilles dans ce cas — les
  mettre à `0` masquerait aussi la nouvelle bulle.

> 💡 Le matériau cadre cette texture pour le logo **circulaire** d'ADA. Ouvrir
> `TXUI_ADALogo_SpeechBubble` et lire la ligne `Imported: LxH` en bas de la fenêtre : dessiner sa
> bulle sur un canevas de la même taille, motif au même endroit, sinon elle arrive décalée ou à la
> mauvaise échelle. `BubbleStaticScale` sert ensuite de réglage fin.

Sauvegarder.

**Résultat attendu** : l'aperçu en haut à gauche de la fenêtre montre le logo d'ADO et non celui d'ADA.

### Étape 16 — Créer le Sender ADO

Le « Sender » porte le nom et le logo affichés dans la popup et dans l'Inbox. ADA a le sien
(`Content/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.uasset`) ; ADO a besoin du sien.

Dans `HostilePlanet Content -> Narrative`, clic droit → `Blueprint Class`. Dans la fenêtre de choix de
classe, dérouler `All Classes`, taper `FGMessageSender`, le sélectionner, cliquer `Select`.

Nommer le Blueprint **`Sender_ADO`**.

L'ouvrir, puis dans le panneau **Details** (onglet `Class Defaults` si le panneau est vide), catégorie
`Sender` :

- **Sender Name** : `ADO`
- **Logo Material** : `MI_ADO_Logo` (étape 15)
- **Message Jingle** / **Presentation Music** : laisser vide — ce sont des AkAudioEvent, on pourra
  ajouter un jingle plus tard sans rien casser.

Compiler (bouton `Compile` en haut à gauche) puis sauvegarder.

**Résultat attendu** : `Sender_ADO` apparaît dans le Content Browser et se compile sans erreur.

### Étape 17 — Créer le data asset du message

Dans `HostilePlanet Content -> Narrative`, clic droit → `Miscellaneous -> Data Asset`. Dans la liste
de classes, choisir **`FGMessage`**.

Nommer l'asset **exactement** (le C++ de l'étape 19 le charge par ce chemin) :

```
MSG_HostilePlanet_ADO_Intro
```

Ouvrir l'asset et renseigner :

| Champ | Valeur pour l'intro |
|---|---|
| `Title` | `ADO — Initialization` |
| `Message` | `Hello, my name is ADO, Autonomous Defense Orchestrator. I'll need a little setup before I can be operational.` |
| `Audio Event` | `Play_ADO_Intro` (l'asset de l'étape 13) |
| `Subtitles` | 2 éléments, voir ci-dessous |
| `Can Be Repeated` | **coché** — sinon `/ado` ne joue qu'une fois par partie et tout retest oblige à recharger |
| `Can Be Queued` | coché |
| `Priority` | `1` |
| `Trigger` | laisser `None` : c'est notre C++ qui déclenche (étape 19) |

Pour chaque élément de `Subtitles` (bouton `+` à droite du champ), trois champs :

- **Subtitle** : le texte affiché — la colonne 3 du TSV ;
- **Sender Class** : `Sender_ADO` ;
- **Time Stamp** : l'instant, en secondes depuis le début de l'audio, où ce segment apparaît.

Découpage conseillé pour l'intro, la popup ne redimensionnant pas :

| # | Subtitle | Time Stamp |
|---|---|---|
| 0 | `Hello, my name is ADO, Autonomous Defense Orchestrator.` | `0.0` |
| 1 | `I'll need a little setup before I can be operational.` | à lire sur la forme d'onde dans Wwise (≈ `3.5`) |

**Résultat attendu** : l'asset se sauvegarde sans avertissement, et `Audio Event` n'est pas `None`.

### Étape 18 — Déclarer la règle de scan FGMessage *(à faire, mais pas bloquant pour l'intro)*

La règle de scan sert au **système de triggers natif** : c'est elle qui remplit `mAllMessages` dans
`AFGStorySubsystem` et permet à un message de se déclencher tout seul quand sa dépendance est
satisfaite. Obligatoire depuis Satisfactory 1.2 pour ce cas-là.

L'intro d'ADO ne passe pas par les triggers natifs (aucune dépendance ne correspond à « début de
partie », voir étape 19) : on charge le data asset par son chemin et on le pousse dans l'UI. Elle
jouera donc même sans cette règle. Il faut quand même la déclarer maintenant, parce que toutes les
répliques suivantes accrochées à un schematic en dépendront.

Ouvrir le Game Feature Data asset du mod :
[Mods/HostilePlanet/Content/HostilePlanet.uasset](../Content/HostilePlanet.uasset).

Dans la section **Primary Asset Types to Scan**, ajouter une entrée pour la classe **`FGMessage`**,
pointant sur le répertoire de contenu du mod et ses sous-dossiers.

Prendre modèle sur `Mods/GameFeatures/ExampleMod` ou sur les règles générées par défaut par les
templates Alpakit, qui contiennent déjà une entrée du même genre pour `FGSchematic`.

**Résultat attendu** : une entrée `FGMessage` dans la liste, sauvegardée.

### Étape 19 — Le déclencheur C++ *(déjà écrit)*

Aucune des 30 dépendances du jeu ne correspond à « début de partie »
([AvailabilityDependencies/](../../../Source/FactoryGame/Public/AvailabilityDependencies)) : elles
parlent de schematics, de phases, de créatures tuées, de dégâts. Le délai de 5 secondes est donc du
code, pas de la data.

L'API utilisée est locale et publique : `AFGHUD::GetGameUI()` puis `UFGGameUI::AddPendingMessages()`
([FGGameUI.h:139](../../../Source/FactoryGame/Public/UI/FGGameUI.h)) — la même porte d'entrée que le
système natif emprunte au bout de sa chaîne, on court-circuite juste les triggers. On ne passe pas
par `AFGStorySubsystem::TryPlayMessages`, qui est `private`.

Le code est en place depuis le 2026-08-08, rien à écrire :

| Fichier | Rôle |
|---|---|
| [HP_VoiceSubsystem.h](../Source/HostilePlanet/Public/Narrative/HP_VoiceSubsystem.h) / [.cpp](../Source/HostilePlanet/Private/Narrative/HP_VoiceSubsystem.cpp) | Guette l'UI du joueur, puis joue l'intro `IntroDelay` secondes plus tard. `PlayLine()` est statique : elle charge le data asset par chemin et le pousse dans la popup. |
| [HP_AdoCommand.h](../Source/HostilePlanet/Public/Narrative/HP_AdoCommand.h) / [.cpp](../Source/HostilePlanet/Private/Narrative/HP_AdoCommand.cpp) | La commande `/ado [replique]`, qui joue la réplique tout de suite. |
| [HP_GameWorldModule.cpp](../Source/HostilePlanet/Private/Core/HP_GameWorldModule.cpp) | Enregistre les deux (`mChatCommands` et `ModSubsystems`). |

Trois points à connaître pour la suite :

- **Le chemin du data asset est en dur** : `/HostilePlanet/Narrative/MSG_HostilePlanet_ADO_<Id>`.
  L'étape 17 doit produire exactement ce nom, sinon `LoadObject` renvoie `nullptr` et `/ado` répond
  « ADO muet ».
- **Le délai part de l'apparition de l'UI**, pas du chargement du monde : sur une grosse sauvegarde,
  compter 5 s depuis le `BeginPlay` ferait tomber la réplique pendant l'écran de chargement. Le
  subsystem sonde toutes les 0,5 s jusqu'à ce que le HUD existe, puis arme les 5 s.
- **L'affichage est local au joueur.** Le subsystem est déclaré `SpawnLocal` (il existe des deux
  côtés, sans réplication), mais `AddPendingMessages` ne parle qu'à l'UI locale : en multijoueur,
  seul celui qui déclenche voit la popup. Diffuser aux autres demandera un RCO —
  `UFGStorySubsystemRemoteCallObject` sert de modèle.

Les réglages se changent sans toucher au code, sur les `UPROPERTY` du subsystem : `IntroDelay`,
`IntroLineId` (vide = pas d'intro automatique), `UIPollInterval`.

> 💡 Pourquoi une commande **en plus** du timer : elle prouve que l'audio, l'Event, le Sender et le
> data asset sont bons sans attendre 5 s ni recharger une partie. C'est la règle « les cheats
> d'abord » du [DEV.md](../DEV.md).

### Étape 20 — Compiler et tester en jeu

Le code de l'étape 19 n'a encore **jamais été compilé** : il a été écrit pendant que l'éditeur
Unreal tournait, et un build relink le `.so` que l'éditeur a chargé. C'est donc ici qu'on le
compile pour la première fois — prévoir d'éventuelles erreurs de compilation à ce moment-là.

Fermer l'éditeur Unreal (les assets doivent être sauvegardés d'abord), puis committer **avant** de
shipper : l'empreinte du Worktree Manager inclut le commit, sinon le badge « dans le jeu » ment.

Pour ne compiler que le C++, sans cook ni copie dans le jeu (retour d'erreurs plus rapide) :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03 && ./build.sh
```

Puis le vrai ship, qui compile en Shipping Win64, cook le contenu et copie dans le jeu :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03 && ./alpakit.sh
```

Lancer le jeu, charger une partie, et laisser passer les 5 premières secondes. Pour rejouer la
réplique à volonté :

```
/ado
```

**Résultat attendu** : la popup s'affiche en haut à gauche avec le logo et le nom `ADO`, le
sous-titre défile, la voix se fait entendre. Le message apparaît aussi dans l'Inbox.

> ✅ **Première passe validée en jeu le 2026-08-08** : la popup s'affiche avec le logo et le nom
> `ADO`, le sous-titre défile et la voix se fait entendre. Restait à retirer la bulle d'ADA au centre
> du logo (ci-dessus).

## Vérification finale

- [ ] La voix se joue dans l'éditeur via `Play Event` (étape 13)
- [ ] Le nom `ADO` s'affiche comme expéditeur, pas `ADA` ni un champ vide
- [ ] Le logo affiché est bien celui d'ADO (étape 15)
- [ ] La popup arrive **seule**, ~5 s après le début de la partie, sans taper `/ado`
- [ ] Les sous-titres sont synchronisés avec l'audio (ajuster les `Time Stamp` sinon)
- [ ] « FICSIT » est **écrit** correctement dans le sous-titre et **prononcé** correctement
- [ ] Le message figure dans l'Inbox après lecture
- [ ] Le volume suit le slider Dialogue du jeu (sinon voir Pièges)

## Pièges & précisions

- **Le Wwise Browser d'Unreal affiche « SoundBank metadata was not found at path specified by the
  "Root Output Path" setting »** alors que `GeneratedSoundBanks/Windows/` contient bien les `.bnk` →
  le chemin n'est pas en cause : le projet ne génère que des métadonnées **XML**, et l'intégration
  Unreal ne lit que le **JSON**. Étape 11.1, puis regénérer (étape 12).
- **`Refresh` du Wwise Browser ne fait rien, et `Play Event` reste muet même avec les `.json`** →
  plateforme manquante, pas format de métadonnées. Le diagnostic est dans le log de l'éditeur :

  ```bash
  grep -i "platform not found\|No JSON Metadata\|Failed to post" /home/esteban/SatisfactoryModding/SatisfactoryModLoader/Saved/Logs/FactoryGame.log | tail -5
  ```

  `Could not find platform Linux in Generated Directory` → le projet Wwise ne déclare que `Windows`
  et l'éditeur tourne sous Linux. Voir étape 11.2. Le `Refresh` du Browser ne peut rien y faire :
  il reparse un dossier qui n'existe pas.
- **Le cook échoue sur `Requires "Object GUID" Metadata` / `No data for platform` / `Cook failed`**
  → le JSON est généré mais incomplet : les quatre options de contenu de l'étape 11.1 ne sont pas
  cochées. Les activer, regénérer (étape 12), relancer `alpakit.sh`.
- **Le cook affiche `Error: CDO Constructor (HP_NestDescriptor): Failed to find /HostilePlanet/...`**
  → sans rapport avec la voix : ce sont des Blueprints référencés par le C++ mais absents de ce
  worktree. Le cook réussit malgré ces lignes.
- **Après avoir ajouté la plateforme et regénéré, l'éditeur reste muet** → la base de données Wwise
  est lue au démarrage du module. Redémarrer l'éditeur ; `Refresh` ne suffit pas toujours.
- **`curl` renvoie `API key not valid` ou `API_KEY_SERVICE_BLOCKED`** → la clé existe mais sa
  restriction ne couvre pas Cloud Text-to-Speech, ou elle appartient à un autre projet que
  `trusty-spanner-466414-f9`. La corriger dans `Credentials → la clé → API restrictions`.
- **`KeyError: 'GOOGLE_TTS_KEY'`** → l'`export` de l'étape 3 ne vit que dans le terminal où il a été
  tapé. Le refaire dans le terminal courant ; ne pas l'écrire dans un fichier du dépôt.
- **La voix sonne trop humaine / trop vivante** → famille Chirp 3 HD au lieu de WaveNet. Elle ignore
  aussi `pitch`, donc le `-1.2` d'ADA ne s'applique pas : c'est l'un des deux symptômes du même
  choix de voix (étape 4).
- **`/ado` répond « ADO muet »** → deux causes possibles, dans cet ordre : le data asset n'est pas au
  chemin exact `/HostilePlanet/Narrative/MSG_HostilePlanet_ADO_Intro` (un dossier de plus, une faute
  de frappe, et `LoadObject` renvoie `nullptr`) ; ou l'UI n'est pas prête (message tapé pendant le
  chargement). Le chemin est le suspect n°1.
- **La popup ne s'affiche qu'une fois par partie** → `Can Be Repeated` décoché sur le data asset
  (étape 17). Le message est marqué « joué » pour le joueur et l'UI le jette ensuite silencieusement.
- **Un message déclenché par un schematic ne joue pas** → là, c'est la règle de scan `FGMessage`
  (étape 18) : le système natif ne connaît que les messages qu'il a scannés. Sans effet sur l'intro,
  qui est poussée par chemin.
- **En multijoueur, seul l'hôte entend ADO** → `AddPendingMessages` est local par construction. Il
  faudra un RCO (`UFGStorySubsystemRemoteCallObject` sert de modèle) pour diffuser aux clients.
- **`Play Event` ne produit aucun son dans l'éditeur** → le `Wwise Short ID` de l'asset Unreal ne
  correspond pas à l'Event ID de Wwise. Cause habituelle : l'asset Unreal n'a pas exactement le même
  nom que l'Event Wwise, ou les soundbanks n'ont pas été régénérées après création de l'Event.
  Refaire l'étape 12 puis rouvrir l'éditeur.
- **Seul le slider Master agit sur le volume** → normal : les mods ne peuvent pas réutiliser les bus
  audio vanilla. Il faut créer son propre Audio Bus dans Wwise et recopier les valeurs du bus
  Dialogue vanilla, puis le relier à un RTPC. Procédure dans
  [Audio.md](sml-dev-docs/pages/Satisfactory/Audio.md), section *Creating a Modded Wwise Volume
  Slider*. Non bloquant pour tester.
- **Le sous-titre est coupé** → la popup ne redimensionne pas ; découper en plusieurs éléments de
  `mSubtitles` avec des `Time Stamp` échelonnés.
- **Wwise plante ou n'affiche rien sous Wine** → vérifier que le préfixe Wine utilisé est bien celui
  préparé par `wwise-cli` ; relancer depuis un terminal pour lire la sortie plutôt que depuis un
  lanceur graphique.
- **Le TTS épelle un mot** → le corriger phonétiquement dans la colonne 2 du TSV et régénérer
  seulement cette réplique, jamais en éditant le WAV à la main.
- **Beaucoup de sons** → au-delà de quelques dizaines de fichiers, Wwise en mode Trial devient
  limitant ; une [licence Wwise indie](https://www.audiokinetic.com/en/blog/free-wwise-indie-license/)
  gratuite existe pour ce cas.
- **S'inspirer du style d'ADA** → l'éditeur fournit `SMLEditor/Content/AdaMessages/AdaMessageExtractor`,
  un Editor Utility Widget qui affiche toutes les répliques vanilla en texte. Utile pour caler le ton
  d'ADO en miroir.

## Rollback

Les répliques sont additives : rien n'écrase de contenu vanilla. Pour annuler, supprimer les data
assets `MSG_HostilePlanet_ADO_*`, les Audiokinetic Events dans `HostilePlanet Content/Audio`, la
règle de scan `FGMessage`, puis regénérer les soundbanks. Les fichiers sous `docs/voix_ado_*`
peuvent rester, ils ne sont pas embarqués dans le mod cuit.

## Références

- [AdaMessages.md](sml-dev-docs/pages/Satisfactory/AdaMessages.md) — data assets `FGMessage`, triggers, origine TTS de la voix d'ADA
- [Audio.md](sml-dev-docs/pages/Satisfactory/Audio.md) — Wwise de bout en bout : import, Events, soundbanks, bus, RTPC
- [LinuxSetup.md](sml-dev-docs/pages/Linux/LinuxSetup.md) — installation de Wwise via `wwise-cli`, lancement sous Wine
- [FGMessage.h](../../../Source/FactoryGame/Public/Narrative/FGMessage.h) — champs du data asset, dont `mAudioEvent`
- [FGMessageSender.h](../../../Source/FactoryGame/Public/UI/Message/FGMessageSender.h) — `mSenderName` et l'apparence de l'expéditeur
- [FGStorySubsystem.h](../../../Source/FactoryGame/Public/FGStorySubsystem.h) — déclenchement des messages, `ForwardMessagesToGameUI`
- [FGGameUI.h](../../../Source/FactoryGame/Public/UI/FGGameUI.h) — `AddPendingMessages`, la porte d'entrée utilisée à l'étape 19
- [FGAudioMessage.h](../../../Source/FactoryGame/Public/UI/Message/FGAudioMessage.h) — structure d'un sous-titre (`FMessageSubtitle` : texte, sender, timestamp)
- `Content/FactoryGame/Interface/UI/Message/MM_UI_ADALogo.uasset` — matériau parent du logo, paramètre `AdaLogoTexture`
- `Content/FactoryGame/Narrative/` — les messages vanilla, à ouvrir comme modèles
- `Content/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.uasset` — le Sender d'ADA, modèle du `Sender_ADO`

## Journal

- 2026-08-08 — création : pipeline complet TTS → Wwise → `UFGMessage`, choix de la voix, point ouvert sur le déclenchement depuis le C++ de HostilePlanet
- 2026-08-08 — **ça marche en jeu** : popup + logo + voix. Reste cosmétique documenté en étape 15 : la bulle de dialogue d'ADA (`SppechBubbleTexture`) se superpose au logo d'ADO, à masquer par le scalaire `BubbleStaticScale`
- 2026-08-08 — troisième et dernière cause : le JSON était généré mais **incomplet**, le cook échouait sur `Requires "Object GUID" Metadata`. Étape 11.1 étendue aux quatre options de contenu (GUID, Object Path, Max attenuation, Estimated duration) ; étape 12 bascule sur `WwiseConsole` en ligne de commande sous wine, ce qui supprime l'aller-retour par l'interface. Cook et déploiement passés (`BUILD SUCCESSFUL`) — reste le test en jeu
- 2026-08-08 — étape 15 détaillée : le parent `MM_UI_ADALogo` est dans le contenu du jeu (`Content/FactoryGame/Interface/UI/Message/`), invisible depuis une recherche lancée sur le dossier du mod. Deux méthodes de parentage documentées, dont `Create Material Instance` depuis le matériau puis déplacement
- 2026-08-08 — constat : l'asset `Play_ADO_Intro.uasset` créé pendant la panne est **vide** (le ShortId `761241311` n'y est pas). Conséquence documentée en étape 13 (vérification binaire hors éditeur) et en étape 11.2 : la plateforme Linux n'est pas seulement confort d'écoute, c'est elle qui remplit l'asset. L'audio ne se branche **pas** en C++ : le lien est `UFGMessage.mAudioEvent` → asset Audiokinetic
- 2026-08-08 — deuxième cause de la même panne, trouvée dans `Saved/Logs/FactoryGame.log` : le projet Wwise ne déclare que la plateforme `Windows`, l'éditeur Linux cherche `GeneratedSoundBanks/Linux/`. Étape 11 élargie (11.1 métadonnées JSON, 11.2 plateforme Linux + sauvegarde du projet), vérifications de l'étape 12 étendues aux deux plateformes et au contenu de la banque
- 2026-08-08 — panne rencontrée : « SoundBank metadata was not found » côté Unreal alors que les `.bnk` existaient. Cause : `GenerateSoundBankJSON=False` dans le projet Wwise, Unreal ne lit que le JSON. Nouvelle étape 11 insérée avant la génération, étapes suivantes renumérotées (12 → 20)
- 2026-08-08 — code de l'étape 19 écrit et enregistré dans le module (`HP_VoiceSubsystem`, `/ado`) ; **pas encore compilé**, l'éditeur Unreal tournait — la première compilation aura lieu à l'étape 20. L'étape 19 ne décrit plus du code à écrire mais le code en place.
- 2026-08-08 — **voix d'ADO fixée à `en-US-Wavenet-D`** ; étape 4 n'est plus un choix à faire mais un rappel, la comparaison des candidates devient optionnelle
- 2026-08-08 — script [docs/tts_ado.sh](tts_ado.sh) : génération d'une réplique, d'une ligne du TSV ou de tout le TSV, voix surchargeable par `VOICE=` ; remplace le script Python de l'étape 5 et le `curl` à rallonge de l'étape 4
- 2026-08-08 — état Google Cloud vérifié dans la console : API TTS activée sur `trusty-spanner-466414-f9`, essai gratuit actif ; étape 3 réécrite (clé API restreinte au lieu d'un compte de service JSON — pas d'application à créer), étape 4 (familles de voix : pourquoi WaveNet et pas Chirp 3 HD) ; scripts passés en REST + bibliothèque standard, `uv` et le SDK Google ne sont plus nécessaires
- 2026-08-08 — cible « réplique d'intro jouée 5 s après le début de partie » ; prérequis vérifiés sur la machine (`ffmpeg` absent, `uv`/`wine`/Wwise présents) ; repli TTS sans compte Google ; étapes 14-15 (logo : texture + instance de `MM_UI_ADALogo`) ; étape 19 réécrite — le point ouvert sur le déclenchement est tranché : `AFGHUD::GetGameUI()->AddPendingMessages()`, pas d'Access Transformer nécessaire
