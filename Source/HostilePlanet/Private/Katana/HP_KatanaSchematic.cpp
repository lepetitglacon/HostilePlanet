#include "Katana/HP_KatanaSchematic.h"

#include "Katana/HP_KatanaUnlock.h"

UHP_KatanaSchematic::UHP_KatanaSchematic()
{
	// EST_Custom : on veut TESTER l'arme, pas la déverrouiller. Passera dans la vraie
	// progression (arbre MAM / milestone) quand elle sera branchée (#58).
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Arsenal : katana"));

	mUnlocks.Add(CreateDefaultSubobject<UHP_KatanaUnlock>(TEXT("UnlockKatanaRecipe")));
}
