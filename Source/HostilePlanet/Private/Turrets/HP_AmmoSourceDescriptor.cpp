#include "Turrets/HP_AmmoSourceDescriptor.h"

#include "Turrets/HP_BuildableAmmoSource.h"
#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_AmmoSourceDescriptor::UHP_AmmoSourceDescriptor()
{
	mBuildableClass = AHP_BuildableAmmoSource::StaticClass();

	mDisplayName = FText::FromString(TEXT("Source de munitions (test)"));
	mDescription = FText::FromString(
		TEXT("Produit des munitions a l'infini (~100/min) pour tester le convoyage vers les tourelles."));

	// Même rayon que la tourelle : Organisation > Tours. Chemins relevés (voir UHP_TurretDescriptor).
	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/BC_Organization.BC_Organization_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	static ConstructorHelpers::FClassFinder<UFGCategory> SubCategory(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/Sub_Organisation/SC_Towers.SC_Towers_C"));
	if (SubCategory.Succeeded())
	{
		mSubCategories.Add(SubCategory.Class);
	}

	// Icône empruntée à la munition : évocateur pour une source de munitions.
	static ConstructorHelpers::FObjectFinder<UTexture2D> Icon(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/UI/Rifle_Magazine_256.Rifle_Magazine_256"));
	if (Icon.Succeeded())
	{
		mSmallIcon = Icon.Object;
		mPersistentBigIcon = Icon.Object;
	}
}
