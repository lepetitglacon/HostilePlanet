#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_CrankTurretUnlock.generated.h"

/**
 * Le déblocage de la recette du poste de tir à manivelle (#86).
 *
 * Sous-classe et non `UFGUnlockRecipe` nue, pour les trois raisons détaillées dans
 * `UHP_TurretUnlock` : `AddRecipe()` n'existe pas en Shipping, `mRecipes` est protected, et la
 * classe de base est abstraite.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CrankTurretUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_CrankTurretUnlock();
};
