// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/HostilePlanet.h"

#include "Threat/HP_ThreatGridHooks.h"
#include "Integrity/HP_IntegrityHooks.h"
#include "Fauna/HP_FaunaHooks.h"
#include "Scanner/HP_ScannerHooks.h"

#define LOCTEXT_NAMESPACE "FHostilePlanetModule"

void FHostilePlanetModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module

	// Les hooks natifs se posent sur le PROCESSUS, pas sur un monde : leur place est ici et pas
	// dans le BeginPlay d'un acteur, où ils s'empileraient à chaque chargement de partie.
	HP_RegisterThreatGridHooks();
	HP_RegisterIntegrityHooks();

	// Coupe le spawn de faune du jeu (#69). ⚠️ Si le jeu ne demarre plus apres un changement ici,
	// c'est funchook qui a refuse une fonction trop courte — la parade (un `#define` a passer a 0)
	// est en haut de HP_FaunaHooks.cpp.
	HP_RegisterFaunaHooks();

	// Donne la main sur l'ecran du scanner d'objets, apres chaque tick. Inerte par defaut : rien
	// n'est peint tant que /radar n'a pas choisi un mode (docs/plan_radar_mobs.md).
	HP_RegisterScannerHooks();

	// La section « nests » du HUD est desormais declaree par AHP_NestDirector, qui existe des le
	// chargement du monde et affiche « nids 0 » quand il n'y en a aucun. On garde donc la
	// propriete qui comptait : « rien construit » et « systeme absent » restent distinguables.
}

void FHostilePlanetModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FHostilePlanetModule, HostilePlanet)