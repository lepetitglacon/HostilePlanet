// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/HostilePlanet.h"

#include "Threat/HP_ThreatGridHooks.h"
#include "Nests/HP_BuildableNest.h"

#define LOCTEXT_NAMESPACE "FHostilePlanetModule"

void FHostilePlanetModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module

	// Les hooks natifs se posent sur le PROCESSUS, pas sur un monde : leur place est ici et pas
	// dans le BeginPlay d'un acteur, où ils s'empileraient à chaque chargement de partie.
	HP_RegisterThreatGridHooks();

	// Sections du HUD de debug declarees des le demarrage, avant tout monde : une section qui
	// n'apparait qu'une fois l'objet pose rend « rien construit » et « systeme absent »
	// indiscernables — exactement le doute qu'un HUD de debug doit lever.
	AHP_BuildableNest::EnsureDebugHudSection();
}

void FHostilePlanetModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FHostilePlanetModule, HostilePlanet)