#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_GunBarrelRecipe.generated.h"

/**
 * Steel → Canon (#58) : 3 tubes d'acier → 1 canon de tourelle, au constructeur (10/min).
 * Le maillon qui accroche la tourelle à la production d'acier (Iron → Steel est vanilla).
 */
UCLASS()
class HOSTILEPLANET_API UHP_GunBarrelRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_GunBarrelRecipe();
};
