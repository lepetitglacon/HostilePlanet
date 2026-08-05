#include "Turrets/HP_TurretFireRecipe.h"

#include "Turrets/HP_CasingDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_TurretFireRecipe::UHP_TurretFireRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Tir de tourelle"));

	// Ingrédient : 1 cartouche standard (Rifle Ammo), item réel du jeu.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Cartridge(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/Desc_CartridgeStandard.Desc_CartridgeStandard_C"));
	if (Cartridge.Succeeded())
	{
		mIngredients.Add(FItemAmount(Cartridge.Class, 1));
	}

	// Produit : 1 douille vide (notre descripteur maison).
	mProduct.Add(FItemAmount(UHP_CasingDescriptor::StaticClass(), 1));

	// Durée de repli : la tourelle override GetProductionCycleTime() sur son FireInterval, donc cette
	// valeur ne sert que si l'override est absent.
	mManufactoringDuration = 0.5f;

	// mProducedIn volontairement VIDE : recette interne, jamais dans un menu, jamais choisie à la main.
	// La tourelle l'impose elle-même via SetRecipe().
}
