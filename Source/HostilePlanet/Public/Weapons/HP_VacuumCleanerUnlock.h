#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_VacuumCleanerUnlock.generated.h"

/**
 * Débloque la recette du vacuum cleaner.
 *
 * Sous-classe obligatoire : `AddRecipe()` est derrière `WITH_EDITORONLY_DATA` (absente du build
 * Shipping), `mRecipes` est `protected`, et la classe de base est `abstract`. Voir
 * `UHP_RepairToolUnlock`.
 */
UCLASS()
class HOSTILEPLANET_API UHP_VacuumCleanerUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_VacuumCleanerUnlock();
};
