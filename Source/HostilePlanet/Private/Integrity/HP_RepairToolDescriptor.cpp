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
	// COQUILLE BP SI ELLE EXISTE, sinon la classe C++ — qui se suffit a elle-meme aujourd'hui.
	//
	// Un AFGEquipment ne porte aucun mesh (tous les equipements du jeu sont des Blueprints), mais
	// ces Blueprints ne font que REMPLIR DES PROPRIETES : AHP_RepairTool les pose toutes dans son
	// constructeur. Ce repli ne sert donc qu'a pouvoir corriger un reglage sans recompiler, si le
	// besoin s'en presentait un jour.
	// Voir docs/recettes/equipement-tenu-en-main.md
	static ConstructorHelpers::FClassFinder<AHP_RepairTool> BPTool(
		TEXT("/HostilePlanet/Equipment/Equip_HP_RepairTool.Equip_HP_RepairTool_C"));
	mEquipmentClass = AHP_RepairTool::StaticClass();
	if (BPTool.Succeeded())
	{
		mEquipmentClass = BPTool.Class;
	}

	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_ONE; // un equipement : on n'en empile pas

	// ⚠️ FALSE, ET C'EST LA TOUTE LA DIFFERENCE. mCanBeDiscarded autorise le SLOT POUBELLE de
	// l'inventaire — et c'est precisement la que tombe un item qu'on fait glisser hors de la
	// fenetre. A true, sortir l'outil de son sac ne le POSE PAS au sol : le jeu le DETRUIT, sans
	// confirmation, sans message, sans retour possible. Il faut le refabriquer.
	//
	// La doc SML tranche pour les outils (sml-dev-docs/pages/BeginnersGuide/SimpleMod/item.md) :
	// « We'll uncheck it so that you can't throw the item into the trashcan ». Un consommable qu'on
	// refait par lots (le kit de maintenance) reste jetable ; un equipement unique, non.
	mCanBeDiscarded = false;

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
