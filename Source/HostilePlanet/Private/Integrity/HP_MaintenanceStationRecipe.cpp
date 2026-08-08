#include "Integrity/HP_MaintenanceStationRecipe.h"

#include "Integrity/HP_MaintenanceStationDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_MaintenanceStationRecipe::UHP_MaintenanceStationRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Poste de maintenance"));

	// Produit : le DESCRIPTEUR (piège classique : jamais le buildable).
	mProduct.Add(FItemAmount(UHP_MaintenanceStationDescriptor::StaticClass(), 1));

	// Coût modeste (>= 1 item obligatoire : un coût nul fige l'animation de construction).
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
	if (IronPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(IronPlate.Class, 10));
	}

	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}
