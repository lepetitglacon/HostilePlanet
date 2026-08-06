#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_MaintenanceKitSchematic.generated.h"

/** Le schematic qui porte le déblocage du kit de maintenance (#46). */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceKitSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_MaintenanceKitSchematic();
};
