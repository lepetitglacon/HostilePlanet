#!/usr/bin/env bash
# Lance l'editeur Satisfactory (CSS UE 5.6.1) avec le mod HostilePlanet.
#
# A lancer depuis TON terminal (pas via un agent) pour que l'editeur reste ouvert :
#   ./Mods/HostilePlanet/run-editor.sh
set -euo pipefail

UE="/home/esteban/SatisfactoryModding/UnrealEngine"
PROJECT="/home/esteban/SatisfactoryModding/SatisfactoryModLoader/FactoryGame.uproject"

exec "$UE/Engine/Binaries/Linux/UnrealEditor" "$PROJECT" "$@"
