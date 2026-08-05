#include "Turrets/HP_TurretDescriptor.h"

#include "Turrets/HP_BuildableTurret.h"
#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_TurretDescriptor::UHP_TurretDescriptor()
{
	// Ce que la build gun posera : la COQUILLE Blueprint BP_Turret (elle porte les meshes, cf. recette
	// docs/). Repli sur la classe C++ nue tant que le BP n'a pas encore été créé -> pas de crash du
	// menu de construction pendant la recette (le bâtiment sera juste invisible d'ici là).
	static ConstructorHelpers::FClassFinder<AHP_BuildableTurret> BPTurret(
		TEXT("/HostilePlanet/Buildables/Turret/BP_Turret.BP_Turret_C"));
	mBuildableClass = AHP_BuildableTurret::StaticClass();
	if (BPTurret.Succeeded())
	{
		mBuildableClass = BPTurret.Class;
	}

	mDisplayName = FText::FromString(TEXT("Tourelle de defense"));
	mDescription = FText::FromString(
		TEXT("Tire automatiquement sur les creatures a portee."));

	// Catégorie + sous-catégorie reprises de la Radar Tower : le bâtiment se range dans
	// Organisation > Tours, un rayon qui existe déjà. Chemins relevés dans Desc_RadarTower.uasset.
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

	// Icônes empruntées : sans elles la vignette du menu serait vide.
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
