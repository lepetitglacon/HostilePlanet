#include "Integrity/HP_MaintenanceKitUnlock.h"

#include "Integrity/HP_MaintenanceKitRecipe.h"

UHP_MaintenanceKitUnlock::UHP_MaintenanceKitUnlock()
{
	// mRecipes est protected : ce constructeur est le seul endroit d'ou on peut le remplir.
	mRecipes.AddUnique(UHP_MaintenanceKitRecipe::StaticClass());
}
