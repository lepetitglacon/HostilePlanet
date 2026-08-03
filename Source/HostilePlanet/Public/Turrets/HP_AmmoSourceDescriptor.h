#pragma once

#include "CoreMinimal.h"
#include "Resources/FGBuildingDescriptor.h"
#include "HP_AmmoSourceDescriptor.generated.h"

/**
 * Ce que le menu de construction montre pour la Source de munitions (test) : nom, icône, catégorie,
 * et la classe à poser. Tout en C++, icône/catégorie empruntées (voir UHP_TurretDescriptor).
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoSourceDescriptor : public UFGBuildingDescriptor
{
	GENERATED_BODY()

public:
	UHP_AmmoSourceDescriptor();
};
