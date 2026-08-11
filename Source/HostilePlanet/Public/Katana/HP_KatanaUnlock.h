#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_KatanaUnlock.generated.h"

/**
 * Sous-classe obligatoire : UFGUnlockRecipe::AddRecipe() n'existe pas en Shipping et
 * mRecipes est protected — le constructeur est le seul endroit d'où le remplir.
 */
UCLASS()
class HOSTILEPLANET_API UHP_KatanaUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_KatanaUnlock();
};
