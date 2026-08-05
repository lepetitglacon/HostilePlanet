#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_NestRecipe.generated.h"

/** Coût de construction du nid + « se pose à la build gun » (mProducedIn = BP_BuildGun). */
UCLASS()
class HOSTILEPLANET_API UHP_NestRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_NestRecipe();
};
