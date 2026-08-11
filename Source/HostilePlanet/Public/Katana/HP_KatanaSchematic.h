#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_KatanaSchematic.generated.h"

/** Déblocage du katana mk1. EST_Custom = acquis d'emblée pendant le développement. */
UCLASS()
class HOSTILEPLANET_API UHP_KatanaSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_KatanaSchematic();
};
