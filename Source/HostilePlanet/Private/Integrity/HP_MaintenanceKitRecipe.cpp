#include "Integrity/HP_MaintenanceKitRecipe.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_MaintenanceKitRecipe::UHP_MaintenanceKitRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Kit de maintenance"));

	mProduct.Add(FItemAmount(UHP_MaintenanceKitDescriptor::StaticClass(), 1));

	// Plaque de fer renforcee : disponible des le debut de la progression, et deja le materiau des
	// reparations « lourdes » dans l'imaginaire du jeu. Le kit doit couter quelque chose sans
	// dependre d'une usine avancee — on se fait harceler bien avant d'avoir des circuits.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> ReinforcedPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlateReinforced/Desc_IronPlateReinforced.Desc_IronPlateReinforced_C"));
	if (ReinforcedPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(ReinforcedPlate.Class, 2));
	}

	// Constructeur : une entree, une sortie — la machine la plus simple, et celle que le joueur a
	// forcement quand le harcelement commence.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));

	mManufactoringDuration = 6.f;
}
