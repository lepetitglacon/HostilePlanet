#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_PowderRecipe.generated.h"

/**
 * Copper → Poudre (#58) : 2 lingots de cuivre → 1 poudre, au constructeur (30/min).
 * Débloquée par le milestone tourelle (UHP_TurretUnlock). Ratios à équilibrer en jeu.
 */
UCLASS()
class HOSTILEPLANET_API UHP_PowderRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_PowderRecipe();
};
