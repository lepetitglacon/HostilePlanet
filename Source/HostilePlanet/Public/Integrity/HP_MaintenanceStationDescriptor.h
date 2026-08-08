#pragma once

#include "CoreMinimal.h"
#include "Resources/FGBuildingDescriptor.h"
#include "HP_MaintenanceStationDescriptor.generated.h"

/** Fiche du poste de maintenance dans le menu de construction (#60). Membres protected -> sous-classe. */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceStationDescriptor : public UFGBuildingDescriptor
{
	GENERATED_BODY()

public:
	UHP_MaintenanceStationDescriptor();
};
