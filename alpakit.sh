#!/usr/bin/env bash
# Équivalent CLI de "Alpakit Dev" : compile HostilePlanet en Win64 (Shipping),
# cook le contenu, et copie le mod dans le jeu Heroic.
#
# Usage :  ./Mods/HostilePlanet/alpakit.sh
#
# ⚠️ Lancer JEU FERMÉ (la DLL du mod est verrouillée tant que le jeu tourne).
#    L'éditeur Unreal peut rester ouvert (c'est ce que fait le bouton Alpakit).
#
# Ne build QUE le client Windows (pas les targets serveur) -> plus rapide que
# le bouton Alpakit si tu as les serveurs activés dans ses réglages.
#
# Peut se brancher dans Rider : Settings -> Tools -> External Tools -> +
#   Program   : bash
#   Arguments : /home/esteban/SatisfactoryModding/SatisfactoryModLoader/Mods/HostilePlanet/alpakit.sh
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"
GAME="/home/esteban/Games/Heroic/Satisfactory"

# Toolchain MSVC via Wine, requis pour compiler du Win64 depuis Linux.
export UE_WINE_MSVC="${UE_WINE_MSVC:-/home/esteban/SatisfactoryModding/msvc}"

echo ">> Alpakit CLI : HostilePlanet -> Win64 Shipping -> $GAME"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" \
	-ScriptsForProject="$PROJECT" PackagePlugin \
	-project="$PROJECT" \
	-clientconfig=Shipping -serverconfig=Shipping \
	-utf8output -DLCName=HostilePlanet -build \
	-platform=Win64 \
	-nocompileeditor -installed \
	-CopyToGameDirectory_Windows="$GAME"

echo ">> Terminé. Relance le jeu pour charger la nouvelle version du mod."
