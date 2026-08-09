#include "Turrets/HP_AmmoDescriptor.h"

#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_AmmoDescriptor::UHP_AmmoDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Munition de tourelle"));
	mDescription = FText::FromString(
		TEXT("Une douille rechargee de poudre noire. Chaque tir la consomme et rend la douille : ")
		TEXT("seule la poudre part en fumee."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Munition"));

	// Consommable de masse qui transite sur convoyeur : gros stack, comme la douille qu'elle redevient.
	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_HUGE;
	mCanBeDiscarded = true;

	// --- Assets réutilisés du jeu. ⚠️ ConstructorHelpers UNIQUEMENT ici (fatal hors constructeur).

	// MESH CONVOYEUR : le chargeur que le fusil vanilla éjecte au sol — indispensable, sans lui
	// l'item est invisible/instable sur tapis et au sol (voir UHP_CasingDescriptor).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> AmmoMesh(
		TEXT("/Game/FactoryGame/Equipment/Rifle/Mesh/SM_RifleMagDrop_Regular_01.SM_RifleMagDrop_Regular_01"));
	if (AmmoMesh.Succeeded())
	{
		mConveyorMesh = AmmoMesh.Object;
	}

	// ICÔNES : celles de la cartouche standard — la munition du mod EST « la cartouche de tourelle ».
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/UI/Rifle_Magazine_64.Rifle_Magazine_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/UI/Rifle_Magazine_256.Rifle_Magazine_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	mResourceSinkPoints = 10;
}

void UHP_AmmoDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	// Filet si la config n'est pas encore chargée : SS_HUGE vaut 500 (Config/DefaultGame.ini).
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 500;
	}
}
