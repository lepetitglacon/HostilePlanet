#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_NestSchematic.generated.h"

/** Déblocage de la recette du nid. EST_Custom = acquis d'emblée. Seul objet à enregistrer (SML remonte le reste). */
UCLASS()
class HOSTILEPLANET_API UHP_NestSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_NestSchematic();
};
