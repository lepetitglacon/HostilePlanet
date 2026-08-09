#include "Turrets/HP_TurretSchematic.h"

#include "Turrets/HP_TurretUnlock.h"
#include "Engine/Texture2D.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_TurretSchematic::UHP_TurretSchematic()
{
	// EST_Milestone (#58) : la progression est branchée — le schematic entre dans l'arbre du HUB,
	// tier 3, à côté de Coal Power. Choix délibéré (issue #4) : le joueur obtient la tourelle au
	// moment où il peut l'ALIMENTER, et le coût en tubes d'acier force la fonderie d'abord —
	// Iron → Steel → Canon → Tourelle n'est pas négociable. Le cheat /turret unlock
	// (GiveAccessToSchematic) continue de tout donner d'un coup, milestone ou pas.
	mType = ESchematicType::EST_Milestone;
	mTechTier = 3;
	mDisplayName = FText::FromString(TEXT("Defenses : tourelle"));
	mDescription = FText::FromString(
		TEXT("La chaine de defense complete : tourelle mitrailleuse, canons usines depuis l'acier, ")
		TEXT("douilles en cuivre et munitions assemblees a la poudre noire. Les douilles ejectees ")
		TEXT("se rechargent : seule la poudre se consomme vraiment."));
	mTimeToComplete = 60.f;

	// Le coût du milestone force les deux branches de la chaîne : l'acier (canons) et le cuivre
	// (poudre). Plaques de fer en lest, comme tout milestone de ce tier.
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
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> CopperIngot(
		TEXT("/Game/FactoryGame/Resource/Parts/CopperIngot/Desc_CopperIngot.Desc_CopperIngot_C"));
	if (CopperIngot.Succeeded())
	{
		mCost.Add(FItemAmount(CopperIngot.Class, 25));
	}

	// Icône de la liste du HUB : le chargeur de la cartouche standard, comme la munition du mod.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SchematicIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/UI/Rifle_Magazine_256.Rifle_Magazine_256"));
	if (SchematicIcon.Succeeded())
	{
		mSmallSchematicIcon = SchematicIcon.Object;
	}

	// mUnlocks contient des objets instanciés, d'où CreateDefaultSubobject plutôt qu'une classe.
	// Les recettes débloquées sont câblées dans le constructeur de UHP_TurretUnlock (voir son
	// header : AddRecipe n'existe pas en Shipping et mRecipes est protected).
	mUnlocks.Add(CreateDefaultSubobject<UHP_TurretUnlock>(TEXT("UnlockTurretRecipe")));
}
