#include "Turrets/HP_PowderDescriptor.h"

#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_PowderDescriptor::UHP_PowderDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Poudre"));
	mDescription = FText::FromString(
		TEXT("Propulseur des munitions de tourelle. Raffinee depuis le cuivre ; le recyclage des douilles en economise la moitie."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Poudre"));

	// Intermédiaire de chaîne : stack moyen, comme la Black Powder vanilla.
	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_BIG;
	mCanBeDiscarded = true;

	// --- Assets réutilisés du jeu (la Black Powder vanilla, visuellement idéale).
	// ⚠️ ConstructorHelpers UNIQUEMENT ici (fatal hors constructeur).

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PowderMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/GunPowder/SM_GunPowder_01.SM_GunPowder_01"));
	if (PowderMesh.Succeeded())
	{
		mConveyorMesh = PowderMesh.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/GunPowder/UI/IconDesc_Gunpowder_64.IconDesc_Gunpowder_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/GunPowder/UI/IconDesc_Gunpowder_256.IconDesc_Gunpowder_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	mResourceSinkPoints = 6;
}

void UHP_PowderDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	// Filet si la config n'est pas encore chargée : SS_BIG vaut 200 (Config/DefaultGame.ini).
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 200;
	}
}
