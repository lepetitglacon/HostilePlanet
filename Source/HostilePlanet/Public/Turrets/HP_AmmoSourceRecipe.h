#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_AmmoSourceRecipe.generated.h"

/**
 * Recette de construction de la Source de munitions (test) : gratuite, posée à la build gun.
 * Débloquée par le même schematic que la tourelle (voir UHP_TurretUnlock).
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoSourceRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_AmmoSourceRecipe();
};
