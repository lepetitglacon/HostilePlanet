#!/usr/bin/env bash
#
# Génère les voix d'ADO avec Google Cloud Text-to-Speech.
# Recette complète : docs/recette_voix_ado.md
#
# Prérequis : une clé API restreinte à Cloud Text-to-Speech (recette, étape 3).
#
#   export GOOGLE_TTS_KEY='ta_cle'
#
# Usage :
#   ./tts_ado.sh                          toutes les répliques de voix_ado.tsv
#   ./tts_ado.sh ADO_Intro                seulement cette réplique du TSV
#   ./tts_ado.sh essai "Hello there."     texte libre, sans passer par le TSV
#
# Voix (défaut en-US-Wavenet-D, la famille d'ADA) :
#   VOICE=en-US-Neural2-D ./tts_ado.sh ADO_Intro
#
# Les WAV sortent en mono 48 kHz 16 bits dans docs/voix_ado_raw/, prêts pour Wwise.

set -euo pipefail

VOICE="${VOICE:-en-US-Wavenet-D}"
PITCH="${PITCH:--1.2}"   # ignoré par les voix Chirp 3 HD

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TSV="$DIR/voix_ado.tsv"
OUT="$DIR/voix_ado_raw"

if [[ -z "${GOOGLE_TTS_KEY:-}" ]]; then
	echo "GOOGLE_TTS_KEY absent. Faire : export GOOGLE_TTS_KEY='ta_cle'" >&2
	exit 1
fi

mkdir -p "$OUT"

# $1 = identifiant (donne le nom du fichier), $2 = texte parlé
synth() {
	local name="$1" text="$2" body

	# On construit le JSON en Python : c'est lui qui échappe correctement les
	# apostrophes et les accents, ce qu'un echo "..." ne fait pas.
	body=$(python3 -c 'import json,sys
print(json.dumps({
    "input": {"text": sys.argv[1]},
    "voice": {"languageCode": "en-US", "name": sys.argv[2]},
    "audioConfig": {"audioEncoding": "LINEAR16", "sampleRateHertz": 48000, "pitch": float(sys.argv[3])},
}))' "$text" "$VOICE" "$PITCH")

	curl -s -X POST \
		"https://texttospeech.googleapis.com/v1/text:synthesize?key=$GOOGLE_TTS_KEY" \
		-H "Content-Type: application/json" \
		-d "$body" \
	| python3 -c 'import base64,json,pathlib,sys
d = json.load(sys.stdin)
if "audioContent" not in d:
    print(json.dumps(d, indent=2)[:800], file=sys.stderr)
    sys.exit(1)
p = pathlib.Path(sys.argv[1])
p.write_bytes(base64.b64decode(d["audioContent"]))
print(f"{p.name}  ({p.stat().st_size // 1024} Ko)  [{sys.argv[2]}]")' "$OUT/$name.wav" "$VOICE"
}

# Texte libre : ./tts_ado.sh <nom> "<texte>"
if [[ $# -ge 2 ]]; then
	synth "$1" "$2"
	exit 0
fi

if [[ ! -f "$TSV" ]]; then
	echo "$TSV introuvable (recette, étape 1)." >&2
	exit 1
fi

# Une seule réplique du TSV : ./tts_ado.sh <identifiant>
if [[ $# -eq 1 ]]; then
	spoken=$(awk -F'\t' -v id="$1" '$1 == id { print $2; found = 1 } END { exit !found }' "$TSV") \
		|| { echo "identifiant '$1' absent de $TSV" >&2; exit 1; }
	synth "$1" "$spoken"
	exit 0
fi

# Tout le TSV.
while IFS=$'\t' read -r id spoken _; do
	[[ -z "$id" || "$id" == \#* ]] && continue
	synth "$id" "$spoken"
done < "$TSV"
