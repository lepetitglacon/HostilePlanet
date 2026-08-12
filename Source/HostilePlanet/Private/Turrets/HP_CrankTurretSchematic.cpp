#include "Turrets/HP_CrankTurretSchematic.h"

#include "Turrets/HP_CrankTurretUnlock.h"
#include "FGSchematicCategory.h"
#include "Engine/Texture2D.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

UHP_CrankTurretSchematic::UHP_CrankTurretSchematic()
{
	mType = ESchematicType::EST_Milestone;
	mTechTier = 0;
	mDisplayName = FText::FromString(TEXT("Defense manuelle : poste de tir"));
	mDescription = FText::FromString(
		TEXT("Une tourelle sans electricite ni automatisme, qu'on manoeuvre soi-meme. Elle tire les ")
		TEXT("barres d'armature chargees dans son magasin, et la cadence monte tant que vous tenez ")
		TEXT("la manivelle. Tant qu'elle est votre seule defense, defendre coute du temps."));
	mTimeToComplete = 10.f;

	// Coût volontairement dérisoire : le prix de cet objet, c'est le TEMPS DE JOUEUR qu'il coûte
	// ensuite, pas les ressources qu'il demande.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> IronRod(
		TEXT("/Game/FactoryGame/Resource/Parts/IronRod/Desc_IronRod.Desc_IronRod_C"));
	if (IronRod.Succeeded())
	{
		mCost.Add(FItemAmount(IronRod.Class, 20));
	}

	static ConstructorHelpers::FClassFinder<UFGSchematicCategory> Category(
		TEXT("/Game/FactoryGame/Schematics/SchematicCategories/SC_Production.SC_Production_C"));
	if (Category.Succeeded())
	{
		mSchematicCategory = Category.Class;
		mSubCategories.Add(Category.Class);
	}

	// ⚠️ LES DEUX ICÔNES : un EST_Milestone sans `mSchematicIcon` (le FSlateBrush, pas seulement la
	// petite texture) s'affiche VIDE dans le HUB — ni unlocks ni coût — et rien ne le signale en
	// jeu. Piège déjà payé sur #58.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SchematicIcon(
		TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/UI/SchematicIcons/TXUI_SIcon_Production.TXUI_SIcon_Production"));
	if (SchematicIcon.Succeeded())
	{
		mSmallSchematicIcon = SchematicIcon.Object;
		mSchematicIcon.SetResourceObject(SchematicIcon.Object);
		mSchematicIcon.ImageSize = FVector2D(256.f, 256.f);
	}

	mUnlocks.Add(CreateDefaultSubobject<UHP_CrankTurretUnlock>(TEXT("UnlockCrankTurretRecipe")));
}
