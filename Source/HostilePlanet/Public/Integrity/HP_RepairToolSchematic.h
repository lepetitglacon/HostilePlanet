#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_RepairToolSchematic.generated.h"

/** Rend la recette de l'outil de réparation disponible. */
UCLASS()
class HOSTILEPLANET_API UHP_RepairToolSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_RepairToolSchematic();
};
