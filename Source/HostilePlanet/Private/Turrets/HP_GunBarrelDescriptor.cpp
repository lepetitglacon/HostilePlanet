#include "Turrets/HP_GunBarrelDescriptor.h"

#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_GunBarrelDescriptor::UHP_GunBarrelDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Canon de tourelle"));
	mDescription = FText::FromString(
		TEXT("Tube d'acier usine pour encaisser le tir soutenu. Piece maitresse de toute arme automatique."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Canon"));

	// Pièce mécanique : stack standard des parts.
	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_MEDIUM;
	mCanBeDiscarded = true;

	// --- Assets réutilisés du jeu (le tube d'acier vanilla, dont le canon est l'usinage).
	// ⚠️ ConstructorHelpers UNIQUEMENT ici (fatal hors constructeur).

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BarrelMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/SM_SteelPipe_01.SM_SteelPipe_01"));
	if (BarrelMesh.Succeeded())
	{
		mConveyorMesh = BarrelMesh.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/UI/IconDesc_SteelPipe_64.IconDesc_SteelPipe_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/UI/IconDesc_SteelPipe_256.IconDesc_SteelPipe_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	mResourceSinkPoints = 60;
}

void UHP_GunBarrelDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	// Filet si la config n'est pas encore chargée : SS_MEDIUM vaut 100 (Config/DefaultGame.ini).
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 100;
	}
}
