#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_RepairToolUnlock.generated.h"

/**
 * Débloque la recette de l'outil de réparation.
 *
 * Sous-classe et non `UFGUnlockRecipe` directement, pour les mêmes trois raisons que
 * `UHP_MaintenanceKitUnlock` : `AddRecipe()` est derrière `WITH_EDITORONLY_DATA` (absente du build
 * Shipping que produit alpakit), `mRecipes` est `protected`, et la classe de base est `abstract`.
 */
UCLASS()
class HOSTILEPLANET_API UHP_RepairToolUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_RepairToolUnlock();
};
