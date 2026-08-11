#include "Turrets/HP_AmmoRecipe.h"

#include "Turrets/HP_AmmoDescriptor.h"
#include "Turrets/HP_CasingDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_AmmoRecipe::UHP_AmmoRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Munition de tourelle"));

	// 2 douilles + 1 poudre -> 2 munitions en 2 s = 60 munitions/min : UN assembleur nourrit UNE
	// tourelle qui tire en continu (1 tir/s). Le ratio 1 poudre pour 2 munitions fait de la poudre
	// — donc du soufre — le vrai coût d'un tir.
	mIngredients.Add(FItemAmount(UHP_CasingDescriptor::StaticClass(), 2));

	// Poudre noire VANILLA : l'item du jeu, pas un doublon maison.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> BlackPowder(
		TEXT("/Game/FactoryGame/Resource/Parts/GunPowder/Desc_Gunpowder.Desc_Gunpowder_C"));
	if (BlackPowder.Succeeded())
	{
		mIngredients.Add(FItemAmount(BlackPowder.Class, 1));
	}

	mProduct.Add(FItemAmount(UHP_AmmoDescriptor::StaticClass(), 2));
	mManufactoringDuration = 2.f;

	// Assembleur : deux entrées, c'est la machine du mélange douille + poudre.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/AssemblerMk1/Build_AssemblerMk1.Build_AssemblerMk1_C"))));

	// Établi pour le dépannage, exactement comme la douille (UHP_CasingRecipe) : à sec en plein
	// assaut, on doit pouvoir recharger quelques munitions à la main sans attendre une chaîne de
	// production. L'assembleur reste la seule voie viable à l'échelle — 2 s par lot de 2 à la main,
	// personne n'alimente une tourelle comme ça.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkBenchComponent.BP_WorkBenchComponent_C"))));
}
