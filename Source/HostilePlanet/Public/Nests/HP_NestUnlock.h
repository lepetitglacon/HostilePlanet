#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_NestUnlock.generated.h"

/**
 * Sous-classe OBLIGATOIRE : UFGUnlockRecipe::AddRecipe() est éditeur-only (absent en Shipping),
 * mRecipes est protected, et UFGUnlockRecipe est abstract. On remplit mRecipes au constructeur.
 */
UCLASS()
class HOSTILEPLANET_API UHP_NestUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_NestUnlock();
};
