#pragma once

#include "CoreMinimal.h"
#include "Resources/FGBuildingDescriptor.h"
#include "HP_NestDescriptor.generated.h"

/** Ce que le menu de construction montre pour le nid (nom/icône/catégorie) + la classe posée. */
UCLASS()
class HOSTILEPLANET_API UHP_NestDescriptor : public UFGBuildingDescriptor
{
	GENERATED_BODY()

public:
	UHP_NestDescriptor();
};
