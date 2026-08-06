#!/usr/bin/env bash
# Alpakit "Release" : build TOUTES les cibles de distribution (client Win64 + serveurs
# Win64/Linux) et fusionne en une archive (.smod) publiable. Ne copie PAS dans le jeu.
# Long (rebuild des cibles pas encore compilées). Pour PUBLIER le mod, pas pour tester.
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"
export UE_WINE_MSVC="${UE_WINE_MSVC:-/home/esteban/SatisfactoryModding/msvc}"

# --- Garde-fou de version ----------------------------------------------------
# Convention de la roadmap : le .uplugin et le tag git bougent ENSEMBLE. Publier une archive
# dont le numéro ne correspond à aucun tag, c'est se retrouver avec deux builds différents
# portant la même version sur ficsit.app — irrattrapable une fois téléchargé.
# Contournement assumé : HP_SKIP_VERSION_CHECK=1 (build de test, pas une publication).
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UPLUGIN="$HERE/HostilePlanet.uplugin"

# jq et pas sed : "SemVersion" apparait DEUX fois dans le .uplugin (la version du mod, et la
# contrainte de dependance sur SML dans "Plugins"). Un grep attraperait "^3.12.0" et comparerait
# la version de SML au numero du mod — un faux negatif incomprehensible le jour de la release.
if ! command -v jq >/dev/null; then
	echo "!! jq est requis pour la verification de version (ou HP_SKIP_VERSION_CHECK=1)." >&2
	exit 1
fi
VERSION_NAME="$(jq -r '.VersionName // empty' "$UPLUGIN")"
SEM_VERSION="$(jq -r '.SemVersion // empty' "$UPLUGIN")"

if [[ "${HP_SKIP_VERSION_CHECK:-0}" != "1" ]]; then
	if [[ -z "$VERSION_NAME" || "$VERSION_NAME" != "$SEM_VERSION" ]]; then
		echo "!! VersionName ('$VERSION_NAME') != SemVersion ('$SEM_VERSION') dans HostilePlanet.uplugin." >&2
		echo "   Les deux doivent porter le meme numero. Corrige, commit, puis relance." >&2
		exit 1
	fi

	TAG="v$VERSION_NAME"
	if ! git -C "$HERE" rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
		echo "!! Le tag '$TAG' n'existe pas : cette version n'a jamais ete figee." >&2
		echo "   git tag -a $TAG -m \"$TAG\"   puis relance." >&2
		echo "   (build de test : HP_SKIP_VERSION_CHECK=1 ./alpakit-release.sh)" >&2
		exit 1
	fi

	if [[ "$(git -C "$HERE" rev-parse HEAD)" != "$(git -C "$HERE" rev-parse "$TAG^{commit}")" ]]; then
		echo "!! HEAD n'est pas sur le tag '$TAG' : l'archive ne correspondrait pas a la version publiee." >&2
		exit 1
	fi

	echo ">> Version $VERSION_NAME (tag $TAG) — coherente."
fi

echo ">> Alpakit CLI (release) : HostilePlanet -> Win64 + serveurs, archive fusionnee"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" \
	-ScriptsForProject="$PROJECT" PackagePlugin \
	-project="$PROJECT" \
	-clientconfig=Shipping -serverconfig=Shipping \
	-utf8output -DLCName=HostilePlanet -build \
	-platform=Win64 -server -serverplatform=Win64+Linux \
	-nocompileeditor -installed -merge

echo ">> Terminé. Archive dans Saved/ArchivedPlugins/."
