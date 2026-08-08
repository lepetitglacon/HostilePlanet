#include "Integrity/HP_MaintenanceStationUnlock.h"

#include "Integrity/HP_MaintenanceStationRecipe.h"

UHP_MaintenanceStationUnlock::UHP_MaintenanceStationUnlock()
{
	// mRecipes est protected dans UFGUnlockRecipe : le constructeur est le seul endroit.
	mRecipes.AddUnique(UHP_MaintenanceStationRecipe::StaticClass());
}
