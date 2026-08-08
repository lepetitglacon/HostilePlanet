#include "Integrity/HP_MaintenanceStationSchematic.h"

#include "Integrity/HP_MaintenanceStationUnlock.h"

UHP_MaintenanceStationSchematic::UHP_MaintenanceStationSchematic()
{
	// EST_Custom : acquis d'emblée. Passera dans l'arbre MAM d'entretien (ADO, kits v1/v2/v3)
	// quand l'onboarding sera construit — voir la discussion du 2026-08-08.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Entretien : poste de maintenance"));

	mUnlocks.Add(CreateDefaultSubobject<UHP_MaintenanceStationUnlock>(TEXT("UnlockMaintenanceStationRecipe")));
}
