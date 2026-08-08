#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_RepairToolRecipe.generated.h"

/** Recette de l'outil de réparation, fabriquée à l'atelier d'équipement. */
UCLASS()
class HOSTILEPLANET_API UHP_RepairToolRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_RepairToolRecipe();
};
