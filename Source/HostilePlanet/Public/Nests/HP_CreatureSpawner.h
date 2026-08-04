#pragma once

#include "CoreMinimal.h"
#include "Creature/FGCreatureSpawner.h"
#include "HP_CreatureSpawner.generated.h"

/**
 * Spawner de créatures Hostile Planet — la brique de base des nids.
 *
 * Sous-classe de AFGCreatureSpawner (le spawner vanilla que Coffee Stain pose à la
 * main dans la map) pour pouvoir le créer AU RUNTIME : ses propriétés de config
 * (mCreatureClass, mNumberOfCreatures...) sont protected, donc seule une sous-classe
 * peut les régler en code. On hérite gratuitement de toute la mécanique vanilla :
 * activation par distance au joueur, spawn dans le rayon, despawn, respawn en jours,
 * sauvegarde (voir docs/nid-buildable-spawner.md).
 */
UCLASS()
class HOSTILEPLANET_API AHP_CreatureSpawner : public AFGCreatureSpawner
{
	GENERATED_BODY()

public:
	/**
	 * Configure le nid. À appeler ENTRE SpawnActorDeferred et FinishSpawningActor,
	 * pour que BeginPlay (qui peuple les données de spawn) voie les bonnes valeurs.
	 */
	void ConfigureNest(TSubclassOf<AFGCreature> InCreatureClass, int32 MinCreatures,
	                   int32 MaxCreatures, float InSpawnRadius);
};
