#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_TurretFireRecipe.generated.h"

/**
 * La recette *interne* que la tourelle fabrique en boucle : 1 munition -> 1 douille vide.
 *
 * Ce n'est PAS une recette de construction (pas de mProducedIn vers la build gun) : elle n'apparaît
 * dans aucun menu. Elle sert uniquement de « programme » à la machine — c'est elle qui définit le
 * slot d'entrée (cartouche), le slot de sortie (douille) et fait exister la barre de progression du
 * widget natif du constructor. AHP_BuildableTurret la force via SetRecipe() au BeginPlay.
 *
 * Un cycle de consommation = un tir : voir AHP_BuildableTurret::Factory_ConsumeIngredients.
 * La DURÉE du cycle (= le rechargement) est pilotée par la tourelle (GetProductionCycleTime override
 * -> FireInterval du composant), donc mManufactoringDuration ici n'est qu'un défaut de repli.
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretFireRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_TurretFireRecipe();
};
