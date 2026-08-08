#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_MaintenanceKitUnlock.generated.h"

/**
 * Débloque la recette du kit de maintenance.
 *
 * Sous-classe et non `UFGUnlockRecipe` directement, pour les trois mêmes raisons que
 * `UHP_TurretUnlock` : `AddRecipe()` est derrière `WITH_EDITORONLY_DATA` (absente du build Shipping
 * que produit alpakit), `mRecipes` est `protected`, et la classe de base est `abstract`.
 */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceKitUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_MaintenanceKitUnlock();
};
