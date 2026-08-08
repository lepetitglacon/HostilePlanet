#include "Integrity/HP_MaintenanceStationDescriptor.h"

#include "Integrity/HP_BuildableMaintenanceStation.h"
#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_MaintenanceStationDescriptor::UHP_MaintenanceStationDescriptor()
{
	// Coquille BP si elle existe un jour, repli sur la classe C++ (déjà visible : mesh vanilla).
	static ConstructorHelpers::FClassFinder<AHP_BuildableMaintenanceStation> BPStation(
		TEXT("/HostilePlanet/Buildables/MaintenanceStation/BP_MaintenanceStation.BP_MaintenanceStation_C"));
	mBuildableClass = AHP_BuildableMaintenanceStation::StaticClass();
	if (BPStation.Succeeded())
	{
		mBuildableClass = BPStation.Class;
	}

	mDisplayName = FText::FromString(TEXT("Poste de maintenance"));
	mDescription = FText::FromString(
		TEXT("Centre d'entretien de la base. Deux entrees de convoyeur : les kits de maintenance d'un cote, les batteries de l'autre."));

	// Catégorie/sous-catégorie/icônes EMPRUNTÉES (mêmes chemins relevés que la tourelle) : le
	// rayon existe, la vignette n'est pas vide, aucun asset à produire.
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
