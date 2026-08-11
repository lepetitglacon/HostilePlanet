#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_VacuumCleanerRecipe.generated.h"

/** Recette du vacuum cleaner (#87), fabriquée à l'atelier d'équipement. Palier mécanique. */
UCLASS()
class HOSTILEPLANET_API UHP_VacuumCleanerRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_VacuumCleanerRecipe();
};
