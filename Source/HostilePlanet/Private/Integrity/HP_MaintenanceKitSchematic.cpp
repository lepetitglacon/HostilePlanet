#include "Integrity/HP_MaintenanceKitSchematic.h"

#include "Integrity/HP_MaintenanceKitUnlock.h"

UHP_MaintenanceKitSchematic::UHP_MaintenanceKitSchematic()
{
	// EST_Custom : acquis d'emblee, sans milestone ni cout. On veut TESTER la reparation, pas la
	// deverrouiller. Passera en EST_Milestone quand la progression du mod sera branchee — la carte
	// #46 veut ce kit dans l'arbre de recherche, mais l'arbre n'est pas le sujet aujourd'hui.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Maintenance : kit de reparation"));

	mUnlocks.Add(CreateDefaultSubobject<UHP_MaintenanceKitUnlock>(TEXT("UnlockMaintenanceKitRecipe")));
}
