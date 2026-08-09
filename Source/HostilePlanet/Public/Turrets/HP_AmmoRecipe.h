#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_AmmoRecipe.generated.h"

/**
 * Poudre → Munition (#58), la production PRIMAIRE : 1 poudre → 2 munitions, au constructeur
 * (60/min — de quoi nourrir une tourelle à un tir/seconde). Le recyclage des douilles
 * (UHP_AmmoRecycleRecipe) fait mieux, mais exige de ramasser.
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_AmmoRecipe();
};
