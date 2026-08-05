#include "Turrets/HP_TurretRecipe.h"

#include "Turrets/HP_TurretDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_TurretRecipe::UHP_TurretRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Tourelle de defense"));

	// Produit : le descripteur, pas le buildable. C'est lui que le menu de construction affiche.
	mProduct.Add(FItemAmount(UHP_TurretDescriptor::StaticClass(), 1));

	// Coût volontairement modeste : on veut pouvoir en poser dix pour tester une défense,
	// pas farmer. L'économie de guerre (munitions, acier) viendra quand la mécanique tiendra.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
	if (IronPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(IronPlate.Class, 10));
	}

	// « Produit dans » la build gun => recette de construction. Sans ça, la recette existe mais
	// n'apparaît nulle part.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}
