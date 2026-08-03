#include "Turrets/HP_TurretUnlock.h"

#include "Turrets/HP_TurretRecipe.h"
#include "Turrets/HP_AmmoSourceRecipe.h"

UHP_TurretUnlock::UHP_TurretUnlock()
{
	// mRecipes est protected dans UFGUnlockRecipe : c'est le seul endroit d'où on peut le remplir.
	// Un même unlock peut débloquer plusieurs recettes -> tourelle + source de test d'un coup.
	mRecipes.AddUnique(UHP_TurretRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoSourceRecipe::StaticClass());
}
