#include "Turrets/HP_ComponentsSchematic.h"

#include "Turrets/HP_ComponentsUnlock.h"
#include "FGSchematicCategory.h"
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

	// Catégorie du HUB : sans elle le milestone n'a pas de colonne où se ranger.
	static ConstructorHelpers::FClassFinder<UFGSchematicCategory> Category(
		TEXT("/Game/FactoryGame/Schematics/SchematicCategories/SC_Production.SC_Production_C"));
	if (Category.Succeeded())
	{
		mSchematicCategory = Category.Class;
		mSubCategories.Add(Category.Class);
	}

	// ⚠️ LES DEUX ICÔNES, PAS UNE. `mSmallSchematicIcon` sert la petite tuile ; `mSchematicIcon`
	// (un FSlateBrush) est EXIGÉ pour un EST_Milestone, et son absence est SILENCIEUSE en jeu : le
	// milestone s'affiche mais VIDE — ni unlocks ni coût. C'est la validation du jeu qui le dit mot
	// pour mot (UFGSchematic::IsDataValid : « Invalid icon set for schematic. This will cause the
	// milestone to not display its unlocks or cost in the HUB. ») — mais elle ne tourne que dans
	// l'éditeur, d'où le piège quand on écrit le schematic en C++.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SchematicIcon(
		TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/UI/SchematicIcons/TXUI_SIcon_Production.TXUI_SIcon_Production"));
	if (SchematicIcon.Succeeded())
	{
		mSmallSchematicIcon = SchematicIcon.Object;
		mSchematicIcon.SetResourceObject(SchematicIcon.Object);
		mSchematicIcon.ImageSize = FVector2D(256.f, 256.f);
	}

	// mUnlocks contient des objets instanciés, d'où CreateDefaultSubobject plutôt qu'une classe.
	mUnlocks.Add(CreateDefaultSubobject<UHP_ComponentsUnlock>(TEXT("UnlockDefenseComponents")));
}
