#include "Weapons/HP_PrecisionRifleDescriptor.h"

#include "Weapons/HP_PrecisionRifle.h"

UHP_PrecisionRifleDescriptor::UHP_PrecisionRifleDescriptor()
{
	// C'est ce lien que le jeu suit quand l'item est glisse dans un slot de main :
	// il spawne cette classe d'equipement et fait tout le pipeline lui-meme.
	mEquipmentClass = AHP_PrecisionRifle::StaticClass();

	mDisplayName = FText::FromString(TEXT("Fusil de precision"));
	mDescription = FText::FromString(TEXT("Fusil bolt-action a viseur. Clic droit pour viser, clic gauche pour tirer."));

	// Une arme ne s'empile pas.
	mStackSize = EStackSize::SS_ONE;
	mForm = EResourceForm::RF_SOLID;

	// Pas d'icone : le slot d'inventaire sera vide visuellement mais fonctionnel.
	// Une icone est un asset, donc c'est le seul morceau qui demandera l'editeur.
}

void UHP_PrecisionRifleDescriptor::PostInitProperties()
{
	Super::PostInitProperties();
	UpdateCachedStackSize();
}

void UHP_PrecisionRifleDescriptor::EnsureStackSizeCached()
{
	if (UHP_PrecisionRifleDescriptor* CDO = GetMutableDefault<UHP_PrecisionRifleDescriptor>())
	{
		CDO->UpdateCachedStackSize();
	}
}
