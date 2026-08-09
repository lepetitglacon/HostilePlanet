#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_ComponentsSchematic.generated.h"

/**
 * Le milestone des composants de défense (#58) : canon, douilles, munitions.
 *
 * C'est le vrai gate du mod côté économie — celui qui ouvre la chaîne de production, pas celui qui
 * pose un bâtiment. Il est donc indépendant de UHP_TurretSchematic, qui suivra la refonte du
 * bâtiment.
 *
 * SML remonte tout seul les recettes qu'un schematic référence
 * (ModContentRegistry::AutoRegisterSchematicReferences) : enregistrer ce schematic suffit à publier
 * les trois recettes et leurs descripteurs.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ComponentsSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_ComponentsSchematic();
};
