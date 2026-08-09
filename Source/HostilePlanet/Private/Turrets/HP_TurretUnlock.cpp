#include "Turrets/HP_TurretUnlock.h"

#include "Turrets/HP_TurretRecipe.h"
#include "Turrets/HP_AmmoSourceRecipe.h"
#include "Turrets/HP_GunBarrelRecipe.h"
#include "Turrets/HP_PowderRecipe.h"
#include "Turrets/HP_AmmoRecipe.h"
#include "Turrets/HP_AmmoRecycleRecipe.h"

UHP_TurretUnlock::UHP_TurretUnlock()
{
	// mRecipes est protected dans UFGUnlockRecipe : c'est le seul endroit d'où on peut le remplir.
	// Un même unlock peut débloquer plusieurs recettes -> le milestone livre TOUTE la chaîne (#58) :
	// le bâtiment, ses pièces, ses munitions, le recyclage — et la source de test.
	mRecipes.AddUnique(UHP_TurretRecipe::StaticClass());
	mRecipes.AddUnique(UHP_GunBarrelRecipe::StaticClass());
	mRecipes.AddUnique(UHP_PowderRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoRecycleRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoSourceRecipe::StaticClass());
}
