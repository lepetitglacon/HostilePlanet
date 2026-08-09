#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_ComponentsUnlock.generated.h"

/**
 * Le déblocage des COMPOSANTS de défense : canon, douilles, munitions (#58).
 *
 * Séparé du déblocage de la tourelle à dessein : le bâtiment va être retravaillé, les composants
 * non. Un canon reste un canon, une munition reste une munition — ils survivent à la refonte, et
 * restent productibles et testables pendant qu'elle a lieu.
 *
 * Sous-classe pour les trois mêmes raisons que UHP_TurretUnlock : `AddRecipe()` n'existe pas en
 * Shipping, `mRecipes` est protected, et `UFGUnlockRecipe` est abstract.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ComponentsUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_ComponentsUnlock();
};
