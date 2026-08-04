#include "Nests/HP_NestUnlock.h"

#include "Nests/HP_NestRecipe.h"

UHP_NestUnlock::UHP_NestUnlock()
{
	// Seul endroit d'où remplir mRecipes (protected).
	mRecipes.AddUnique(UHP_NestRecipe::StaticClass());
}
