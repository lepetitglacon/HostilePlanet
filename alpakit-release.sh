#!/usr/bin/env bash
# Alpakit "Release" : build TOUTES les cibles de distribution (client Win64 + serveurs
# Win64/Linux) et fusionne en une archive (.smod) publiable. Ne copie PAS dans le jeu.
# Long (rebuild des cibles pas encore compilées). Pour PUBLIER le mod, pas pour tester.
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"
export UE_WINE_MSVC="${UE_WINE_MSVC:-/home/esteban/SatisfactoryModding/msvc}"

echo ">> Alpakit CLI (release) : HostilePlanet -> Win64 + serveurs, archive fusionnee"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" \
	-ScriptsForProject="$PROJECT" PackagePlugin \
	-project="$PROJECT" \
	-clientconfig=Shipping -serverconfig=Shipping \
	-utf8output -DLCName=HostilePlanet -build \
	-platform=Win64 -server -serverplatform=Win64+Linux \
	-nocompileeditor -installed -merge

echo ">> Terminé. Archive dans Saved/ArchivedPlugins/."
