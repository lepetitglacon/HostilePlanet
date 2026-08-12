#include "Turrets/HP_CrankTurretRecipe.h"

#include "Turrets/HP_CrankTurretDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_CrankTurretRecipe::UHP_CrankTurretRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Poste de tir a manivelle"));

	// Produit le DESCRIPTEUR, pas le pawn : c'est lui que le menu de construction affiche.
	mProduct.Add(FItemAmount(UHP_CrankTurretDescriptor::StaticClass(), 1));

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
	if (IronPlate.Succeeded())
	{
		mIngredients.Add(FItemAmount(IronPlate.Class, 20));
	}

	// Le rotor EST la manivelle — le seul ingrédient qui raconte l'objet.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Rotor(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/Desc_Rotor.Desc_Rotor_C"));
	if (Rotor.Succeeded())
	{
		mIngredients.Add(FItemAmount(Rotor.Class, 4));
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Concrete(
		TEXT("/Game/FactoryGame/Resource/Parts/Cement/Desc_Cement.Desc_Cement_C"));
	if (Concrete.Succeeded())
	{
		mIngredients.Add(FItemAmount(Concrete.Class, 15));
	}

	// « Produit dans » la build gun => recette de construction. Sans ça, la recette existe mais
	// n'apparaît nulle part.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}
