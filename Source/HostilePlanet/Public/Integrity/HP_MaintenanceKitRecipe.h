#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_MaintenanceKitRecipe.generated.h"

/** Kit de maintenance : 2 plaques de fer renforcées → 1 kit, à l'établi, à l'établi spécialisé ou au Constructeur (#46). */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceKitRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_MaintenanceKitRecipe();
};
