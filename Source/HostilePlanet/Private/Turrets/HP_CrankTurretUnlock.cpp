#include "Turrets/HP_CrankTurretUnlock.h"

#include "Turrets/HP_CrankTurretRecipe.h"

UHP_CrankTurretUnlock::UHP_CrankTurretUnlock()
{
	mRecipes.AddUnique(UHP_CrankTurretRecipe::StaticClass());
}
