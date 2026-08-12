#include "Katana/HP_KatanaDescriptor.h"

#include "Katana/HP_Katana.h"

#include "FGCategory.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_KatanaDescriptor::UHP_KatanaDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Katana"));
	mDescription = FText::FromString(
		TEXT("Une lame large qui fauche en arc : tout ce qui se tient devant prend le coup. Forge de guerre HostilePlanet, mk1."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Katana"));

	mEquipmentClass = AHP_Katana::StaticClass();

	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_ONE; // un équipement : on n'en empile pas

	// ⚠️ Un équipement => false. À true, glisser l'item hors de l'inventaire le DÉTRUIT
	// (slot poubelle), sans confirmation. Voir recettes/equipement-tenu-en-main.md.
	mCanBeDiscarded = false;

	// L'item dans le monde (sol, tapis, coffre) : notre propre Static Mesh, importé du
	// même FBX que la lame (recette étape 5). Sans lui, l'item est invisible.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WorldMesh(
		TEXT("/HostilePlanet/Weapons/SM_HP_Katana.SM_HP_Katana"));
	if (WorldMesh.Succeeded())
	{
		mConveyorMesh = WorldMesh.Object;
	}

	// Icônes du Xeno-Basher en placeholder — cohérent : c'est sa mécanique qu'on étend.
	// (Rappel nommage croisé : le Basher vit dans le dossier StunSpear.)
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Equipment/StunSpear/UI/IconDesc_XenoBasher_64.IconDesc_XenoBasher_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}
	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Equipment/StunSpear/UI/IconDesc_XenoBasher_256.IconDesc_XenoBasher_256"));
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

	// Valeur au collecteur AWESOME : non nulle, sinon le sink refuse l'item.
	mResourceSinkPoints = 400;
}

void UHP_KatanaDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 1; // SS_ONE
	}
}
