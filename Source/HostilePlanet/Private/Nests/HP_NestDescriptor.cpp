#include "Nests/HP_NestDescriptor.h"

#include "Nests/HP_BuildableNest.h"
#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_NestDescriptor::UHP_NestDescriptor()
{
	// Ce que la build gun pose. Repli sur la classe C++ nue tant que la coquille BP_Nest n'existe pas
	// (nid invisible mais fonctionnel, pas de crash). Repointer sur BP_Nest_C après la coquille.
	mBuildableClass = AHP_BuildableNest::StaticClass();
	static ConstructorHelpers::FClassFinder<AHP_BuildableNest> BPNest(
		TEXT("/HostilePlanet/Buildables/Nest/BP_Nest.BP_Nest_C"));
	if (BPNest.Succeeded())
	{
		mBuildableClass = BPNest.Class;
	}

	mDisplayName = FText::FromString(TEXT("Nid alien"));
	mDescription = FText::FromString(
		TEXT("Fait apparaitre et maintient une meute de creatures autour de lui."));

	// Catégorie + sous-catégorie empruntées à la Radar Tower (Organisation > Tours), comme la tourelle.
	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/BC_Organization.BC_Organization_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	static ConstructorHelpers::FClassFinder<UFGCategory> SubCategory(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/Sub_Organisation/SC_Towers.SC_Towers_C"));
	if (SubCategory.Succeeded())
	{
		mSubCategories.Add(SubCategory.Class);
	}

	// Icônes empruntées (sinon vignette vide).
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Buildable/Factory/RadarTower/UI/RadarTower_256.RadarTower_256"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Buildable/Factory/RadarTower/UI/RadarTower_512.RadarTower_512"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}
}
