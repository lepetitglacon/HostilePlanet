#!/usr/bin/env bash
# Alpakit "Server Dev" : compile HostilePlanet pour le serveur dédié Linux (Shipping).
# À lancer serveur ARRÊTÉ. Copie dans un serveur local seulement si SERVER_PATH est défini.
#
#   SERVER_PATH=/chemin/vers/SatisfactoryDedicatedServer ./Mods/HostilePlanet/alpakit-server.sh
#
# Sans SERVER_PATH : compile seulement (utile pour vérifier que le mod build côté serveur).
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"
SERVER_PATH="${SERVER_PATH:-}"
export UE_WINE_MSVC="${UE_WINE_MSVC:-/home/esteban/SatisfactoryModding/msvc}"

echo ">> Alpakit CLI (server) : HostilePlanet -> LinuxServer Shipping"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" \
	-ScriptsForProject="$PROJECT" PackagePlugin \
	-project="$PROJECT" \
	-clientconfig=Shipping -serverconfig=Shipping \
	-utf8output -DLCName=HostilePlanet -build \
	-server -serverplatform=Linux -noclient \
	-nocompileeditor -installed \
	${SERVER_PATH:+-CopyToGameDirectory_LinuxServer="$SERVER_PATH"}

echo ">> Terminé."
