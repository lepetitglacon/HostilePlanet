#include "Turrets/HP_GunBarrelRecipe.h"

#include "Turrets/HP_GunBarrelDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_GunBarrelRecipe::UHP_GunBarrelRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Canon de tourelle"));

	// 3 tubes -> 1 canon en 6 s : 10 canons/min, largement assez pour un bâtiment qui en demande
	// deux — le canon doit coûter de l'acier sans faire de la tourelle un mur de grind.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> SteelPipe(
		TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/Desc_SteelPipe.Desc_SteelPipe_C"));
	if (SteelPipe.Succeeded())
	{
		mIngredients.Add(FItemAmount(SteelPipe.Class, 3));
	}

	mProduct.Add(FItemAmount(UHP_GunBarrelDescriptor::StaticClass(), 1));
	mManufactoringDuration = 6.f;

	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));
}
