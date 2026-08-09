#include "Turrets/HP_ComponentsUnlock.h"

#include "Turrets/HP_GunBarrelRecipe.h"
#include "Turrets/HP_CasingRecipe.h"
#include "Turrets/HP_AmmoRecipe.h"

UHP_ComponentsUnlock::UHP_ComponentsUnlock()
{
	// mRecipes est protected dans UFGUnlockRecipe : c'est le seul endroit d'où on peut le remplir.
	//
	// Les trois composants, et rien d'autre. Pas de recette de bâtiment ici — c'est justement ce
	// découplage qui permet de refondre la tourelle sans toucher à l'économie des munitions.
	//
	// La POUDRE NOIRE n'y est pas : item vanilla, débloqué par la recherche MAM « Soufre ». Le mod
	// ne redistribue pas les recettes du jeu.
	mRecipes.AddUnique(UHP_GunBarrelRecipe::StaticClass());
	mRecipes.AddUnique(UHP_CasingRecipe::StaticClass());
	mRecipes.AddUnique(UHP_AmmoRecipe::StaticClass());
}
