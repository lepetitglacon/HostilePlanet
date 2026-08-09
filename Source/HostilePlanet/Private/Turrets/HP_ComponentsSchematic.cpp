#include "Turrets/HP_ComponentsSchematic.h"

#include "Turrets/HP_ComponentsUnlock.h"
#include "Engine/Texture2D.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_ComponentsSchematic::UHP_ComponentsSchematic()
{
	// EST_Milestone : la chaîne de composants entre dans l'arbre du HUB (critère de sortie de #58).
	// Tier 3, où le joueur a l'acier et de quoi alimenter une défense.
	mType = ESchematicType::EST_Milestone;
	mTechTier = 3;
	mDisplayName = FText::FromString(TEXT("Defenses : munitions et pieces"));
	mDescription = FText::FromString(
		TEXT("Canons usines depuis l'acier, douilles en cuivre, et munitions assemblees a la poudre ")
		TEXT("noire. Les douilles ejectees se rechargent : seule la poudre se consomme vraiment."));
	mTimeToComplete = 60.f;

	// Le coût force les deux branches de la chaîne : l'acier (canons) et le cuivre (douilles).
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronPlate(
		TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
	if (IronPlate.Succeeded())
	{
		mCost.Add(FItemAmount(IronPlate.Class, 50));
	}
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> SteelPipe(
		TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/Desc_SteelPipe.Desc_SteelPipe_C"));
	if (SteelPipe.Succeeded())
	{
		mCost.Add(FItemAmount(SteelPipe.Class, 20));
	}
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> CopperSheet(
		TEXT("/Game/FactoryGame/Resource/Parts/CopperSheet/Desc_CopperSheet.Desc_CopperSheet_C"));
	if (CopperSheet.Succeeded())
	{
		mCost.Add(FItemAmount(CopperSheet.Class, 25));
	}

	// Icône de la liste du HUB : le chargeur de la cartouche standard, comme la munition.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SchematicIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/UI/Rifle_Magazine_256.Rifle_Magazine_256"));
	if (SchematicIcon.Succeeded())
	{
		mSmallSchematicIcon = SchematicIcon.Object;
	}

	// mUnlocks contient des objets instanciés, d'où CreateDefaultSubobject plutôt qu'une classe.
	mUnlocks.Add(CreateDefaultSubobject<UHP_ComponentsUnlock>(TEXT("UnlockDefenseComponents")));
}
