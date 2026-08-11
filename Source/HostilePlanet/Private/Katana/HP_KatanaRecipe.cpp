#include "Katana/HP_KatanaRecipe.h"

#include "Katana/HP_KatanaDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_KatanaRecipe::UHP_KatanaRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Katana"));

	mProduct.Add(FItemAmount(UHP_KatanaDescriptor::StaticClass(), 1));

	// Une lame se forge : plaques renforcées pour le corps, du câble pour la tresse de la
	// poignée. Deux pièces de début de progression — c'est l'arme early du mod.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> ReinforcedPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlateReinforced/Desc_IronPlateReinforced.Desc_IronPlateReinforced_C"));
	if (ReinforcedPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(ReinforcedPlate.Class, 5));
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Wire(
		TEXT("/Game/FactoryGame/Resource/Parts/Wire/Desc_Wire.Desc_Wire_C"));
	if (Wire.Succeeded())
	{
		mIngredients.Add(FItemAmount(Wire.Class, 50));
	}

	// L'atelier d'équipement, comme tous les équipements en main.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkshopComponent.BP_WorkshopComponent_C"))));

	mManufactoringDuration = 15.f;
}
