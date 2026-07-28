#!/usr/bin/env bash
# Rebuild du module HostilePlanet pour l'editeur (target FactoryEditor).
# Usage : ./Mods/HostilePlanet/build.sh   (depuis n'importe ou)
#
# A lancer EDITEUR FERME quand tu ajoutes/supprimes une classe, un header,
# une UPROPERTY, etc. (changements que le Hot Reload ne gere pas).
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"

echo ">> Rebuild FactoryEditor (module HostilePlanet)..."
"$UE/Engine/Build/BatchFiles/Linux/Build.sh" \
	FactoryEditor Linux Development \
	-project="$PROJECT" \
	-waitmutex

echo ">> Build OK. Relance l'editeur pour charger le nouveau .so."
