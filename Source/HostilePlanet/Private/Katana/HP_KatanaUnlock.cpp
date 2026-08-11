#include "Katana/HP_KatanaUnlock.h"

#include "Katana/HP_KatanaRecipe.h"

UHP_KatanaUnlock::UHP_KatanaUnlock()
{
	mRecipes.AddUnique(UHP_KatanaRecipe::StaticClass());
}
