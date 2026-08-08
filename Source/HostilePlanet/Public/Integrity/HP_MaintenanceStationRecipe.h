#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_MaintenanceStationRecipe.generated.h"

/** Coût du poste de maintenance + « se pose à la build gun ». */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceStationRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_MaintenanceStationRecipe();
};
