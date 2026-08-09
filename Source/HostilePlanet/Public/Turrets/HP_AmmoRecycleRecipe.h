#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_AmmoRecycleRecipe.generated.h"

/**
 * Douilles + Poudre → Munitions (#58), le RECYCLAGE : 4 douilles + 1 poudre → 4 munitions, à
 * l'assembleur. Deux fois plus de munitions par poudre que la production primaire — ramasser ses
 * douilles après un assaut divise le coût en cuivre par deux (README > Économie de guerre).
 * C'est la recette qui ferme la boucle tir → douille → munition.
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoRecycleRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_AmmoRecycleRecipe();
};
