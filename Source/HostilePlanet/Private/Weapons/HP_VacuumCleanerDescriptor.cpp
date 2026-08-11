#include "Weapons/HP_VacuumCleanerDescriptor.h"

#include "Weapons/HP_VacuumCleaner.h"

#include "FGCategory.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_VacuumCleanerDescriptor::UHP_VacuumCleanerDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Vacuum cleaner"));
	mDescription = FText::FromString(
		TEXT("Maintiens le tir : le loot des cadavres alentour est aspire vers ton inventaire. ")
		TEXT("Ce qui ne rentre pas reste au sol. Ne touche ni a la flore ni aux ressources posees."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Vacuum"));

	mEquipmentClass = AHP_VacuumCleaner::StaticClass();

	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_ONE; // un équipement : on n'en empile pas

	// ⚠️ FALSE : à true, glisser l'outil hors de l'inventaire le DÉTRUIT (slot poubelle), sans
	// confirmation. Un équipement n'est jamais jetable — voir UHP_RepairToolDescriptor.
	mCanBeDiscarded = false;

	// MESH CONVOYEUR : le nôtre. Sans lui, l'item est invisible dans un coffre, sur un tapis, au sol.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> VacuumWorldMesh(
		TEXT("/HostilePlanet/Weapons/Vacuum/SM_HP_VacuumCleaner.SM_HP_VacuumCleaner"));
	if (VacuumWorldMesh.Succeeded())
	{
		mConveyorMesh = VacuumWorldMesh.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Equipment/GemstoneScanner/UI/ObjectScanner_64.ObjectScanner_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Equipment/GemstoneScanner/UI/ObjectScanner_256.ObjectScanner_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Resource/ItemCategories/Cat_Equipment.Cat_Equipment_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	// Valeur au collecteur AWESOME : non nulle, sinon l'item est refusé par le sink.
	mResourceSinkPoints = 400;
}

void UHP_VacuumCleanerDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 1; // SS_ONE
	}
}
