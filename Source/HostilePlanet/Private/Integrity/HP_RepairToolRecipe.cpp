#include "Integrity/HP_RepairToolRecipe.h"

#include "Integrity/HP_RepairToolDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_RepairToolRecipe::UHP_RepairToolRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Outil de reparation"));

	mProduct.Add(FItemAmount(UHP_RepairToolDescriptor::StaticClass(), 1));

	// Plaque de fer renforcee + rotor : deux pieces de debut de progression, et les memes materiaux
	// que le kit — la reparation a une famille de composants, pas une liste au hasard.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> ReinforcedPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlateReinforced/Desc_IronPlateReinforced.Desc_IronPlateReinforced_C"));
	if (ReinforcedPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(ReinforcedPlate.Class, 4));
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Rotor(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/Desc_Rotor.Desc_Rotor_C"));
	if (Rotor.Succeeded())
	{
		mIngredients.Add(FItemAmount(Rotor.Class, 2));
	}

	// UNIQUEMENT l'atelier d'equipement, et c'est le point : le poste de maintenance a desormais la
	// silhouette de cet etabli. L'endroit ou l'on fabrique l'outil et l'endroit ou l'on gere
	// l'entretien racontent la meme chose.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkshopComponent.BP_WorkshopComponent_C"))));

	mManufactoringDuration = 10.f;
}
