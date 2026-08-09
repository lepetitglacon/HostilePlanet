#include "Turrets/HP_TurretUnlock.h"

#include "Turrets/HP_TurretRecipe.h"
#include "Turrets/HP_AmmoSourceRecipe.h"
#include "Turrets/HP_GunBarrelRecipe.h"
#include "Turrets/HP_CasingRecipe.h"
#include "Turrets/HP_AmmoRecipe.h"

UHP_TurretUnlock::UHP_TurretUnlock()
{
	// mRecipes est protected dans UFGUnlockRecipe : c'est le seul endroit d'où on peut le remplir.
	// Un même unlock peut débloquer plusieurs recettes -> le milestone livre TOUTE la chaîne (#58) :
	// le bâtiment, son canon, ses douilles, ses munitions — et la source de test.
	//
	// La POUDRE NOIRE n'est pas là : c'est un item vanilla, débloqué par la recherche MAM « Soufre ».
	// C'est volontaire — le mod ne redistribue pas les recettes du jeu.
	mRecipes.AddUnique(UHP_TurretRecipe::StaticClass());
	mRecipes.AddUnique(UHP_GunBarrelRecipe::StaticClass());
	mRecipes.AddUnique(UHP_CasingRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoSourceRecipe::StaticClass());
}
