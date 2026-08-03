#pragma once

#include "CoreMinimal.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "HP_TurretUnlock.generated.h"

/**
 * Le déblocage « la recette de tourelle est acquise », porté par UHP_TurretSchematic.
 *
 * Pourquoi une sous-classe plutôt que d'utiliser UFGUnlockRecipe directement :
 *
 * 1. `UFGUnlockRecipe::AddRecipe()` est derrière `#if WITH_EDITORONLY_DATA` — elle n'existe pas
 *    dans le build Shipping que produit alpakit. L'appeler ne compile que dans l'éditeur.
 * 2. Le tableau `mRecipes` est `protected` : seule une sous-classe peut le remplir.
 * 3. `UFGUnlockRecipe` est déclarée `abstract` — elle n'est pas censée être instanciée telle quelle.
 *
 * Les trois pointent vers la même réponse : hériter, et renseigner mRecipes au constructeur.
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretUnlock : public UFGUnlockRecipe
{
	GENERATED_BODY()

public:
	UHP_TurretUnlock();
};
