#include "Integrity/HP_RepairToolUnlock.h"

#include "Integrity/HP_RepairToolRecipe.h"

UHP_RepairToolUnlock::UHP_RepairToolUnlock()
{
	// mRecipes est protected : ce constructeur est le seul endroit d'ou on peut le remplir.
	mRecipes.AddUnique(UHP_RepairToolRecipe::StaticClass());
}
