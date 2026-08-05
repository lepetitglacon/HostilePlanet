#include "Nests/HP_NestRecipe.h"

#include "Nests/HP_NestDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_NestRecipe::UHP_NestRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Nid alien"));

	// Produit = le DESCRIPTEUR (pas le buildable).
	mProduct.Add(FItemAmount(UHP_NestDescriptor::StaticClass(), 1));

	// Coût symbolique pour le dev (piège : coût nul => l'animation de construction ne finit jamais).
	// L'équilibrage viendra avec le vrai système de nids.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
	if (IronPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(IronPlate.Class, 1));
	}

	// « Produit dans » la build gun => recette de CONSTRUCTION (sinon invisible partout).
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}
