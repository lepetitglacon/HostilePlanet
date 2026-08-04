#include "Nests/HP_NestSchematic.h"

#include "Nests/HP_NestUnlock.h"

UHP_NestSchematic::UHP_NestSchematic()
{
	// EST_Custom : acquis sans milestone ni coût (les cheats d'abord). Passer en EST_Milestone
	// + mCost/mTechTier pour brancher la progression plus tard.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Nids alien"));

	// mUnlocks contient des objets INSTANCIÉS -> CreateDefaultSubobject.
	mUnlocks.Add(CreateDefaultSubobject<UHP_NestUnlock>(TEXT("UnlockNestRecipe")));
}
