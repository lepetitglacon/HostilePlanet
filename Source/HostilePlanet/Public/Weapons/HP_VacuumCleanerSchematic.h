#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_VacuumCleanerSchematic.generated.h"

/** Rend la recette du vacuum cleaner disponible. */
UCLASS()
class HOSTILEPLANET_API UHP_VacuumCleanerSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_VacuumCleanerSchematic();
};
