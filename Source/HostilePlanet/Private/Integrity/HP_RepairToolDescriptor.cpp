#include "Integrity/HP_RepairToolDescriptor.h"

#include "Integrity/HP_RepairTool.h"

#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_RepairToolDescriptor::UHP_RepairToolDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Outil de reparation"));
	mDescription = FText::FromString(
		TEXT("Vise un batiment endommage et repare-le, en consommant des kits de maintenance. Portee : a bout de bras."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Outil"));

	// C'est LUI que le jeu equipe quand on met l'item dans la barre d'outils.
	//
	// COQUILLE BP SI ELLE EXISTE, sinon la classe C++ nue. Ce n'est pas de la prudence : un
	// AFGEquipment ne porte AUCUN mesh — tous les equipements du jeu sont des Blueprints — et deux
	// reglages indispensables n'existent que dans l'editeur : le socket d'attache sur le squelette
	// du personnage (mAttachSocket) et la table des materiaux premiere personne. Sans coquille,
	// l'outil fonctionne mais reste INVISIBLE dans la main.
	// Recette : docs/recette_BP_outil_reparation.md
	static ConstructorHelpers::FClassFinder<AHP_RepairTool> BPTool(
		TEXT("/HostilePlanet/Equipment/Equip_HP_RepairTool.Equip_HP_RepairTool_C"));
	mEquipmentClass = AHP_RepairTool::StaticClass();
	if (BPTool.Succeeded())
	{
		mEquipmentClass = BPTool.Class;
	}

	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_ONE; // un equipement : on n'en empile pas
	mCanBeDiscarded = true;

	// MESH CONVOYEUR : indispensable meme pour un equipement. Sans lui, l'item est invisible dans
	// un coffre, sur un tapis, et quand il tombe au sol.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WrenchMesh(
		TEXT("/Game/FactoryGame/Equipment/Trinkets/Trinkets/SM_Trinket_Wrench_01.SM_Trinket_Wrench_01"));
	if (WrenchMesh.Succeeded())
	{
		mConveyorMesh = WrenchMesh.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/UI/IconDesc_Chainsaw_64.IconDesc_Chainsaw_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/UI/IconDesc_Chainsaw_256.IconDesc_Chainsaw_256"));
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

	// Valeur au collecteur AWESOME : non nulle, sinon l'item est refuse par le sink.
	mResourceSinkPoints = 300;
}

void UHP_RepairToolDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 1; // SS_ONE
	}
}
