#include "Turrets/HP_AmmoSourceRecipe.h"

#include "Turrets/HP_AmmoSourceDescriptor.h"

UHP_AmmoSourceRecipe::UHP_AmmoSourceRecipe()
{
	mDisplayNameOverride = true;
	mDisplayName = FText::FromString(TEXT("Source de munitions (test)"));

	// Produit : le descripteur (ce que le menu affiche).
	mProduct.Add(FItemAmount(UHP_AmmoSourceDescriptor::StaticClass(), 1));

	// Gratuite : c'est un outil de test, pas un bâtiment à farmer. mIngredients volontairement vide.

	// « Produit dans » la build gun => recette de construction.
	mProducedIn.Add(TSoftClassPtr<UObject>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}
