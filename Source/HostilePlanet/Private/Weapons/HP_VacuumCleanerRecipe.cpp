#include "Weapons/HP_VacuumCleanerRecipe.h"

#include "Weapons/HP_VacuumCleanerDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_VacuumCleanerRecipe::UHP_VacuumCleanerRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Vacuum cleaner"));

	mProduct.Add(FItemAmount(UHP_VacuumCleanerDescriptor::StaticClass(), 1));

	// Palier MÉCANIQUE, sans électronique : un rotor qui souffle, une carcasse de plaques, du
	// câble pour le tout. Les roombas (#97), eux, exigeront ordinateurs et batteries.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Rotor(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/Desc_Rotor.Desc_Rotor_C"));
	if (Rotor.Succeeded())
	{
		mIngredients.Add(FItemAmount(Rotor.Class, 2));
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> ReinforcedPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlateReinforced/Desc_IronPlateReinforced.Desc_IronPlateReinforced_C"));
	if (ReinforcedPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(ReinforcedPlate.Class, 4));
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Cable(
		TEXT("/Game/FactoryGame/Resource/Parts/Cable/Desc_Cable.Desc_Cable_C"));
	if (Cable.Succeeded())
	{
		mIngredients.Add(FItemAmount(Cable.Class, 10));
	}

	// Uniquement l'atelier d'équipement, comme les autres outils en main du mod.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkshopComponent.BP_WorkshopComponent_C"))));

	mManufactoringDuration = 15.f;
}
