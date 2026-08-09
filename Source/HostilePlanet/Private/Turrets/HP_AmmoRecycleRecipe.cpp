#include "Turrets/HP_AmmoRecycleRecipe.h"

#include "Turrets/HP_AmmoDescriptor.h"
#include "Turrets/HP_CasingDescriptor.h"
#include "Turrets/HP_PowderDescriptor.h"

UHP_AmmoRecycleRecipe::UHP_AmmoRecycleRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Recyclage des douilles"));

	// 4 douilles + 1 poudre -> 4 munitions en 4 s : 60 munitions/min, à parité de débit avec la
	// production primaire mais moitié moins de poudre par munition. L'assembleur (2 entrées) est
	// la machine naturelle du mélange douille + poudre.
	mIngredients.Add(FItemAmount(UHP_CasingDescriptor::StaticClass(), 4));
	mIngredients.Add(FItemAmount(UHP_PowderDescriptor::StaticClass(), 1));
	mProduct.Add(FItemAmount(UHP_AmmoDescriptor::StaticClass(), 4));
	mManufactoringDuration = 4.f;

	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/AssemblerMk1/Build_AssemblerMk1.Build_AssemblerMk1_C"))));
}
