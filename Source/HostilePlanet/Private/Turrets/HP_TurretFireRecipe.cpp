#include "Turrets/HP_TurretFireRecipe.h"

#include "Turrets/HP_AmmoDescriptor.h"
#include "Turrets/HP_CasingDescriptor.h"

UHP_TurretFireRecipe::UHP_TurretFireRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Tir de tourelle"));

	// Ingrédient : 1 munition du mod (#58 — la cartouche vanilla n'était qu'un bouche-trou).
	mIngredients.Add(FItemAmount(UHP_AmmoDescriptor::StaticClass(), 1));

	// Produit : 1 douille vide (notre descripteur maison).
	mProduct.Add(FItemAmount(UHP_CasingDescriptor::StaticClass(), 1));

	// Durée de repli : la tourelle override GetProductionCycleTime() sur son FireInterval, donc cette
	// valeur ne sert que si l'override est absent.
	mManufactoringDuration = 0.5f;

	// mProducedIn volontairement VIDE : recette interne, jamais dans un menu, jamais choisie à la main.
	// La tourelle l'impose elle-même via SetRecipe().
}
