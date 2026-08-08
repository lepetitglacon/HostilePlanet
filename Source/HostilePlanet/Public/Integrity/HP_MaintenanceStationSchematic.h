#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_MaintenanceStationSchematic.generated.h"

/** Déblocage du poste de maintenance. EST_Custom : acquis d'emblée (cheats d'abord). */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceStationSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_MaintenanceStationSchematic();
};
