// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/HostilePlanet.h"

#include "Threat/HP_ThreatGridHooks.h"
#include "Integrity/HP_IntegrityHooks.h"

#define LOCTEXT_NAMESPACE "FHostilePlanetModule"

void FHostilePlanetModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module

	// Les hooks natifs se posent sur le PROCESSUS, pas sur un monde : leur place est ici et pas
	// dans le BeginPlay d'un acteur, où ils s'empileraient à chaque chargement de partie.
	HP_RegisterThreatGridHooks();
	HP_RegisterIntegrityHooks();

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