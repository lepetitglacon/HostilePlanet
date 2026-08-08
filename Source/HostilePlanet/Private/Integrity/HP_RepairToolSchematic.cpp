#include "Integrity/HP_RepairToolSchematic.h"

#include "Integrity/HP_RepairToolUnlock.h"

UHP_RepairToolSchematic::UHP_RepairToolSchematic()
{
	// EST_Custom : acquis d'emblee, comme le kit. On veut TESTER la reparation a la main, pas la
	// deverrouiller. Passera dans l'arbre MAM quand la progression du mod sera branchee.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Maintenance : outil de reparation"));

	mUnlocks.Add(CreateDefaultSubobject<UHP_RepairToolUnlock>(TEXT("UnlockRepairToolRecipe")));
}
