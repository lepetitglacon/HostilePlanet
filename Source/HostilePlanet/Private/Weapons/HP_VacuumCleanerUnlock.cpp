#include "Weapons/HP_VacuumCleanerUnlock.h"

#include "Weapons/HP_VacuumCleanerRecipe.h"

UHP_VacuumCleanerUnlock::UHP_VacuumCleanerUnlock()
{
	// mRecipes est protected : ce constructeur est le seul endroit d'où on peut le remplir.
	mRecipes.AddUnique(UHP_VacuumCleanerRecipe::StaticClass());
}
