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

	// TROIS ENDROITS DE FABRICATION, et ce n'est pas de la generosite.
	//
	// Le kit sert a REPARER, c'est-a-dire au pire moment : on rentre d'expedition, l'usine est
	// abimee, et c'est exactement la qu'on n'a pas envie de decouvrir qu'il faut d'abord monter une
	// chaine de production. Le jeu fait pareil pour ses propres consommables de depannage — la
	// capsule d'ADN alien se fabrique au constructeur ET a l'etabli.
	//
	// L'etabli et l'etabli specialise coutent du temps et des clics au joueur ; le constructeur
	// coute des machines. Le premier depanne, le second passe a l'echelle.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C"))));

	// Etabli manuel.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkBenchComponent.BP_WorkBenchComponent_C"))));

	// Etabli specialise (celui de l'equipement) : c'est la que le joueur cherche naturellement un
	// consommable de terrain, et c'est la que tu l'as cherche.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BP_WorkshopComponent.BP_WorkshopComponent_C"))));

	mManufactoringDuration = 6.f;
}
