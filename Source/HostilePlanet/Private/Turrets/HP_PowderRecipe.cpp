#include "Turrets/HP_PowderRecipe.h"

#include "Turrets/HP_PowderDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_PowderRecipe::UHP_PowderRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Poudre"));

	// 2 cuivre -> 1 poudre en 2 s : 30 poudre/min pour 60 cuivre/min. La branche cuivre entière
	// (Copper -> Poudre -> Munition) tient sur un seul constructeur par étage.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> CopperIngot(
		TEXT("/Game/FactoryGame/Resource/Parts/CopperIngot/Desc_CopperIngot.Desc_CopperIngot_C"));
	if (CopperIngot.Succeeded())
	{
		mIngredients.Add(FItemAmount(CopperIngot.Class, 2));
	}

	mProduct.Add(FItemAmount(UHP_PowderDescriptor::StaticClass(), 1));
	mManufactoringDuration = 2.f;

	// Constructeur pour l'échelle, établi pour le dépannage (même logique que le kit de maintenance :
	// à court de munitions en plein assaut, on doit pouvoir en refaire à la main).
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkBenchComponent.BP_WorkBenchComponent_C"))));
}
