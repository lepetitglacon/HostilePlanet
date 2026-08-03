#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_TurretSchematic.generated.h"

/**
 * Le déblocage de la recette de tourelle.
 *
 * Type EST_Custom : débloqué d'emblée, sans milestone ni coût — cohérent avec « les cheats
 * d'abord ». La progression (README : les tourelles se découvrent en phase 2) se branchera quand
 * le bâtiment aura fait ses preuves ; il suffira alors de passer en EST_Milestone et de remplir
 * mCost et mTechTier.
 *
 * C'est le SEUL objet à enregistrer : SML remonte tout seul les recettes qu'un schematic
 * référence (ModContentRegistry::AutoRegisterSchematicReferences).
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_TurretSchematic();
};
