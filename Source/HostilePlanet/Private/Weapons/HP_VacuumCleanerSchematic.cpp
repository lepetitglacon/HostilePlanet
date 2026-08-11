#include "Weapons/HP_VacuumCleanerSchematic.h"

#include "Weapons/HP_VacuumCleanerUnlock.h"

UHP_VacuumCleanerSchematic::UHP_VacuumCleanerSchematic()
{
	// EST_Custom : acquis d'emblée pour tester en jeu. Passera sous la branche MAM
	// « Xeno-Armament / Field Salvage » (#85) quand l'arbre existera.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Field Salvage : vacuum cleaner"));

	mUnlocks.Add(CreateDefaultSubobject<UHP_VacuumCleanerUnlock>(TEXT("UnlockVacuumCleanerRecipe")));
}
