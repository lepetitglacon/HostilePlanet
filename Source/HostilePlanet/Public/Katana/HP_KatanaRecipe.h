#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_KatanaRecipe.generated.h"

/** Fabrication du katana mk1, à l'atelier d'équipement uniquement. */
UCLASS()
class HOSTILEPLANET_API UHP_KatanaRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_KatanaRecipe();
};
