# Recette — Voix d'ADO (contrepartie masculine d'ADA)

> **Objectif** : produire les répliques vocales d'ADO et les faire parler en jeu, de la génération TTS jusqu'au message affiché dans le HUD.
> **Statut** : brouillon
> **Dernière mise à jour** : 2026-08-08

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

`en-US-Wavenet-B` est l'autre voix masculine WaveNet, plus claire. Générer les deux sur une réplique
test et trancher à l'oreille (étape 4).

> 💡 **Licences** — le mod est distribué publiquement, donc ça compte. L'audio produit par Google
> Cloud TTS est utilisable dans un produit distribué (c'est ce que fait Coffee Stain). Kokoro
> (Apache 2.0) et Chatterbox (MIT) le permettent aussi. À éviter : les voix Piper dérivées de MLS
> (certaines en CC BY-SA, virale), le clonage de la voix d'une personne réelle, et surtout la
> réutilisation des `.wem` d'ADA extraits du jeu — c'est de la redistribution d'assets Coffee Stain.

## Prérequis

- [ ] Worktree HostilePlanet monté sur la bonne branche — vérifier avec `curl -s localhost:7799/api/state | jq`
      (au moment de l'écriture : `integrity-v03`, et le manager n'était pas lancé)
- [ ] Compte Google Cloud avec facturation activée et l'API Text-to-Speech activée
      (le quota gratuit est de 1 M de caractères/mois pour WaveNet, largement au-delà du besoin)
- [ ] `wine` installé, et Wwise Authoring présent — vérifié :
      `~/.cache/wwise-cli/wwise/2023.1.14.8770/Authoring/x64/Release/bin/Wwise.exe`
- [ ] `ffmpeg` pour le post-traitement
- [ ] Le projet Wwise du starter existe : `SatisfactoryModLoader_WwiseProject/`

## Étapes

### Étape 1 — Écrire les répliques dans un fichier source versionné

Le texte envoyé au TTS n'est pas toujours le texte affiché en sous-titre (voir étape 2). Il faut donc
garder les deux, sous git, sinon impossible de régénérer une réplique cohérente dans six mois.

Créer [docs/voix_ado.tsv](voix_ado.tsv) avec trois colonnes séparées par des tabulations :
identifiant, texte parlé (celui donné au TTS), texte affiché (le sous-titre).

```
ADO_Siege_Incoming	Warning. Hostile signatures converging on your fixit facility.	Warning. Hostile signatures converging on your FICSIT facility.
ADO_Threat_Rising	Threat level rising. Recommend immediate defensive posture.	Threat level rising. Recommend immediate defensive posture.
```

**Résultat attendu** : un fichier TSV, une ligne par réplique, sans ligne vide finale.

> 💡 Convention de nommage : `ADO_<Système>_<Événement>`. Elle se propage jusqu'au nom du WAV, de
> l'Event Wwise et du data asset — garder le même identifiant partout évite de tenir une table de
> correspondance.

### Étape 2 — Adapter la prononciation des noms propres

Le TTS bute sur les noms inventés. La doc officielle donne l'exemple : écrire **`fixit`** pour que
« FICSIT » se prononce correctement, tout en affichant « FICSIT » en sous-titre.

Passer les répliques en revue et corriger dans la colonne « texte parlé » uniquement. Cas attendus
sur HostilePlanet : `FICSIT` → `fixit`, et vérifier à l'oreille le rendu de « ADO » (peut sortir
« a-d-o » épelé au lieu de « ado »).

**Résultat attendu** : colonne 2 et colonne 3 divergent sur les noms propres, et seulement là.

### Étape 3 — Activer l'API Google Cloud TTS

Dans la console Google Cloud, activer l'API **Cloud Text-to-Speech**, puis créer un compte de
service et télécharger sa clé JSON.

Placer la clé **hors du dépôt** (elle ne doit jamais être commitée) :

```bash
mkdir -p ~/.config/gcloud-tts && chmod 700 ~/.config/gcloud-tts
```

Déplacer le JSON téléchargé dans ce dossier, puis :

```bash
export GOOGLE_APPLICATION_CREDENTIALS=~/.config/gcloud-tts/hostileplanet-tts.json
```

**Résultat attendu** : `echo $GOOGLE_APPLICATION_CREDENTIALS` renvoie un chemin vers un fichier
existant.

### Étape 4 — Générer un échantillon et trancher entre les deux voix

Avant de générer les 30 répliques, comparer `en-US-Wavenet-D` et `en-US-Wavenet-B` sur une seule.

```bash
uv run --with google-cloud-texttospeech python3 -c "
from google.cloud import texttospeech as tts
c = tts.TextToSpeechClient()
txt = 'Warning. Hostile signatures converging on your fixit facility.'
for v in ('en-US-Wavenet-D', 'en-US-Wavenet-B'):
    r = c.synthesize_speech(
        input=tts.SynthesisInput(text=txt),
        voice=tts.VoiceSelectionParams(language_code='en-US', name=v),
        audio_config=tts.AudioConfig(audio_encoding=tts.AudioEncoding.LINEAR16, sample_rate_hertz=48000, pitch=-1.2))
    open(f'/tmp/ado_{v}.wav','wb').write(r.audio_content)
    print(v, 'ok')
"
```

Écouter les deux :

```bash
aplay /tmp/ado_en-US-Wavenet-D.wav && aplay /tmp/ado_en-US-Wavenet-B.wav
```

**Résultat attendu** : deux fichiers d'une poignée de secondes, voix masculine, débit posé. Reporter
la voix choisie dans le tableau `Décisions` ci-dessus.

### Étape 5 — Générer toutes les répliques

Créer le script de génération dans `docs/`, à côté du TSV :

```bash
cat > /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs/generate_voice.py <<'EOF'
#!/usr/bin/env python3
"""Génère les WAV d'ADO depuis voix_ado.tsv. Voir docs/recette_voix_ado.md."""
import csv, pathlib, sys
from google.cloud import texttospeech as tts

VOICE = "en-US-Wavenet-D"   # voix retenue à l'étape 4
PITCH = -1.2

root = pathlib.Path(__file__).parent
out = root / "voix_ado_raw"
out.mkdir(exist_ok=True)
client = tts.TextToSpeechClient()

with open(root / "voix_ado.tsv", newline="") as f:
    for row in csv.reader(f, delimiter="\t"):
        if not row or row[0].startswith("#"):
            continue
        name, spoken = row[0], row[1]
        resp = client.synthesize_speech(
            input=tts.SynthesisInput(text=spoken),
            voice=tts.VoiceSelectionParams(language_code="en-US", name=VOICE),
            audio_config=tts.AudioConfig(
                audio_encoding=tts.AudioEncoding.LINEAR16,
                sample_rate_hertz=48000,
                pitch=PITCH))
        (out / f"{name}.wav").write_bytes(resp.audio_content)
        print(f"{name}.wav  ({len(resp.audio_content)//1024} Ko)")
EOF
```

Puis :

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03/docs && uv run --with google-cloud-texttospeech python3 generate_voice.py
```

**Résultat attendu** : un dossier `docs/voix_ado_raw/` contenant un WAV par ligne du TSV, une ligne
imprimée par fichier.

### Étape 6 — Appliquer le modulateur et le chorus

Le traitement d'ADA est léger. Rester discret : un chorus court et une très légère modulation
suffisent à donner le côté « voix de système ».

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

- l'**Event ID** (à comparer avec Unreal à l'étape 12) ;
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

### Étape 11 — Générer les Soundbanks

Dans le Project Explorer, onglet **SoundBanks**, clic droit sur le dossier de plus haut niveau →
`Generate SoundBank(s) for all platforms`.

**Résultat attendu** : une fenêtre de log sans erreur bloquante, et des fichiers frais dans
`SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/`. Vérifier depuis un terminal :

```bash
ls -la --time-style=+%H:%M /home/esteban/SatisfactoryModding/SatisfactoryModLoader/SatisfactoryModLoader_WwiseProject/GeneratedSoundBanks/Windows/ | head
```

L'horodatage doit être celui de maintenant. Wwise peut ensuite être fermé.

### Étape 12 — Créer les Audiokinetic Events dans Unreal

Ouvrir l'éditeur Unreal (via le Worktree Manager, bouton **Build** puis **Ouvrir l'éditeur**).

> ⚠️ Ne pas utiliser le Wwise Browser pour créer ces assets : il les range dans les mauvais dossiers
> de projet. La doc officielle le déconseille explicitement.

Dans le **Content Browser**, naviguer vers `HostilePlanet Content -> Audio` (créer le dossier `Audio`
par clic droit → `New Folder` s'il n'existe pas).

Clic droit dans la zone vide du Content Browser → `Audiokinetic -> Audiokinetic Event`.

Nommer le nouvel asset **exactement** comme l'Event Wwise, par exemple `Play_ADO_Siege_Incoming`.
C'est ce nom identique qui permet à Unreal de remplir automatiquement les champs.

Ouvrir l'asset et vérifier dans le panneau **Details** :

- **Wwise Short ID** correspond à l'Event ID noté à l'étape 9 ;
- **Wwise Name** correspond au nom de l'Event.

Répéter pour chaque réplique.

**Résultat attendu** : clic droit sur l'asset dans le Content Browser → `Play Event` joue la réplique
dans l'éditeur. Si rien ne sort, l'ID ne correspond pas — voir Pièges.

### Étape 13 — Créer le Sender ADO

Le « Sender » porte le nom et l'avatar affichés dans la popup et dans l'Inbox. ADA a le sien
(`Content/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.uasset`) ; ADO a besoin du sien.

Dans le Content Browser, dans `HostilePlanet Content -> Audio` (ou un dossier `Narrative`), clic
droit → `Blueprint Class`. Dans la fenêtre de choix de classe, dérouler `All Classes`, taper
`FGMessageSender`, le sélectionner, cliquer `Select`.

Nommer le Blueprint **`Sender_ADO`**.

L'ouvrir et renseigner dans le panneau **Details**, catégorie `Sender` :

- **Sender Name** : `ADO`
- les autres champs (icône, couleur) : les laisser par défaut dans un premier temps, ils sont
  cosmétiques et n'empêchent pas le message de jouer.

**Résultat attendu** : `Sender_ADO` apparaît dans le Content Browser et se compile sans erreur.

### Étape 14 — Créer le data asset du message

Dans le Content Browser, clic droit → `Miscellaneous -> Data Asset`. Dans la liste de classes,
choisir **`FGMessage`**.

Nommer l'asset selon la convention officielle, adaptée :

```
MSG_HostilePlanet_ADO_Siege_Incoming
```

Ouvrir l'asset et renseigner :

| Champ | Valeur |
|---|---|
| `Title` | le titre de l'e-mail dans l'Inbox |
| `Message` | le corps de l'e-mail (texte long autorisé) |
| `Audio Event` | l'Audiokinetic Event de l'étape 12 |
| `Subtitles` | un élément par segment de sous-titre |

Pour chaque élément de `Subtitles`, trois champs :

- **Subtitle** : le texte affiché — la colonne 3 du TSV, celle avec « FICSIT » en toutes lettres ;
- **Sender Class** : `Sender_ADO` ;
- **Time Stamp** : l'instant, en secondes depuis le début de l'audio, où ce segment apparaît.

Découper en plusieurs sous-titres dès que la réplique dépasse une ligne : le widget de popup ne
redimensionne pas et le texte serait tronqué.

**Résultat attendu** : l'asset se sauvegarde sans avertissement, et `Audio Event` n'est pas `None`.

### Étape 15 — Déclarer la règle de scan FGMessage

**Sans cette étape les messages ne joueront pas** — c'est obligatoire depuis Satisfactory 1.2.

Ouvrir le Game Feature Data asset du mod :
[Mods/HostilePlanet/Content/HostilePlanet.uasset](../Content/HostilePlanet.uasset).

Dans la section **Primary Asset Types to Scan**, ajouter une entrée pour la classe **`FGMessage`**,
pointant sur le répertoire de contenu du mod et ses sous-dossiers.

Prendre modèle sur `Mods/GameFeatures/ExampleMod` ou sur les règles générées par défaut par les
templates Alpakit, qui contiennent déjà une entrée du même genre pour `FGSchematic`.

**Résultat attendu** : une entrée `FGMessage` dans la liste, sauvegardée.

### Étape 16 — Déclencher le message

Deux voies, selon l'événement déclencheur.

**A. Déclencheur natif du jeu** (déblocage d'un schematic) — sans code. Dans le data asset, section
`Trigger`, mettre `Trigger Dependency` à `BP Schematic Purchased Dependency` et désigner le
schematic. Autres réglages utiles :

- `Can Be Queued` : attendre la fin d'un message en cours plutôt que de se perdre ;
- `Can Be Repeated` : à laisser décoché pour une réplique de narration, coché pour une alerte ;
- `Priority` : `1` par défaut ;
- `Blocked By Cooldown` : laisser décoché.

**B. Déclencheur HostilePlanet** (montée du Threat, début de siège) — c'est le cas qui nous
intéresse, et il n'y a pas d'API publique propre. `AFGStorySubsystem::TryPlayMessages` est `private`
([FGStorySubsystem.h:203](../../../Source/FactoryGame/Public/FGStorySubsystem.h)) ; en revanche
`ForwardMessagesToGameUI` est public dans le même header.

> ❓ **À confirmer** : `ForwardMessagesToGameUI` joue-t-il bien la réplique en Shipping, et depuis
> quel contexte (serveur ou client) ? Hypothèse retenue : appel côté client, depuis une commande de
> chat `/ado <id>`, conformément à la règle « les cheats d'abord ». À défaut, passer par un
> Access Transformer sur `TryPlayMessages` (le plugin `Mods/AccessTransformers` est déjà dans le
> projet).

Dans les deux cas, commencer par la commande de chat : elle prouve que l'audio, l'Event et le data
asset sont bons, indépendamment de la logique de déclenchement.

### Étape 17 — Compiler et tester en jeu

Changement d'assets, donc un build éditeur est nécessaire avant le ship.

```bash
cd /home/esteban/SatisfactoryModding/hp-worktrees/integrity-v03 && ./alpakit.sh
```

Committer **avant** de shipper : l'empreinte du Worktree Manager inclut le commit, sinon le badge
« dans le jeu » ment.

Lancer le jeu, puis en jeu taper la commande de test :

```
/ado ADO_Siege_Incoming
```

**Résultat attendu** : la popup ADA-like s'affiche en haut de l'écran avec `ADO` comme expéditeur, le
sous-titre défile, et la voix se fait entendre. Le message apparaît aussi dans l'Inbox.

## Vérification finale

- [ ] La voix se joue dans l'éditeur via `Play Event` (étape 12)
- [ ] Le nom `ADO` s'affiche comme expéditeur, pas `ADA` ni un champ vide
- [ ] Les sous-titres sont synchronisés avec l'audio (ajuster les `Time Stamp` sinon)
- [ ] « FICSIT » est **écrit** correctement dans le sous-titre et **prononcé** correctement
- [ ] Le message figure dans l'Inbox après lecture
- [ ] Le volume suit le slider Dialogue du jeu (sinon voir Pièges)

## Pièges & précisions

- **Le message ne joue pas du tout, aucune erreur** → la règle de scan `FGMessage` manque dans le
  Game Feature Data asset (étape 15). C'est le premier suspect, avant tout le reste.
- **`Play Event` ne produit aucun son dans l'éditeur** → le `Wwise Short ID` de l'asset Unreal ne
  correspond pas à l'Event ID de Wwise. Cause habituelle : l'asset Unreal n'a pas exactement le même
  nom que l'Event Wwise, ou les soundbanks n'ont pas été régénérées après création de l'Event.
  Refaire l'étape 11 puis rouvrir l'éditeur.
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
- `Content/FactoryGame/Narrative/` — les messages vanilla, à ouvrir comme modèles
- `Content/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.uasset` — le Sender d'ADA, modèle du `Sender_ADO`

## Journal

- 2026-08-08 — création : pipeline complet TTS → Wwise → `UFGMessage`, choix de la voix, point ouvert sur le déclenchement depuis le C++ de HostilePlanet
