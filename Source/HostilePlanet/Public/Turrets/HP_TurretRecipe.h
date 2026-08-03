#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_TurretRecipe.generated.h"

/**
 * Le coût de construction de la tourelle, et le fait qu'elle se pose à la build gun.
 *
 * `mProducedIn` doit contenir BP_BuildGun : c'est ce qui distingue une recette de bâtiment d'une
 * recette d'atelier. Chemin relevé dans Recipe_RadarTower.uasset, pas deviné.
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_TurretRecipe();
};
