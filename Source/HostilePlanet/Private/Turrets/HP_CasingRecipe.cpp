#include "Turrets/HP_CasingRecipe.h"

#include "Turrets/HP_CasingDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_CasingRecipe::UHP_CasingRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Douilles vides"));

	// 1 feuille de cuivre -> 4 douilles en 4 s = 60 douilles/min : de quoi armer une tourelle de
	// zéro en une minute. En régime établi on tourne bien en dessous — les douilles reviennent.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> CopperSheet(
		TEXT("/Game/FactoryGame/Resource/Parts/CopperSheet/Desc_CopperSheet.Desc_CopperSheet_C"));
	if (CopperSheet.Succeeded())
	{
		mIngredients.Add(FItemAmount(CopperSheet.Class, 1));
	}

	mProduct.Add(FItemAmount(UHP_CasingDescriptor::StaticClass(), 4));
	mManufactoringDuration = 4.f;

	// Constructeur pour l'échelle, établi pour le dépannage : à court de douilles en plein assaut,
	// on doit pouvoir en refaire à la main (même logique que le kit de maintenance).
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkBenchComponent.BP_WorkBenchComponent_C"))));
}
