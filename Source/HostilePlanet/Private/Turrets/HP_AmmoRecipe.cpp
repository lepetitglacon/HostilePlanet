#include "Turrets/HP_AmmoRecipe.h"

#include "Turrets/HP_AmmoDescriptor.h"
#include "Turrets/HP_PowderDescriptor.h"

UHP_AmmoRecipe::UHP_AmmoRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Munition de tourelle"));

	// 1 poudre -> 2 munitions en 2 s : 60 munitions/min. Une tourelle à 1 tir/s consomme 60/min —
	// UN constructeur nourrit UNE tourelle en continu, le surplus se stocke pour les pics.
	mIngredients.Add(FItemAmount(UHP_PowderDescriptor::StaticClass(), 1));
	mProduct.Add(FItemAmount(UHP_AmmoDescriptor::StaticClass(), 2));
	mManufactoringDuration = 2.f;

	// Constructeur pour l'échelle, établi pour le dépannage en plein assaut.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkBenchComponent.BP_WorkBenchComponent_C"))));
}
