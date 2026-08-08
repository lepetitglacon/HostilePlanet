#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_MaintenanceStationUnlock.generated.h"

/** « La recette du poste est acquise ». Sous-classe obligatoire : AddRecipe absent en Shipping. */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceStationUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_MaintenanceStationUnlock();
};
